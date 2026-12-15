/* Lenda de Auralia - audio.c: musica sintetizada + efeitos (Powkiddy V90).
 *
 * Abordagem reaproveitada do app de prova validado no aparelho: osciladores
 * por acumulador de fase a 22050 Hz mono, onda triangular/seno/quadrada e
 * clamp final. Aqui isso vira um sequenciador por amostras com 7 temas
 * originais em loop (melodia + baixo + arpejo + pad) e um pool polifonico
 * de vozes de efeito sobre a musica.
 *
 * Threading: audio_mix roda no callback SDL; audio_set_music/audio_sfx/
 * audio_set_volumes rodam na thread principal e so escrevem variaveis
 * volatile / uma fila SPSC de ids de efeito. Nenhuma voz e tocada fora do
 * callback. Sem alocacao, sem printf, estado todo estatico, deterministico
 * (ruido por LCG com semente fixa por voz).
 *
 * Volumes 0..3 separados (musica/efeitos), padrao 3/3 (ALTO, como o usuario
 * pediu na versao web): nivel 3 e forte, com limitador suave tipo tanh
 * (racional) acima de 0.85 para nao distorcer nem estourar o int16.
 * Troca de tema tem fade curto de saida/entrada para nao clicar.
 */
#include "game.h"

#define SRATE 22050
#define SINE_N 1024
#define MAX_SFX_VOICES 12
#define SFX_QUEUE_N 32                 /* potencia de 2 */

/* ------------------------------------------------------------------ ondas */
enum {
    W_NONE, W_SINE, W_TRI, W_SQUARE, W_SQ25, W_CRYSTAL, W_METAL,
    W_LEAD,                             /* triangular + quadrada 25% */
    W_BASS,                             /* triangular + seno uma oitava acima */
    W_NOISE                             /* ruido branco com passa-baixas (f = corte Hz) */
};

static float sine_tab[SINE_N];
static float midi_freq[128];
static int audio_ready = 0;

static void ensure_init(void) {
    int i;
    if (audio_ready) return;
    for (i = 0; i < SINE_N; i++)
        sine_tab[i] = (float)sin(6.283185307179586 * i / SINE_N);
    for (i = 0; i < 128; i++)
        midi_freq[i] = (float)(440.0 * pow(2.0, (i - 69) / 12.0));
    audio_ready = 1;
}

static float sine_at(float phase) {     /* phase >= 0, qualquer magnitude */
    return sine_tab[((int)(phase * SINE_N)) & (SINE_N - 1)];
}
static float tri_at(float phase) {
    float p = phase - (int)phase;
    return p < 0.5f ? p * 4.0f - 1.0f : 3.0f - p * 4.0f;
}

/* amostra de onda tonal; env usado p/ parciais que decaem mais rapido */
static float wave_sample(int wave, float phase, float env) {
    float p = phase - (int)phase;
    switch (wave) {
    case W_SINE:    return sine_at(p);
    case W_TRI:     return tri_at(p);
    case W_SQUARE:  return p < 0.5f ? 1.0f : -1.0f;
    case W_SQ25:    return p < 0.25f ? 0.75f : -0.25f;  /* media zero */
    case W_CRYSTAL: return (sine_at(p) + 0.35f * sine_at(p * 2.0f)
                            + 0.12f * sine_at(p * 3.0f)) * 0.82f;
    case W_METAL:   return (sine_at(p) + 0.55f * env * sine_at(p * 2.76f)
                            + 0.28f * env * env * sine_at(p * 5.43f)) * 0.78f;
    case W_LEAD:    return tri_at(p) * 0.85f + (p < 0.25f ? 0.225f : -0.075f);
    case W_BASS:    return (tri_at(p) + 0.30f * sine_at(p * 2.0f)) * 0.88f;
    default:        return 0.0f;
    }
}

/* limitador suave: linear ate 0.85, depois curva tipo tanh com assintota 0.98 */
static float soft_clip(float x) {
    float ax = x < 0.0f ? -x : x, t, y;
    if (ax <= 0.85f) return x;
    t = ax - 0.85f;
    y = 0.85f + 0.13f * t / (t + 0.13f);
    return x < 0.0f ? -y : y;
}

/* ------------------------------------------------------- estado compartilhado */
/* escritos pela thread principal, lidos pelo callback */
static volatile int req_theme = MUS_OFF;
static volatile int req_music_vol = 3;  /* padrao ALTO */
static volatile int req_sfx_vol = 3;
static volatile int sfx_q[SFX_QUEUE_N];
static volatile int sfx_q_head = 0;     /* produtor: thread principal */
static volatile int sfx_q_tail = 0;     /* consumidor: callback */

static const float MUSIC_GAIN[4] = { 0.0f, 0.32f, 0.62f, 1.12f };
static const float SFX_GAIN[4]   = { 0.0f, 0.35f, 0.65f, 1.00f };

void audio_set_music(int theme) {
    ensure_init();
    if (theme < MUS_OFF || theme > MUS_TOWER) theme = MUS_OFF;
    req_theme = theme;
}
int audio_current_theme(void) { return req_theme; }

void audio_set_volumes(int music_vol, int sfx_vol) {
    ensure_init();
    if (music_vol < 0) music_vol = 0;
    if (music_vol > 3) music_vol = 3;
    if (sfx_vol < 0) sfx_vol = 0;
    if (sfx_vol > 3) sfx_vol = 3;
    req_music_vol = music_vol;
    req_sfx_vol = sfx_vol;
}

void audio_sfx(int id) {
    int next;
    ensure_init();
    if (id <= SFX_NONE || id >= SFX_COUNT) return;
    next = (sfx_q_head + 1) & (SFX_QUEUE_N - 1);
    if (next == sfx_q_tail) return;     /* fila cheia: descarta */
    sfx_q[sfx_q_head] = id;
    __sync_synchronize();
    sfx_q_head = next;
}

/* ------------------------------------------------------------------ musica */
/* acordes: intervalos sobre a fundamental do arpejo */
enum { CH_MAJ, CH_MIN, CH_MAJ7, CH_MIN7, CH_DOM7, CH_DIM7 };
static const signed char CHORD_IV[6][4] = {
    {0, 4, 7, 12}, {0, 3, 7, 12}, {0, 4, 7, 11}, {0, 3, 7, 10}, {0, 4, 7, 10},
    {0, 3, 6, 9}                        /* diminuto: tensao da Torre */
};
enum { BASS_LONG, BASS_QUARTERS, BASS_PULSE, BASS_DAWN,
       BASS_TIDE, BASS_SPARSE, BASS_TOLL };

typedef struct {
    int bpm, bars;
    const signed char *lead;            /* MIDI por semicolcheia; 0 pausa, -1 sustenta */
    signed char chord_root[8];          /* fundamental do arpejo/pad */
    signed char bass_root[8];
    signed char chord_type[8];
    int bass_style, arp_div, arp_octave;
    const signed char *arp_pat; int arp_pat_len;
    int lead_wave, bass_wave, arp_wave;
    float lead_gain, bass_gain, arp_gain, pad_gain;
    int lead_attack_ms;
    float lead_sustain, lead_decay;     /* decay: coef. de aproximacao/amostra */
    float bass_sustain, bass_decay;
    float arp_decay;
} Theme;

/* MUS_TITLE: cristalina e calma, Cmaj7 - Am7 - Fmaj7 - G7 */
static const signed char LEAD_TITLE[64] = {
    76,-1,-1,-1, 79,-1,-1, 0, 81,-1,-1,-1, 79,-1, 0, 0,
    76,-1,-1,-1, 74,-1,-1, 0, 72,-1,-1,-1, 74,-1, 0, 0,
    77,-1,-1,-1, 76,-1,-1, 0, 74,-1,-1,-1, 72,-1, 0, 0,
    74,-1,-1,-1, 79,-1,-1,-1, 76,-1,-1,-1, 74,-1,-1, 0
};
/* MUS_CALM: tema de aventura, C - G - Am - F - C - G - F - G */
static const signed char LEAD_CALM[128] = {
    76,-1,-1,-1, 79,-1,-1,-1, 81,-1,79,-1, 76,-1,-1, 0,
    74,-1,-1,-1, 79,-1,-1,-1, 81,-1,79,-1, 74,-1,-1, 0,
    76,-1,-1,-1, 81,-1,-1,-1, 79,-1,76,-1, 74,-1,-1, 0,
    77,-1,-1,-1, 76,-1,-1,-1, 74,-1,72,-1, 74,-1,-1,-1,
    79,-1,-1,-1, 76,-1,-1,-1, 72,-1,74,-1, 76,-1,-1, 0,
    74,-1,-1,-1, 71,-1,-1,-1, 74,-1,79,-1, 81,-1,-1, 0,
    81,-1,-1,-1, 79,-1,77,-1, 76,-1,-1,-1, 74,-1,-1, 0,
    71,-1,74,-1, 79,-1,-1,-1, 81,-1,79,-1, 74,-1,-1, 0
};
/* MUS_BOSS: tensa, Dm - C - Bb - A, frases curtas em colcheias */
static const signed char LEAD_BOSS[64] = {
    74,-1, 0, 0, 77,-1,76,-1, 74,-1,73,-1, 74,-1, 0, 0,
    76,-1,79,-1, 76,-1,74,-1, 72,-1,74,-1, 76,-1, 0, 0,
    74,-1,77,-1, 81,-1,77,-1, 74,-1,70,-1, 74,-1, 0, 0,
    73,-1,76,-1, 81,-1,80,-1, 76,-1,73,-1, 69,-1, 0, 0
};
/* MUS_ENDING: amanhecer resolvendo, F - C - G - Cmaj7 */
static const signed char LEAD_ENDING[64] = {
    69,-1,-1,-1, 72,-1,-1,-1, 77,-1,-1,-1,-1,-1,-1, 0,
    76,-1,-1,-1, 74,-1,-1,-1, 72,-1,-1,-1,-1,-1,-1, 0,
    74,-1,-1,-1, 79,-1,-1,-1, 81,-1,-1,-1, 79,-1,-1, 0,
    79,-1,-1,-1, 76,-1,-1,-1, 72,-1,-1,-1,-1,-1,-1,-1
};
/* MUS_PORT: marinheiro calmo em Re maior, D - Bm - G - A (x2 variado),
 * frases que respiram (pausa no fim de cada compasso, como onda recuando) */
static const signed char LEAD_PORT[128] = {
    78,-1,-1,-1, 81,-1,79,-1, 78,-1,-1,-1, 74,-1, 0, 0,
    71,-1,-1,-1, 74,-1,78,-1, 81,-1,-1,-1, 78,-1, 0, 0,
    79,-1,-1,-1, 83,-1,81,-1, 79,-1,78,-1, 76,-1, 0, 0,
    76,-1,-1,-1, 73,-1,76,-1, 81,-1,-1,-1,-1,-1, 0, 0,
    81,-1,-1,-1, 79,-1,78,-1, 74,-1,-1,-1, 78,-1, 0, 0,
    83,-1,-1,-1, 81,-1,78,-1, 74,-1,-1,-1, 71,-1, 0, 0,
    76,-1,-1,-1, 79,-1,83,-1, 81,-1,79,-1, 78,-1, 0, 0,
    73,-1,-1,-1, 76,-1,81,-1, 76,-1,-1,-1,-1,-1, 0, 0
};
/* MUS_DESERT: esparso e quente, Mi frigio dominante (Mi Fa Sol# La Si Do Re),
 * E - Fmaj7 - E - Am - E - Fmaj7 - G - B7; notas longas e muito silencio */
static const signed char LEAD_DESERT[128] = {
    76,-1,-1,-1,-1,-1,-1,-1, 80,-1,-1,-1, 0, 0, 0, 0,
    77,-1,-1,-1,-1,-1,81,-1, 84,-1,-1,-1, 0, 0, 0, 0,
    83,-1,-1,-1, 80,-1,-1,-1, 76,-1,-1,-1,-1,-1, 0, 0,
    81,-1,-1,-1,-1,-1,-1,-1, 84,-1,81,-1, 76,-1, 0, 0,
    88,-1,-1,-1,-1,-1,86,-1, 83,-1,-1,-1, 0, 0, 0, 0,
    84,-1,-1,-1, 81,-1,-1,-1, 77,-1,-1,-1,-1,-1, 0, 0,
    79,-1,-1,-1,-1,-1,83,-1, 86,-1,-1,-1, 0, 0, 0, 0,
    78,-1,-1,-1, 75,-1,-1,-1, 71,-1,-1,-1,-1,-1, 0, 0
};
/* MUS_TOWER: sombrio em La menor harmonico, Am - F - Dm - E7 (x2, com
 * Bdim7 subindo antes do E7 final); canto lento sobre sinos no arpejo */
static const signed char LEAD_TOWER[128] = {
    69,-1,-1,-1,-1,-1,-1,-1, 72,-1,-1,-1, 76,-1, 0, 0,
    77,-1,-1,-1,-1,-1,76,-1, 72,-1,-1,-1,-1,-1, 0, 0,
    74,-1,-1,-1, 77,-1,-1,-1, 81,-1,-1,-1, 77,-1, 0, 0,
    80,-1,-1,-1,-1,-1,76,-1, 71,-1,-1,-1,-1,-1, 0, 0,
    81,-1,-1,-1,-1,-1,80,-1, 76,-1,-1,-1, 72,-1, 0, 0,
    77,-1,-1,-1, 72,-1,-1,-1, 69,-1,-1,-1,-1,-1, 0, 0,
    71,-1,-1,-1, 74,-1,-1,-1, 77,-1,-1,-1, 80,-1, 0, 0,
    76,-1,-1,-1,-1,-1,-1,-1, 80,-1,-1,-1, 71,-1, 0, 0
};
static const signed char ARP_SPARKLE[8] = {0,2,1,3,2,1,3,2};
static const signed char ARP_FLOW[8]    = {0,1,2,3,2,1,2,3};
static const signed char ARP_DRIVE[8]   = {0,2,1,2,3,2,1,2};
static const signed char ARP_TIDE[8]    = {0,2,3,2,1,2,3,1};  /* vai-e-vem */
static const signed char ARP_GLINT[4]   = {0,3,1,2};           /* brilho raro */
static const signed char ARP_TOLL[8]    = {0,2,0,2,1,2,3,2};   /* badaladas */
static const signed char BOSS_BASS_OFF[16] =
    {0,0,7,0, 0,7,0,0, 0,0,7,0, 0,7,0,7};

static const Theme THEMES[8] = {
    {0},                                /* MUS_OFF */
    { /* MUS_TITLE */ 72, 4, LEAD_TITLE,
      {60,57,53,55}, {48,45,41,43}, {CH_MAJ7,CH_MIN7,CH_MAJ7,CH_DOM7},
      BASS_LONG, 2, 12, ARP_SPARKLE, 8,
      W_CRYSTAL, W_BASS, W_CRYSTAL, 0.38f, 0.30f, 0.15f, 0.09f,
      12, 0.35f, 0.00018f, 0.50f, 0.00020f, 0.00045f },
    { /* MUS_CALM */ 116, 8, LEAD_CALM,
      {60,55,57,53,60,55,53,55}, {48,43,45,41,48,43,41,43},
      {CH_MAJ,CH_MAJ,CH_MIN,CH_MAJ,CH_MAJ,CH_MAJ,CH_MAJ,CH_MAJ},
      BASS_QUARTERS, 1, 0, ARP_FLOW, 8,
      W_LEAD, W_BASS, W_SQ25, 0.44f, 0.40f, 0.11f, 0.06f,
      6, 0.60f, 0.00025f, 0.45f, 0.00035f, 0.00070f },
    { /* MUS_BOSS */ 156, 4, LEAD_BOSS,
      {62,60,58,57}, {38,36,46,45}, {CH_MIN,CH_MAJ,CH_MAJ,CH_DOM7},
      BASS_PULSE, 1, 0, ARP_DRIVE, 8,
      W_SQUARE, W_BASS, W_SQ25, 0.36f, 0.46f, 0.13f, 0.0f,
      3, 0.25f, 0.00060f, 0.05f, 0.00220f, 0.00090f },
    { /* MUS_ENDING */ 84, 4, LEAD_ENDING,
      {53,60,55,60}, {41,48,43,48}, {CH_MAJ,CH_MAJ,CH_MAJ,CH_MAJ7},
      BASS_DAWN, 2, 12, ARP_FLOW, 8,
      W_TRI, W_BASS, W_CRYSTAL, 0.42f, 0.36f, 0.14f, 0.09f,
      10, 0.50f, 0.00020f, 0.50f, 0.00020f, 0.00045f },
    { /* MUS_PORT */ 94, 8, LEAD_PORT,
      {62,59,55,57,62,59,64,57}, {50,47,43,45,50,47,40,45},
      {CH_MAJ,CH_MIN,CH_MAJ,CH_MAJ,CH_MAJ,CH_MIN,CH_MIN,CH_MAJ},
      BASS_TIDE, 2, 0, ARP_TIDE, 8,
      W_TRI, W_BASS, W_CRYSTAL, 0.42f, 0.38f, 0.12f, 0.08f,
      8, 0.55f, 0.00022f, 0.50f, 0.00025f, 0.00040f },
    { /* MUS_DESERT */ 76, 8, LEAD_DESERT,
      {52,53,52,57,52,53,55,59}, {40,41,40,45,40,41,43,47},
      {CH_MAJ,CH_MAJ7,CH_MAJ,CH_MIN,CH_MAJ,CH_MAJ7,CH_MAJ,CH_DOM7},
      BASS_SPARSE, 4, 12, ARP_GLINT, 4,
      W_TRI, W_BASS, W_CRYSTAL, 0.44f, 0.40f, 0.13f, 0.07f,
      18, 0.40f, 0.00016f, 0.60f, 0.00014f, 0.00025f },
    { /* MUS_TOWER */ 82, 8, LEAD_TOWER,
      {57,53,50,52,57,53,59,52}, {45,41,38,40,45,41,47,40},
      {CH_MIN,CH_MAJ,CH_MIN,CH_DOM7,CH_MIN,CH_MAJ,CH_DIM7,CH_DOM7},
      BASS_TOLL, 2, 12, ARP_TOLL, 8,
      W_CRYSTAL, W_BASS, W_METAL, 0.38f, 0.42f, 0.15f, 0.10f,
      20, 0.35f, 0.00020f, 0.45f, 0.00030f, 0.00030f }
};

typedef struct {
    int active, wave, attack, age;
    float phase, freq, freq_target, env, sustain, decay, gain;
} MVoice;

static MVoice m_lead, m_bass, m_arp, m_pad1, m_pad2;
static int cur_theme = MUS_OFF;
static int fading_out = 0;
static float music_fade = 0.0f;
static int seq_step = 0, seq_pos = 0, seq_step_len = SRATE / 4;

static void mvoice_trigger(MVoice *v, int midi, int wave, float gain,
                           int attack_ms, float sustain, float decay) {
    v->active = 1; v->wave = wave; v->gain = gain;
    v->freq = v->freq_target = midi_freq[midi & 127];
    v->phase = 0.25f;                   /* cruzamento de zero: sem clique */
    v->env = 0.0f; v->age = 0;
    v->attack = attack_ms * SRATE / 1000; if (v->attack < 1) v->attack = 1;
    v->sustain = sustain; v->decay = decay;
}
static void mvoice_release(MVoice *v) { v->sustain = 0.0f; v->decay = 0.0008f; }

static float mvoice_sample(MVoice *v) {
    float out;
    if (!v->active) return 0.0f;
    if (v->age < v->attack) v->env = (float)(v->age + 1) / (float)v->attack;
    else v->env += (v->sustain - v->env) * v->decay;
    v->age++;
    out = wave_sample(v->wave, v->phase, v->env) * v->env * v->gain;
    v->phase += v->freq / SRATE;
    if (v->phase >= 1.0f) v->phase -= (int)v->phase;
    return out;
}

/* dispara as notas do passo (semicolcheia) atual do tema */
static void seq_trigger_step(int step) {
    const Theme *t = &THEMES[cur_theme];
    int bar = step / 16, sib = step % 16, note;
    note = t->lead[step];
    if (note > 0)
        mvoice_trigger(&m_lead, note, t->lead_wave, t->lead_gain,
                       t->lead_attack_ms, t->lead_sustain, t->lead_decay);
    else if (note == 0)
        mvoice_release(&m_lead);
    switch (t->bass_style) {
    case BASS_LONG:
        if (sib == 0)
            mvoice_trigger(&m_bass, t->bass_root[bar], t->bass_wave,
                           t->bass_gain, 4, t->bass_sustain, t->bass_decay);
        else if (sib == 12)
            mvoice_trigger(&m_bass, t->bass_root[bar] + 7, t->bass_wave,
                           t->bass_gain * 0.8f, 4, t->bass_sustain, t->bass_decay);
        break;
    case BASS_QUARTERS:
        if ((sib & 3) == 0) {
            static const signed char off[4] = {0, 7, 12, 7};
            mvoice_trigger(&m_bass, t->bass_root[bar] + off[sib / 4],
                           t->bass_wave, t->bass_gain, 4,
                           t->bass_sustain, t->bass_decay);
        }
        break;
    case BASS_PULSE:                    /* baixo pulsante em semicolcheias */
        mvoice_trigger(&m_bass, t->bass_root[bar] + BOSS_BASS_OFF[sib],
                       t->bass_wave, t->bass_gain, 2,
                       t->bass_sustain, t->bass_decay);
        break;
    case BASS_DAWN:
        if (sib == 0)
            mvoice_trigger(&m_bass, t->bass_root[bar], t->bass_wave,
                           t->bass_gain, 6, t->bass_sustain, t->bass_decay);
        else if (sib == 8)
            mvoice_trigger(&m_bass, t->bass_root[bar] + 7, t->bass_wave,
                           t->bass_gain * 0.85f, 6, t->bass_sustain, t->bass_decay);
        break;
    case BASS_TIDE:                     /* balanco de barco: 0, quinta, oitava */
        if (sib == 0)
            mvoice_trigger(&m_bass, t->bass_root[bar], t->bass_wave,
                           t->bass_gain, 5, t->bass_sustain, t->bass_decay);
        else if (sib == 6)
            mvoice_trigger(&m_bass, t->bass_root[bar] + 7, t->bass_wave,
                           t->bass_gain * 0.75f, 5, t->bass_sustain, t->bass_decay);
        else if (sib == 12)
            mvoice_trigger(&m_bass, t->bass_root[bar] + 12, t->bass_wave,
                           t->bass_gain * 0.55f, 5, t->bass_sustain, t->bass_decay);
        break;
    case BASS_SPARSE:                   /* drone do deserto: so a fundamental */
        if (sib == 0)
            mvoice_trigger(&m_bass, t->bass_root[bar], t->bass_wave,
                           t->bass_gain, 8, t->bass_sustain, t->bass_decay);
        else if (sib == 12)
            mvoice_trigger(&m_bass, t->bass_root[bar] + 7, t->bass_wave,
                           t->bass_gain * 0.45f, 8, t->bass_sustain, t->bass_decay);
        break;
    case BASS_TOLL:                     /* badalada grave deslocada (0 e 10) */
        if (sib == 0)
            mvoice_trigger(&m_bass, t->bass_root[bar], t->bass_wave,
                           t->bass_gain, 4, t->bass_sustain, t->bass_decay);
        else if (sib == 10)
            mvoice_trigger(&m_bass, t->bass_root[bar], t->bass_wave,
                           t->bass_gain * 0.8f, 4, t->bass_sustain, t->bass_decay);
        break;
    }
    if (step % t->arp_div == 0) {
        int idx = t->arp_pat[(step / t->arp_div) % t->arp_pat_len];
        int midi = t->chord_root[bar] + t->arp_octave
                 + CHORD_IV[t->chord_type[bar]][idx];
        mvoice_trigger(&m_arp, midi, t->arp_wave, t->arp_gain, 2, 0.0f,
                       t->arp_decay);
    }
    if (sib == 0 && t->pad_gain > 0.0f) {   /* pad: tercas/quintas, glide suave */
        m_pad1.freq_target = midi_freq[(t->chord_root[bar] - 12
            + CHORD_IV[t->chord_type[bar]][1]) & 127];
        m_pad2.freq_target = midi_freq[(t->chord_root[bar] - 12
            + CHORD_IV[t->chord_type[bar]][2]) & 127];
        m_pad1.active = m_pad2.active = 1;
        m_pad1.wave = m_pad2.wave = W_SINE;
        m_pad1.gain = m_pad2.gain = t->pad_gain * 0.5f;
        m_pad1.env = m_pad2.env = 1.0f;
        m_pad1.sustain = m_pad2.sustain = 1.0f;
        m_pad1.attack = m_pad2.attack = 1;
        m_pad1.age = m_pad2.age = 1;
        m_pad1.decay = m_pad2.decay = 0.0f;
    }
}

static void switch_theme(int theme) {
    cur_theme = theme;
    seq_step = 0; seq_pos = 0;
    m_lead.active = m_bass.active = m_arp.active = 0;
    m_pad1.active = m_pad2.active = 0;
    if (theme != MUS_OFF) {
        const Theme *t = &THEMES[theme];
        seq_step_len = SRATE * 60 / (t->bpm * 4);   /* semicolcheia */
        if (t->pad_gain > 0.0f) {       /* pad ja nasce na nota (fade cobre) */
            m_pad1.freq = m_pad1.freq_target = midi_freq[(t->chord_root[0] - 12
                + CHORD_IV[t->chord_type[0]][1]) & 127];
            m_pad2.freq = m_pad2.freq_target = midi_freq[(t->chord_root[0] - 12
                + CHORD_IV[t->chord_type[0]][2]) & 127];
            m_pad1.phase = 0.25f; m_pad2.phase = 0.25f;
        }
        seq_trigger_step(0);
    }
}

static float music_sample(void) {
    float v;
    int req = req_theme;
    if (req != cur_theme && !fading_out) {
        if (cur_theme == MUS_OFF || music_fade < 0.02f) {
            switch_theme(req);
            music_fade = 0.0f;
        } else fading_out = 1;          /* fade curto antes de trocar */
    }
    if (fading_out) {
        if (req == cur_theme) fading_out = 0;
        else {
            music_fade -= 1.0f / (0.09f * SRATE);
            if (music_fade <= 0.0f) {
                music_fade = 0.0f; fading_out = 0;
                switch_theme(req_theme);
            }
        }
    } else if (cur_theme != MUS_OFF && music_fade < 1.0f) {
        music_fade += 1.0f / (0.16f * SRATE);
        if (music_fade > 1.0f) music_fade = 1.0f;
    }
    if (cur_theme == MUS_OFF) return 0.0f;
    /* pad desliza para a nota do compasso (fase continua, sem clique) */
    m_pad1.freq += (m_pad1.freq_target - m_pad1.freq) * 0.0006f;
    m_pad2.freq += (m_pad2.freq_target - m_pad2.freq) * 0.0006f;
    v = mvoice_sample(&m_lead) + mvoice_sample(&m_bass)
      + mvoice_sample(&m_arp) + mvoice_sample(&m_pad1)
      + mvoice_sample(&m_pad2);
    if (++seq_pos >= seq_step_len) {
        seq_pos = 0;
        seq_step = (seq_step + 1) % (THEMES[cur_theme].bars * 16);
        seq_trigger_step(seq_step);
    }
    return v * music_fade;
}

/* ------------------------------------------------------------------ efeitos */
enum { ENV_DECAY, ENV_PLUCK, ENV_SUSTAIN, ENV_RISE };
typedef struct {
    short dur_ms, f0, f1;               /* oscilador principal (glide f0->f1) */
    short a0, a1;                       /* oscilador auxiliar */
    unsigned char wave, wave2, gain, gain2, env;    /* ganhos em % */
} Seg;
#define SEG(d,f0,f1,w,g,e)        {d,f0,f1,0,0,w,W_NONE,g,0,e}
#define SEG2(d,f0,f1,w,g,a0,a1,w2,g2,e) {d,f0,f1,a0,a1,w,w2,g,g2,e}
#define NOTE(d,f,w,g)             SEG(d,f,f,w,g,ENV_DECAY)
#define REST(d)                   {d,0,0,0,0,W_NONE,W_NONE,0,0,ENV_SUSTAIN}
#define ENDSEG                    {0,0,0,0,0,W_NONE,W_NONE,0,0,ENV_DECAY}

static const Seg SFX_CURSOR_SEGS[]   = { NOTE(45,880,W_SQUARE,30), ENDSEG };
static const Seg SFX_CONFIRM_SEGS[]  = { NOTE(60,659,W_SQUARE,38),
                                         NOTE(115,988,W_SQUARE,38), ENDSEG };
static const Seg SFX_CANCEL_SEGS[]   = { NOTE(60,494,W_SQUARE,36),
                                         NOTE(115,330,W_SQUARE,36), ENDSEG };
static const Seg SFX_SWORD_SEGS[]    = { /* ruido varrido subindo e caindo */
    SEG2(70,600,4200,W_NOISE,75, 900,1500,W_TRI,18,ENV_RISE),
    SEG2(125,4200,650,W_NOISE,75, 1500,480,W_TRI,14,ENV_DECAY), ENDSEG };
static const Seg SFX_SPIN_SEGS[]     = {
    SEG2(160,700,5200,W_NOISE,85, 600,1300,W_TRI,20,ENV_RISE),
    SEG2(195,5200,800,W_NOISE,85, 1300,420,W_TRI,16,ENV_DECAY), ENDSEG };
static const Seg SFX_HIT_SEGS[]      = {
    SEG2(95,240,105,W_SQUARE,58, 2600,900,W_NOISE,38,ENV_PLUCK), ENDSEG };
static const Seg SFX_HURT_SEGS[]     = {
    SEG2(195,392,174,W_SQUARE,60, 1800,500,W_NOISE,26,ENV_DECAY), ENDSEG };
static const Seg SFX_ENEMY_DIE_SEGS[]= {
    SEG2(305,620,72,W_SQUARE,54, 1600,240,W_NOISE,34,ENV_DECAY), ENDSEG };
static const Seg SFX_PICKUP_SEGS[]   = { NOTE(55,880,W_SQUARE,36),
                                         NOTE(125,1319,W_SQUARE,36), ENDSEG };
static const Seg SFX_RUPEE_SEGS[]    = { NOTE(55,988,W_SQUARE,34),
                                         NOTE(155,1319,W_SQUARE,34), ENDSEG };
static const Seg SFX_CHEST_SEGS[]    = { /* bau: brilho cristalino subindo */
    NOTE(95,784,W_CRYSTAL,48), NOTE(95,988,W_CRYSTAL,48),
    NOTE(95,1175,W_CRYSTAL,48), NOTE(350,1568,W_CRYSTAL,52), ENDSEG };
static const Seg SFX_GATE_SEGS[]     = { /* grade: estrondo grave + tranca */
    SEG2(430,420,260,W_NOISE,46, 62,46,W_SQUARE,28,ENV_SUSTAIN),
    SEG(210,330,330,W_METAL,42,ENV_DECAY), ENDSEG };
static const Seg SFX_SWITCH_SEGS[]   = {
    SEG(40,900,900,W_METAL,42,ENV_PLUCK), NOTE(95,660,W_TRI,44), ENDSEG };
static const Seg SFX_BOOMERANG_SEGS[]= {
    SEG2(155,520,940,W_TRI,48, 1800,2600,W_NOISE,22,ENV_RISE),
    SEG2(185,940,470,W_TRI,48, 2600,1500,W_NOISE,20,ENV_DECAY), ENDSEG };
static const Seg SFX_ARROW_SEGS[]    = {
    SEG2(95,5200,2400,W_NOISE,42, 1500,750,W_TRI,16,ENV_DECAY), ENDSEG };
static const Seg SFX_BOMB_SEGS[]     = { /* bomba colocada: clique + baque */
    NOTE(30,950,W_SQUARE,30),
    SEG(135,210,92,W_SINE,62,ENV_PLUCK), ENDSEG };
static const Seg SFX_EXPLOSION_SEGS[]= { /* ruido grave + sub descendo */
    SEG2(720,1050,55,W_NOISE,95, 135,33,W_SINE,82,ENV_DECAY), ENDSEG };
static const Seg SFX_SHIELD_SEGS[]   = { /* clang metalico */
    SEG(305,1244,1244,W_METAL,78,ENV_DECAY), ENDSEG };
static const Seg SFX_REFLECT_SEGS[]  = { /* reflexo cristalino */
    SEG2(245,1568,2093,W_CRYSTAL,52, 3136,4186,W_SINE,16,ENV_DECAY), ENDSEG };
static const Seg SFX_BEAM_SEGS[]     = {
    SEG2(205,1750,620,W_SQ25,52, 2600,930,W_CRYSTAL,24,ENV_DECAY), ENDSEG };
static const Seg SFX_BOSS_HIT_SEGS[] = {
    SEG2(175,523,523,W_METAL,62, 185,92,W_SQUARE,36,ENV_DECAY), ENDSEG };
static const Seg SFX_BOSS_DIE_SEGS[] = {
    NOTE(155,392,W_SQUARE,55), NOTE(155,330,W_SQUARE,55),
    NOTE(155,262,W_SQUARE,55), NOTE(200,196,W_SQUARE,58),
    SEG2(760,1050,55,W_NOISE,95, 135,33,W_SINE,85,ENV_DECAY), ENDSEG };
static const Seg SFX_FANFARE_SEGS[]  = {
    NOTE(125,523,W_LEAD,66), NOTE(125,659,W_LEAD,66),
    NOTE(125,784,W_LEAD,66), NOTE(325,1047,W_LEAD,72),
    NOTE(125,784,W_LEAD,66), NOTE(540,1047,W_LEAD,74), ENDSEG };
static const Seg SFX_HEAL_SEGS[]     = {
    NOTE(95,659,W_CRYSTAL,44), NOTE(95,784,W_CRYSTAL,44),
    NOTE(95,988,W_CRYSTAL,44), NOTE(310,1319,W_CRYSTAL,48), ENDSEG };
static const Seg SFX_LOCKED_SEGS[]   = {
    SEG(85,196,196,W_METAL,55,ENV_PLUCK), REST(45),
    SEG(115,175,175,W_METAL,55,ENV_PLUCK), ENDSEG };
static const Seg SFX_PUSH_SEGS[]     = { /* bloco arrastando (re-disparavel) */
    SEG2(235,260,210,W_NOISE,26, 68,60,W_SINE,18,ENV_SUSTAIN), ENDSEG };
static const Seg SFX_SPLASH_SEGS[]   = {
    SEG2(95,900,2100,W_NOISE,55, 420,660,W_SINE,22,ENV_RISE),
    SEG2(285,2100,420,W_NOISE,55, 660,190,W_SINE,18,ENV_DECAY), ENDSEG };
static const Seg SFX_TELEPORT_SEGS[] = {
    SEG2(265,392,1568,W_SINE,50, 784,3136,W_CRYSTAL,20,ENV_RISE),
    SEG2(245,1568,523,W_SINE,46, 3136,1046,W_CRYSTAL,16,ENV_DECAY), ENDSEG };
static const Seg SFX_CHARGE_SEGS[]   = { /* carga do giro subindo */
    SEG2(525,320,1180,W_SQ25,48, 640,2360,W_SINE,16,ENV_RISE), ENDSEG };
static const Seg SFX_DOOR_SEAL_SEGS[]= { /* portas selando: arrasto + baque */
    SEG2(285,340,220,W_NOISE,54, 66,49,W_SQUARE,34,ENV_SUSTAIN),
    SEG2(350,147,147,W_METAL,70, 49,41,W_SINE,48,ENV_DECAY), ENDSEG };
static const Seg SFX_STUN_SEGS[]     = { /* tontura: passarinhos girando */
    SEG2(90,1568,2093,W_CRYSTAL,44, 3136,4186,W_SINE,14,ENV_PLUCK),
    SEG2(90,2093,1568,W_CRYSTAL,44, 4186,3136,W_SINE,14,ENV_PLUCK),
    SEG2(90,1568,2093,W_CRYSTAL,40, 3136,4186,W_SINE,12,ENV_PLUCK),
    SEG2(170,2093,1175,W_CRYSTAL,40, 4186,2350,W_SINE,12,ENV_DECAY), ENDSEG };
static const Seg SFX_HOOK_SEGS[]     = { /* gancho: corrente tilintando + fisgada */
    SEG2(26,2350,2350,W_METAL,30, 6500,6500,W_NOISE,10,ENV_PLUCK),
    SEG2(26,1870,1870,W_METAL,26, 5800,5800,W_NOISE,9,ENV_PLUCK),
    SEG2(26,2630,2630,W_METAL,30, 7000,7000,W_NOISE,10,ENV_PLUCK),
    SEG2(26,1710,1710,W_METAL,24, 5200,5200,W_NOISE,8,ENV_PLUCK),
    SEG2(190,1319,1319,W_METAL,56, 196,98,W_SINE,42,ENV_DECAY), ENDSEG };
static const Seg SFX_DASH_SEGS[]     = { /* capa do vento: rajada suave e larga */
    SEG2(110,500,2600,W_NOISE,60, 300,700,W_SINE,10,ENV_RISE),
    SEG2(190,2600,400,W_NOISE,60, 700,220,W_SINE,8,ENV_DECAY), ENDSEG };
static const Seg SFX_HAMMER_SEGS[]   = { /* martelo: pancada grave + anel metalico */
    SEG2(180,150,48,W_SINE,95, 900,180,W_NOISE,50,ENV_PLUCK),
    SEG(220,466,466,W_METAL,24,ENV_DECAY), ENDSEG };
static const Seg SFX_BELL_SEGS[]     = { /* sino do eclipse: badalada cristalina */
    SEG2(1150,880,880,W_METAL,64, 440,440,W_CRYSTAL,28,ENV_DECAY), ENDSEG };
static const Seg SFX_GLASS_SEGS[]    = { /* pele de vidro: estilhaços suaves */
    SEG2(70,3600,3200,W_CRYSTAL,34, 7000,5200,W_NOISE,20,ENV_PLUCK),
    SEG2(90,3100,2700,W_CRYSTAL,30, 6000,4200,W_NOISE,16,ENV_PLUCK),
    SEG2(260,2400,1900,W_CRYSTAL,26, 4800,2600,W_NOISE,12,ENV_DECAY), ENDSEG };

static const Seg SFX_ROLL_SEGS[]     = { /* rolamento: roupa/poeira girando */
    SEG2(90,700,1900,W_NOISE,44, 240,420,W_SINE,14,ENV_RISE),
    SEG2(150,1900,500,W_NOISE,44, 420,180,W_SINE,12,ENV_DECAY), ENDSEG };
static const Seg SFX_SECRET_HINT_SEGS[] = { /* v16: jinglezinho de
    segredo por perto: arpejo cristalino suave e misterioso */
    NOTE(110,1319,W_CRYSTAL,30), REST(60),
    NOTE(110,1568,W_CRYSTAL,30), REST(60),
    NOTE(130,2093,W_CRYSTAL,32), REST(80),
    NOTE(320,1568,W_CRYSTAL,28), ENDSEG };

static const Seg *const SFX_DEFS[SFX_COUNT] = {
    [SFX_CURSOR] = SFX_CURSOR_SEGS,     [SFX_CONFIRM] = SFX_CONFIRM_SEGS,
    [SFX_CANCEL] = SFX_CANCEL_SEGS,     [SFX_SWORD] = SFX_SWORD_SEGS,
    [SFX_SPIN] = SFX_SPIN_SEGS,         [SFX_HIT] = SFX_HIT_SEGS,
    [SFX_HURT] = SFX_HURT_SEGS,         [SFX_ENEMY_DIE] = SFX_ENEMY_DIE_SEGS,
    [SFX_PICKUP] = SFX_PICKUP_SEGS,     [SFX_RUPEE] = SFX_RUPEE_SEGS,
    [SFX_CHEST] = SFX_CHEST_SEGS,       [SFX_GATE] = SFX_GATE_SEGS,
    [SFX_SWITCH] = SFX_SWITCH_SEGS,     [SFX_BOOMERANG] = SFX_BOOMERANG_SEGS,
    [SFX_ARROW] = SFX_ARROW_SEGS,       [SFX_BOMB] = SFX_BOMB_SEGS,
    [SFX_EXPLOSION] = SFX_EXPLOSION_SEGS, [SFX_SHIELD] = SFX_SHIELD_SEGS,
    [SFX_REFLECT] = SFX_REFLECT_SEGS,   [SFX_BEAM] = SFX_BEAM_SEGS,
    [SFX_BOSS_HIT] = SFX_BOSS_HIT_SEGS, [SFX_BOSS_DIE] = SFX_BOSS_DIE_SEGS,
    [SFX_FANFARE] = SFX_FANFARE_SEGS,   [SFX_HEAL] = SFX_HEAL_SEGS,
    [SFX_LOCKED] = SFX_LOCKED_SEGS,     [SFX_PUSH] = SFX_PUSH_SEGS,
    [SFX_SPLASH] = SFX_SPLASH_SEGS,     [SFX_TELEPORT] = SFX_TELEPORT_SEGS,
    [SFX_CHARGE] = SFX_CHARGE_SEGS,     [SFX_DOOR_SEAL] = SFX_DOOR_SEAL_SEGS,
    [SFX_STUN] = SFX_STUN_SEGS,         [SFX_HOOK] = SFX_HOOK_SEGS,
    [SFX_DASH] = SFX_DASH_SEGS,         [SFX_HAMMER] = SFX_HAMMER_SEGS,
    [SFX_BELL] = SFX_BELL_SEGS,         [SFX_GLASS] = SFX_GLASS_SEGS,
    [SFX_ROLL] = SFX_ROLL_SEGS,         [SFX_SECRET_HINT] = SFX_SECRET_HINT_SEGS
};

typedef struct {
    int active, id, seg_idx, seg_pos, seg_len, env_type;
    unsigned int start_seq;
    float env, decay_coeff;
    /* oscilador principal e auxiliar */
    float phase, freq, freq_step, alpha, alpha_step, comp, comp_step, lp;
    float phase2, freq2, freq2_step, alpha2, alpha2_step, comp2, comp2_step, lp2;
    unsigned int noise, noise2;
    int wave, wave2;
    float gain, gain2;
} SVoice;

static SVoice sfx_voices[MAX_SFX_VOICES];
static unsigned int sfx_start_counter = 0;
static long sfx_last_start[SFX_COUNT];
static long total_samples = 0;

/* passa-baixas de 1 polo p/ ruido: alpha e compensacao de ganho pelo corte */
static void noise_params(float cutoff, float *alpha, float *comp) {
    float a = cutoff / (cutoff + 2500.0f);
    float c;
    if (a < 0.02f) a = 0.02f;
    if (a > 0.95f) a = 0.95f;
    c = 0.9f / (float)sqrt(a);
    if (c > 3.2f) c = 3.2f;
    *alpha = a; *comp = c;
}

static void svoice_start_seg(SVoice *v) {
    const Seg *s = &SFX_DEFS[v->id][v->seg_idx];
    float a0, c0, a1, c1;
    if (s->dur_ms <= 0) { v->active = 0; return; }
    v->seg_len = s->dur_ms * SRATE / 1000;
    if (v->seg_len < 1) v->seg_len = 1;
    v->seg_pos = 0;
    v->wave = s->wave; v->wave2 = s->wave2;
    v->gain = s->gain * 0.009f;         /* % -> amplitude (95% = 0.855) */
    v->gain2 = s->gain2 * 0.009f;
    v->env_type = s->env;
    v->env = 1.0f;
    v->decay_coeff = (float)exp(-(s->env == ENV_PLUCK ? 5.5 : 3.2)
                                 / (double)v->seg_len);
    v->phase = 0.25f; v->phase2 = 0.25f;
    v->freq = s->f0;
    v->freq_step = (float)(s->f1 - s->f0) / (float)v->seg_len;
    v->freq2 = s->a0;
    v->freq2_step = (float)(s->a1 - s->a0) / (float)v->seg_len;
    noise_params(s->f0 > 0 ? s->f0 : 1000, &a0, &c0);
    noise_params(s->f1 > 0 ? s->f1 : 1000, &a1, &c1);
    v->alpha = a0; v->comp = c0;
    v->alpha_step = (a1 - a0) / (float)v->seg_len;
    v->comp_step = (c1 - c0) / (float)v->seg_len;
    noise_params(s->a0 > 0 ? s->a0 : 1000, &a0, &c0);
    noise_params(s->a1 > 0 ? s->a1 : 1000, &a1, &c1);
    v->alpha2 = a0; v->comp2 = c0;
    v->alpha2_step = (a1 - a0) / (float)v->seg_len;
    v->comp2_step = (c1 - c0) / (float)v->seg_len;
}

static void sfx_start_voice(int id) {
    int i, slot = -1;
    long cooldown;
    /* sons longos/contínuos nao empilham consigo mesmos */
    if (id == SFX_CHARGE || id == SFX_PUSH || id == SFX_FANFARE
        || id == SFX_CHEST || id == SFX_BOSS_DIE) {
        for (i = 0; i < MAX_SFX_VOICES; i++)
            if (sfx_voices[i].active && sfx_voices[i].id == id) return;
    }
    cooldown = (id == SFX_CURSOR) ? SRATE * 30 / 1000
             : (id == SFX_SWORD || id == SFX_SPIN || id == SFX_HIT
                || id == SFX_HOOK || id == SFX_DASH || id == SFX_HAMMER)
               ? SRATE * 45 / 1000 : SRATE * 18 / 1000;
    if (total_samples - sfx_last_start[id] < cooldown
        && sfx_last_start[id] > 0) return;
    for (i = 0; i < MAX_SFX_VOICES; i++)
        if (!sfx_voices[i].active) { slot = i; break; }
    if (slot < 0) {                     /* rouba a voz mais antiga */
        slot = 0;
        for (i = 1; i < MAX_SFX_VOICES; i++)
            if (sfx_voices[i].start_seq < sfx_voices[slot].start_seq) slot = i;
    }
    {
        SVoice *v = &sfx_voices[slot];
        v->active = 1; v->id = id; v->seg_idx = 0;
        v->start_seq = ++sfx_start_counter;
        v->lp = 0.0f; v->lp2 = 0.0f;
        v->noise = 0x1234567u ^ (unsigned int)id * 2654435761u
                 ^ v->start_seq * 40503u;
        if (!v->noise) v->noise = 0x9E3779B9u;
        v->noise2 = v->noise ^ 0x85EBCA6Bu;
        sfx_last_start[id] = total_samples;
        svoice_start_seg(v);
    }
}

static float noise_sample(unsigned int *state, float *lp,
                          float alpha, float comp) {
    float raw;
    *state = *state * 1664525u + 1013904223u;
    raw = (float)((int)((*state >> 8) & 0xFFFFu) - 32768) / 32768.0f;
    *lp += alpha * (raw - *lp);
    return *lp * comp;
}

static float svoice_sample(SVoice *v) {
    float env, out = 0.0f, progress;
    int attack = SRATE * 3 / 1000, release = SRATE * 14 / 1000, left;
    if (!v->active) return 0.0f;
    progress = (float)v->seg_pos / (float)v->seg_len;
    switch (v->env_type) {
    case ENV_RISE:    env = 0.18f + 0.82f * progress; break;
    case ENV_SUSTAIN: env = 1.0f; break;
    default:          /* DECAY / PLUCK */
        if (v->seg_pos >= attack) v->env *= v->decay_coeff;
        env = v->env;
        break;
    }
    if (v->seg_pos < attack) env *= (float)(v->seg_pos + 1) / (float)attack;
    left = v->seg_len - v->seg_pos;
    if ((v->env_type == ENV_SUSTAIN || v->env_type == ENV_RISE)
        && left < release)
        env *= (float)left / (float)release;
    if (v->wave == W_NOISE)
        out += noise_sample(&v->noise, &v->lp, v->alpha, v->comp) * v->gain;
    else if (v->wave != W_NONE)
        out += wave_sample(v->wave, v->phase, env) * v->gain;
    if (v->wave2 == W_NOISE)
        out += noise_sample(&v->noise2, &v->lp2, v->alpha2, v->comp2) * v->gain2;
    else if (v->wave2 != W_NONE)
        out += wave_sample(v->wave2, v->phase2, env) * v->gain2;
    out *= env;
    v->phase += v->freq / SRATE;
    if (v->phase >= 1.0f) v->phase -= (int)v->phase;
    v->phase2 += v->freq2 / SRATE;
    if (v->phase2 >= 1.0f) v->phase2 -= (int)v->phase2;
    v->freq += v->freq_step;   v->freq2 += v->freq2_step;
    v->alpha += v->alpha_step; v->comp += v->comp_step;
    v->alpha2 += v->alpha2_step; v->comp2 += v->comp2_step;
    if (++v->seg_pos >= v->seg_len) {
        v->seg_idx++;
        svoice_start_seg(v);            /* proximo segmento ou desativa */
    }
    return out;
}

/* ------------------------------------------------------------------ mixagem */
static float cur_music_gain = 1.12f;    /* acompanha o padrao ALTO */
static float cur_sfx_gain = 1.0f;

void audio_mix(short *out, int n_samples) {
    int i, j;
    ensure_init();
    if (!out || n_samples <= 0) return;
    if (total_samples == 0) {           /* primeira mixagem: volume ja exato */
        cur_music_gain = MUSIC_GAIN[req_music_vol];
        cur_sfx_gain = SFX_GAIN[req_sfx_vol];
    }
    for (i = 0; i < n_samples; i++) {
        float x, sfx = 0.0f;
        if ((i & 63) == 0) {            /* drena a fila de efeitos */
            while (sfx_q_tail != sfx_q_head) {
                int id = sfx_q[sfx_q_tail];
                __sync_synchronize();
                sfx_q_tail = (sfx_q_tail + 1) & (SFX_QUEUE_N - 1);
                sfx_start_voice(id);
            }
        }
        /* volume suavizado (~11 ms) para nao clicar ao mudar nas opcoes */
        cur_music_gain += (MUSIC_GAIN[req_music_vol] - cur_music_gain) * 0.004f;
        cur_sfx_gain += (SFX_GAIN[req_sfx_vol] - cur_sfx_gain) * 0.004f;
        for (j = 0; j < MAX_SFX_VOICES; j++)
            if (sfx_voices[j].active) sfx += svoice_sample(&sfx_voices[j]);
        x = music_sample() * cur_music_gain + sfx * cur_sfx_gain;
        out[i] = (short)(soft_clip(x) * 32767.0f);
        total_samples++;
    }
}
