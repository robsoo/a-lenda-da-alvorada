/* A Lenda da Alvorada - logica de jogo (sem SDL, C99, deterministico).
 * Contrato: game.h. Coordenadas px/py = centro dos pes (pixels logicos),
 * sala 16x10 tiles de 10px em y=16..115. Runtime da sala reseta ao
 * sair/voltar; flags persistentes guardam o progresso.
 *
 * Convencoes internas (render/content programam contra o mesmo game.h):
 * - fade_t = nivel de preto 0..16; fade_dir 1 escurecendo, -1 clareando.
 * - torches_lit = bitmask das tochas (ordem de leitura do grid).
 * - puzzle_state: ponte 0 baixa/1 alta; demais puzzles usam puzzle_done
 *   interno + puzzle_flag. puzzle_t: timer (tochas/grade temporizada).
 * - boss.state: 0 ativo, 1 telegrafo, 2 ataque/vulneravel (Naiara emersa),
 *   3 atordoado/cansado (vulneravel), 4 submersa (Naiara), 5 salto.
 * - enemy.state: leever 0 enterrado/1 emergindo/2 superficie; slime
 *   0 parado/1 pulando; aranha 0 espreita/1 telegrafo do bote/2 bote/
 *   3 pausa; ENEMY_STATE_SPAWNING (9) = surgindo (wave/invocado, t
 *   contando, invisivel/inofensivo, poeira; ver game.h); demais 0.
 * - enemy.stun_t > 0: tonto pelo bumerangue (sem dano, so tontura;
 *   parado, sem contato; dos chefes so o Aldan atordoa, com
 * cooldown anti-loop). Slime morto tonto so
 *   divide quando a tontura acaba. Bumerangue voa nas 8 direcoes
 *   do D-pad, acerta cada alvo uma vez por arremesso, aciona
 *   cristais e traz pickups. Nenhum inimigo nasce a menos de
 *   SPAWN_MIN_DIST do heroina (reposiciona p/ tile livre valido).
 * - Proj type 7 = bomba plantada (t = fusivel), 8 = onda de choque visual.
 * - message_id/message_t tambem servem de faixa (banner) sem trocar de modo
 *   em situacoes urgentes (grade temporizada, porta trancada). Nao ha
 *   objetivo fixo no rodape: o objetivo da sala atual
 *   (ROOMS[g.room].objective_pt/en) e mostrado pelo render no pause;
 *   a logica nao depende de texto inferior nenhum.
 * - reward_power: 0..9 = atributo de chefe (tela de celebracao);
 *   100+RW_* = apresentacao de conteudo de bau na mesma MODE_REWARD
 *   (heroina erguendo o item; render mostra nome/descricao pelo RW_*:
 *   itens novos TX_HOOK..TX_ICE_BOOTS, TX_SWORD_LONG/TX_SHIELD_STEEL/
 *   TX_RUPEE_BAG/TX_POTION_BIG; chave TX_KEY_GOT, coracao TX_HEART_GOT,
 *   fragmento TX_FRAGMENT, segredo TX_SECRET_GOT, rupias/flechas/
 *   bombas/pocao TX_GOT_ITEM + nome do item). Fecha so com A/B.
 * - Titulo (menu_sel = indice nesta lista; render espelha):
 *   sem save: Novo, Opcoes. Com save: Continuar, NG+, Novo, Opcoes.
 *   Com FL_GAME_BEATEN: Continuar, NG+, Novo, Crepusculo (TX_TWILIGHT),
 *   Arena (TX_ARENA), Opcoes.
 * - Lojas (shop_sel = indice; ultimo = TX_LEAVE; render espelha):
 *   Tomas: curar8 flechas10 bombas12 pocao25 escudo-reforcado50.
 *   Marina: curar8 flechas10 bombas12 pocao25 pocao-grande40
 *     flechas-fogo30(x5) flechas-gelo30(x5).
 *   Bia: espada-longa300 escudo-aco180 curar8.
 *   Otto: bolsa150/400 escudo-espelhado250 coracao-temp20 isca10
 *     pocao-grande40 flechas-fogo30 flechas-gelo30.
 *   Rui: trocar-isca(->50 rupias) pescar10.
 * - Projetis novos: 9 gancho, 10 flecha de fogo, 11 flecha de gelo,
 *   12 ancora da Ondina. SELECT alterna tipo de flecha (banner avisa).
 * - boss.state novos: Ondina 6 redemoinho/7 ancora girando;
 *   Verme 4 enterrado/8 investida (3 = boca aberta vulneravel);
 *   Eclipse 6 sombra invulneravel (3 = sino, vulneravel).
 * - puzzle_state ato 3: mare 0 baixa/1 alta; luz-sombra 0 luz/1 sombra;
 *   mirage = indice do cristal verdadeiro; demais 0/1 resolvido.
 * - ala Girassol: espelhos/placas usam puzzle_step (progresso) +
 *   torches_lit (lampadas de progresso no topo); placas guardam a
 *   ultima placa pisada em puzzle_state (0 = nenhuma, senao idx+1).
 *   Resetam ao sair/entrar; resolvido fica na puzzle_flag.
 * - reward_power 8/9 = Vento Calmo / Luz da Alvorada (bits 256/512).
 * - IA de chefes: escolha de golpe por distancia sem repetir o
 *   ultimo, fintas no telegrafo, combos em furia, reposicionamento,
 *   previsao de rolamento as vezes e busca ao ponto antigo com a capa.
 * - Giro da Aurora: 1,5x o corte (meios-pontos no chefe; inimigo
 *   arredonda p/ cima), carga continua o custo. Coracoes cheios
 *   aumentam o raio do giro (mais ainda com Lamina de Luz).
 */
#include "game.h"

/* ------------------------------------------------------------ constantes */
#define PLAYER_SPEED 55.0f
#define DT (1.0f / 60.0f)
#define POW_GIRO 1
#define POW_PEDRA 2
#define POW_LUZ 4
#define POW_MARE 8
#define POW_REFLEXO 16
#define POW_MARES 32
#define POW_VIDRO 64
#define POW_ECLIPSE 128
#define POW_VENTO 256
#define POW_LUZ_ALVORADA 512
#define POW_PASSO_CRISTAL 1024
#define POW_AURORA_ETERNA 2048
#define POW_ALL 4095
#define ENTER_INTRO 1
#define ENTER_CHECKPOINT 2
#define ENTER_SEAL 4
#define SRC_SWORD 0
#define SRC_BOOMERANG 1
#define SRC_ARROW 2
#define SRC_BEAM 3
#define SRC_BOMB 4
#define SRC_REFLECTED 5
#define SRC_HAMMER 6
#define SRC_HOOK 7
#define REWARD_CHEST_BASE 100      /* reward_power = base + RW_* (bau) */

static const int DIR_X[4] = { 0, 0, -1, 1 };   /* 0 baixo 1 cima 2 esq 3 dir */
static const int DIR_Y[4] = { 1, -1, 0, 0 };
/* vida em golpes de espada (hp interno = dobro, em meios-pontos;
 * Aldan suavizado: 18 -> 12, primeiro chefe ensina, nao barra) */
static const int BOSS_HP[13] = { 0, 12, 16, 22, 24, 26, 34, 36, 42, 40, 48, 44, 54 };
/* ordem da arena: 10 antigos + Prisma + Coracao (12 chefes) */
static const int ARENA_BOSSES[12] = {
    BOSS_ALDAN, BOSS_GOLEM, BOSS_ELIO, BOSS_NAIARA, BOSS_ESPELHO,
    BOSS_ONDINA, BOSS_VERME, BOSS_ECLIPSE, BOSS_CORUJA, BOSS_GUARDIAO,
    BOSS_PRISMA, BOSS_CORACAO
};
#define ALDAN_STUN_FRAMES 90        /* 1,5s de janela p/ espada */
#define ALDAN_STUN_COOLDOWN 360     /* 6s entre atordoamentos */
static const int ENEMY_HP[16] = { 0, 3, 2, 2, 3, 4, 2, 3, 4, 4, 3, 5, 3, 7, 3, 5 };
/* flags internas livres (misc 175..197; 198+ = portas de chave) */
#define FL_INT_TOMAS_ACT3 175
#define FL_INT_MARINA_ACT3 176
#define FL_INT_ACT3_INTRO_BASE 177  /* + sala-R_TRILHA_PORTO (177..192) */
#define FL_INT_GIRASSOL_BASE 139    /* intros da ala nova: 139..147
                                       (apos segredos 128..138) */

/* ------------------------------------------------------- estado interno */
static int cur_music = -1;
static int quiet = 0;               /* selftest: sem audio/save */
static int suppress_save = 0;       /* debug_goto nao grava */
static int pending_intro = -1;      /* dialogo ao fim do fade */
static int pending_intro_after = 0;
static int pending_aviso = -1;      /* v16: dialogo de aviso pos-intro */
static int pending_final = 0;
static int pending_shop = -1;       /* NPC: abrir loja apos dialogo */
static int pending_seal_msg = 0;
static int puzzle_done = 0;
static float npc_x = 80, npc_y = 60;
static int chest_tx = -1, chest_ty = -1;
static int chest2_tx = -1, chest2_ty = -1;  /* bau extra (2o 'C') */
static float pvx = 0, pvy = 0;      /* velocidade (gelo) */
static int slow_t = 0, mare_t = 0;
static int charge_blocked = 0;
static int prev_music_vol = 3;
static long last_locked_frame = -999;
static long last_push_frame = -999;
static int swing_counter = 0;
/* v15: dialogo avanca com qualquer botao de acao; dialog_age protege
 * contra o mesmo aperto que abriu (e contra mash entre falas) e
 * dialog_swallow engole botoes ainda segurados ao fechar, p/ o aperto
 * nao vazar p/ ataque/item/rolamento/pause/troca de flecha. */
static int dialog_age = 0;
static int dialog_swallow = 0;
static int enemy_hit_mark[MAX_ENEMIES];
static int boss_hit_mark = -1;
static int tile_hit_frame[GRID_W * GRID_H];
static int en_cd[MAX_ENEMIES], en_aux[MAX_ENEMIES];
/* ultimo ponto onde o inimigo "viu" o heroina (reacao com atraso da
 * aranha; tambem congela quando o heroina esta invisivel) */
static float en_seen_x[MAX_ENEMIES], en_seen_y[MAX_ENEMIES];
static int en_seen_t[MAX_ENEMIES];
static float en_kx[MAX_ENEMIES], en_ky[MAX_ENEMIES];
static float block_vx[MAX_BLOCKS], block_vy[MAX_BLOCKS];
static int proj_aux[MAX_PROJ];      /* bumerangue: 0 ida 1 volta; queda: 2 */
static float proj_target_y[MAX_PROJ];
/* bumerangue: um acerto por alvo por arremesso (bits 0..17 inimigos,
 * bit 18 chefe) e um acionamento por tile; pickup trazido por ele */
static unsigned int proj_hit_mask[MAX_PROJ];
static unsigned int proj_tile_mask[MAX_PROJ][(GRID_W * GRID_H + 31) / 32];
static int pickup_carried_by[MAX_PICKUPS];  /* indice do projetil ou -1 */
static int boss_pattern = 0, boss_cd = 0, boss_aux = 0;
static int boss_last_pattern = -1;  /* memoria: nao repetir o golpe */
static int boss_combo = 0;          /* furia: proximo golpe encadeia */
static int boss_feint = 0;          /* finta armada no telegrafo */
static int boss_feint_frames = 0;   /* telegrafo real apos a finta */
static int boss_reposition_cd = 0;  /* reposicionamento em furia */
static int boss_predict_roll = 0;   /* neste rolamento, preve o fim */
static int prev_roll_t = 0;
static float prev_px = 80, prev_py = PLAY_Y + 60;
static float player_vx = 0, player_vy = 0;  /* velocidade estimada */
static int boss_confuse_t = 0;
static int buttons_covered_prev = -1;   /* v14: faixinha so na mudanca */      /* capa: chefe confuso (busca) */
static float boss_seen_x = 80, boss_seen_y = PLAY_Y + 60;
static int naiara_emerged_t = 0;
static int wind_cycle = 0;
static float boss_tx = 0, boss_ty = 0, boss_angle = 0;
static int copy_enemy[MAX_ENEMIES]; /* copias do Espelho (inimigos marcados) */
static struct { int active, dmg_done, dmg; float x, y, r; } shock;
/* ato 3 / modos */
static unsigned char altered_tile[GRID_W * GRID_H]; /* pedra/estaca quebrada,
                                    agua congelada, gelo derretido (sala) */
static int lantern_on = 0;
static int arrow_type = 0;          /* 0 normal 1 fogo 2 gelo (SELECT) */
static float entry_x = 80, entry_y = PLAY_Y + 60;   /* entrada da sala */
static float dash_start_x = 80, dash_start_y = PLAY_Y + 60;
static int dash_grace = 0, ice_crack_t = 0, hook_pull_t = 0;
static float hook_pull_x = 0, hook_pull_y = 0;
static int anchor_phase = 0;        /* ancora da Ondina: 0 ida 1 pausa 2 volta */
static float anchor_tx = 0, anchor_ty = 0;
static int eclipse_cycle_t = 0;     /* luz/sombra/sino da Rainha */
static int arena_saved_valid = 0;
static Game arena_saved;            /* campanha normal durante a arena */
/* slot da campanha crepusculo (save separado no mesmo save.txt) */
typedef struct {
    int valid, checkpoint_room, hp_half, max_hp_half, rupees, keys;
    int arrows, bombs, potions, items, selected, shield_reinforced;
    int secret_blade, powers, fragments, kills, deaths, play_frames;
    int crystal_boots;
    int timer_frames, sword_level, shield_level, rupee_bag;
    int potions_big, fire_arrows, ice_arrows, bait, temp_heart_half;
    float checkpoint_x, checkpoint_y;
    int resume_room, resume_dir, resume_valid;   /* v14: Continuar exato */
    float resume_x, resume_y;
    unsigned char flags[FLAG_BYTES];
    unsigned char visited[12];       /* v16: salas visitadas (mapa) */
    int visited_valid;              /* 0 = save antigo, derivar */
} CampaignSlot;
static CampaignSlot tw_slot;        /* crepusculo guardado */
static CampaignSlot normal_slot;    /* normal guardado (jogando crepusculo) */

/* ------------------------------------------------------- declaracoes */
static void sfx(int id);
static void set_music(int theme);
static void music_for_context(void);
static void save_game(void);
static void save_if_has(void);
static void show_banner(int tx, int frames);
static void show_message(int tx);
static void burst(float x, float y, unsigned int color, int n, float speed);
static void update_particles(void);
static int rng_range(int n);
static const RoomDef *room_def(void);
static char tile_at(int tx, int ty);
static int gate_open(void);
static int cracked_open(void);
static int box_collides(float x, float y, float hx, float hy, int is_player);
static int can_stand_player(float x, float y);
static void enter_room(int room, float x, float y, int opts);
static void maybe_trigger_intro(void);
static void start_dialog(int id, int after);
static void dialog_finish(void);
static void open_shop(int npc);
static void spawn_enemy(int type, float x, float y);
static int spawn_enemy_far(int type, float x, float y);
static void end_invisibility(void);
static void damage_enemy(int idx, int dmg, float kx, float ky, int src);
static void damage_boss(int dmg, int src);
static void damage_boss_half(int dmg_half, int src);
static void hurt_player(int dmg_half, float from_x, float from_y);
static void heal_player(int half);
static void solve_puzzle(int announce);
static void hit_tile(int tx, int ty, int src);
static int spawn_proj(int type, float x, float y, float vx, float vy,
                      int friendly, int dmg, int life);
static void explode_bomb(float x, float y);
static void start_swing(void);
static void start_spin(void);
static void use_item(const Input *in);
static void switch_item(int dir);
static void open_chest(void);
static void apply_reward(int rw, int *tx_out);
static void update_play(const Input *in);
static void open_map(int from_pause);
static void update_enemies(void);
static void update_boss(void);
static void update_projs(void);
static void update_pickups(void);
static void mare_update(void);
static float distf(float x1, float y1, float x2, float y2);
static int rupee_cap(void);
static void add_rupees(int n);
static int boss_flag(int boss);
static int boss_power_bit(int boss);
static void start_twilight(void);
static void start_arena(void);
static void leave_to_title(void);
static void present_chest_reward(int rw);
static int shop_count(int npc);
static int count_char(char c);
static int enemy_can_stand(Enemy *e, float x, float y);

/* ------------------------------------------------------------ utilidades */
static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static float distf(float x1, float y1, float x2, float y2) {
    float dx = x2 - x1, dy = y2 - y1;
    return (float)sqrt((double)(dx * dx + dy * dy));
}
static unsigned int rng_next(void) {
    unsigned int x = g.rng ? g.rng : 0x9E3779B9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    g.rng = x;
    return x;
}
static int rng_range(int n) { return n <= 0 ? 0 : (int)(rng_next() % (unsigned int)n); }
static float rng_float(void) { return (float)(rng_next() >> 8) / 16777216.0f; }

static void sfx(int id) { if (!quiet) audio_sfx(id); }
static void set_music(int theme) {
    if (cur_music == theme) return;
    cur_music = theme;
    if (!quiet) audio_set_music(theme);
}
static void music_for_context(void) {
    switch (g.mode) {
    case MODE_TITLE: case MODE_OPTIONS: case MODE_STORY:
    case MODE_CREDITS_MENU: set_music(MUS_TITLE); break;
    case MODE_ENDING: case MODE_CREDITS: set_music(MUS_ENDING); break;
    case MODE_GAMEOVER: set_music(MUS_OFF); break;
    default:
        if (g.boss.alive && g.boss.sealed) set_music(MUS_BOSS);
        else if (room_def()->theme == TH_PORTO) set_music(MUS_PORT);
        else if (room_def()->theme == TH_DESERTO) set_music(MUS_DESERT);
        else if (room_def()->theme == TH_TORRE) set_music(MUS_TOWER);
        else set_music(MUS_CALM);
        break;
    }
}
static void save_game(void) {
    if (quiet || suppress_save) return;
    g.has_save = 1;
    plat_save_game();
}
static void save_if_has(void) { if (g.has_save) save_game(); }
static void show_banner(int tx, int frames) { g.message_id = tx; g.message_t = frames; }
/* faixinha contextual temporaria estilo web (v13) */
static void show_toast(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    vsnprintf(g.toast, sizeof g.toast, fmt, ap);
    va_end(ap);
    g.toast_t = 170;
}
static void show_message(int tx) {
    g.message_id = tx; g.message_t = 110;
    g.mode = MODE_MESSAGE; g.mode_t = 0;
}

static void burst(float x, float y, unsigned int color, int n, float speed) {
    int i, made = 0;
    for (i = 0; i < MAX_PARTICLES && made < n; i++) {
        Particle *p = &g.parts[i];
        float a;
        if (p->alive) continue;
        a = rng_float() * 6.28318f;
        p->alive = 1; p->t = 0; p->life = 18 + rng_range(22);
        p->color = (int)color; p->x = x; p->y = y;
        p->vx = (float)cos((double)a) * speed * (0.4f + rng_float());
        p->vy = (float)sin((double)a) * speed * (0.4f + rng_float()) - 12.0f;
        made++;
    }
}
static void update_particles(void) {
    int i;
    for (i = 0; i < MAX_PARTICLES; i++) {
        Particle *p = &g.parts[i];
        if (!p->alive) continue;
        p->t++;
        p->x += p->vx * DT; p->y += p->vy * DT;
        p->vy += 90.0f * DT;
        if (p->t >= p->life) p->alive = 0;
    }
}

int flag_get(int f) {
    if (f < 0 || f >= FLAG_BYTES * 8) return 0;
    return (g.flags[f >> 3] >> (f & 7)) & 1;
}
void flag_set(int f) {
    if (f < 0 || f >= FLAG_BYTES * 8) return;
    g.flags[f >> 3] |= (unsigned char)(1 << (f & 7));
}
/* ------------------------------------------------ v16: mapa/objetivo */
static int room_is_secret(int room) {
    return (room >= R_SEGREDO1 && room <= R_SEGREDO3) ||
           room == R_SEGREDO4 || room == R_SEGREDO5 ||
           room == R_SEGREDO6;
}
int game_room_visited(int room) {
    if (room < 0 || room >= ROOM_COUNT) return 0;
    return (g.visited[room >> 3] >> (room & 7)) & 1;
}
static void mark_visited(int room) {
    if (room < 0 || room >= ROOM_COUNT) return;
    g.visited[room >> 3] |= (unsigned char)(1 << (room & 7));
}
/* 0 oculta, 1 silhueta (adjacente a visitada), 2 visitada.
 * Sala secreta nunca vira silhueta: so aparece depois de visitada. */
int game_map_room_shown(int room) {
    int i, d;
    if (room < 0 || room >= ROOM_COUNT) return 0;
    if (game_room_visited(room)) return 2;
    if (room_is_secret(room)) return 0;
    for (i = 0; i < ROOM_COUNT; i++) {
        const ExitDef *ex[4];
        if (!game_room_visited(i)) continue;
        ex[0] = &ROOMS[i].exit_n; ex[1] = &ROOMS[i].exit_e;
        ex[2] = &ROOMS[i].exit_s; ex[3] = &ROOMS[i].exit_w;
        for (d = 0; d < 4; d++)
            if (ex[d]->to == room) return 1;
    }
    return 0;
}
/* objetivo atual p/ pause e mapa: pos-Eclipse e fora da ala, aponta
 * a entrada dos Girassois (a ala nao fica mais escondida no fluxo);
 * dentro da ala vale o objetivo da sala; apos a Coruja, o altar. */
const char *game_objective(void) {
    const RoomDef *r = room_def();
    if (!g.arena && flag_get(FL_BOSS_GUARDIAO) &&
        !flag_get(FL_BOSS_CORACAO)) {
        int in_cavern = g.room >= R_CRISTAL_ENTRADA &&
                        g.room <= R_CRISTAL_ALTAR;
        if (!in_cavern) {
            if (flag_get(FL_BOSS_PRISMA))
                return g.lang ? "Caverns: Crystal Heart"
                              : "Cavernas: o Coracao";
            return g.lang ? "Fields south: Caverns"
                          : "Sul do campo: Cavernas";
        }
    }
    if (!g.arena && flag_get(FL_BOSS_ECLIPSE) &&
        !flag_get(FL_BOSS_GUARDIAO)) {
        int in_wing = g.room >= R_GIRASSOL && g.room <= R_ALVORADA;
        if (!in_wing) {
            if (flag_get(FL_BOSS_CORUJA))
                return g.lang ? "Sunflowers: hill altar"
                              : "Girassol: altar colina";
            return g.lang ? "Trail south: sunflowers"
                          : "Sul da Trilha: Girassol";
        }
    }
    return g.lang ? r->objective_en : r->objective_pt;
}
/* sala tem segredo/sala escondida ainda nao descoberto? (saida de
 * parede rachada cuja flag ainda nao abriu) */
static int room_secret_undiscovered(const RoomDef *r) {
    const ExitDef *ex[4] = { &r->exit_n, &r->exit_e, &r->exit_s, &r->exit_w };
    int d;
    for (d = 0; d < 4; d++)
        if (ex[d]->to >= 0 && ex[d]->lock == 4 &&
            !(ex[d]->flag >= 0 && flag_get(ex[d]->flag)))
            return 1;
    return 0;
}
static int rupee_cap(void) {
    return g.rupee_bag >= 2 ? 999 : g.rupee_bag == 1 ? 300 : 99;
}
static void add_rupees(int n) {
    if (n <= 0) return;
    if (g.rupees >= rupee_cap()) return;    /* nunca reduz o que ja tem */
    g.rupees += n;
    if (g.rupees > rupee_cap()) g.rupees = rupee_cap();
}
static int boss_flag(int boss) {
    switch (boss) {
    case BOSS_GOLEM: return FL_BOSS_GOLEM;
    case BOSS_ELIO: return FL_BOSS_ELIO;
    case BOSS_NAIARA: return FL_BOSS_NAIARA;
    case BOSS_ESPELHO: return FL_BOSS_ESPELHO;
    case BOSS_ONDINA: return FL_BOSS_ONDINA;
    case BOSS_VERME: return FL_BOSS_VERME;
    case BOSS_ECLIPSE: return FL_BOSS_ECLIPSE;
    case BOSS_CORUJA: return FL_BOSS_CORUJA;
    case BOSS_GUARDIAO: return FL_BOSS_GUARDIAO;
    case BOSS_PRISMA: return FL_BOSS_PRISMA;
    case BOSS_CORACAO: return FL_BOSS_CORACAO;
    default: return FL_BOSS_ALDAN;
    }
}
static int boss_power_flag(int boss) {
    switch (boss) {
    case BOSS_GOLEM: return FL_POWER_PEDRA;
    case BOSS_ELIO: return FL_POWER_LUZ;
    case BOSS_NAIARA: return FL_POWER_MARE;
    case BOSS_ESPELHO: return FL_POWER_REFLEXO;
    case BOSS_ONDINA: return FL_POWER_MARES;
    case BOSS_VERME: return FL_POWER_VIDRO;
    case BOSS_ECLIPSE: return FL_POWER_ECLIPSE;
    case BOSS_CORUJA: return FL_POWER_VENTO_CALMO;
    case BOSS_GUARDIAO: return FL_POWER_LUZ_ALVORADA;
    case BOSS_PRISMA: return FL_POWER_PASSO_CRISTAL;
    case BOSS_CORACAO: return FL_POWER_AURORA_ETERNA;
    default: return FL_POWER_GIRO;
    }
}
static int boss_power_bit(int boss) { return 1 << (boss - BOSS_ALDAN); }
static int boss_dialog_pre(int boss) {
    switch (boss) {
    case BOSS_GOLEM: return DLG_GOLEM_PRE;
    case BOSS_ELIO: return DLG_ELIO_PRE;
    case BOSS_NAIARA: return DLG_NAIARA_PRE;
    case BOSS_ESPELHO: return DLG_ESPELHO_PRE;
    case BOSS_ONDINA: return DLG_ONDINA_PRE;
    case BOSS_VERME: return DLG_VERME_PRE;
    case BOSS_ECLIPSE: return DLG_ECLIPSE_PRE;
    case BOSS_CORUJA: return DLG_CORUJA_PRE;
    case BOSS_GUARDIAO: return DLG_GUARDIAO_PRE;
    case BOSS_PRISMA: return DLG_PRISMA_PRE;
    case BOSS_CORACAO: return DLG_CORACAO_PRE;
    default: return DLG_ALDAN_PRE;
    }
}
static int has_vento_calmo(void) {
    return (g.powers & POW_VENTO) || flag_get(FL_POWER_VENTO_CALMO);
}
static int has_luz_alvorada(void) {
    return (g.powers & POW_LUZ_ALVORADA) ||
           flag_get(FL_POWER_LUZ_ALVORADA);
}
static int boss_dialog_pos(int boss) { return boss_dialog_pre(boss) + 1; }
static int intro_seen_flag(int room) {
    /* v16 Cavernas: intros 153..159; altar usa 63 (faixa gate livre,
     * pois 160 e a intro da Vila); segredo6 nunca tem intro */
    if (room == R_SEGREDO6) return 197;
    if (room == R_CRISTAL_ALTAR) return 63;
    if (room >= R_CRISTAL_ENTRADA)
        return 153 + (room - R_CRISTAL_ENTRADA);
    if (room >= R_GIRASSOL)
        return FL_INT_GIRASSOL_BASE + (room - R_GIRASSOL);
    if (room >= R_TRILHA_PORTO)
        return FL_INT_ACT3_INTRO_BASE + (room - R_TRILHA_PORTO);
    return FL_MISC_BASE + room;
}
static int chest_seen_flag(const RoomDef *r) {
    if (r->chest_flag >= 0) return r->chest_flag;
    /* sala sem bau: flag livre so de leitura (nunca gravada, pois
     * open_chest exige 'C' e toda sala com 'C' tem chest_flag);
     * libera FL_CHEST_BASE+26.. p/ os baus da ala nova */
    return 197;
}

/* ------------------------------------------------------------ tiles/sala */
static const RoomDef *room_def(void) { return &ROOMS[clampi(g.room, 0, ROOM_COUNT - 1)]; }
static char tile_at(int tx, int ty) {
    const RoomDef *r = room_def();
    if (tx < 0 || tx >= GRID_W || ty < 0 || ty >= GRID_H) return '#';
    if (!r->grid[ty]) return '.';
    return r->grid[ty][tx];
}
static char tile_at_px(float x, float y) {
    return tile_at((int)floor((double)(x / TILE)),
                   (int)floor((double)((y - PLAY_Y) / TILE)));
}
static const ExitDef *exit_for_side(const RoomDef *r, int side) {
    /* side: 0 norte 1 leste 2 sul 3 oeste (direcao da viagem) */
    return side == 0 ? &r->exit_n : side == 1 ? &r->exit_e :
           side == 2 ? &r->exit_s : &r->exit_w;
}
/* centro da abertura da porta num lado (tiles livres da borda; senao centro) */
static float door_lane_center(const RoomDef *r, int side) {
    int i, lo = 99, hi = -1;
    for (i = 0; i < ((side == 0 || side == 2) ? GRID_W : GRID_H); i++) {
        int tx = (side == 3) ? 0 : (side == 1) ? GRID_W - 1 : i;
        int ty = (side == 0) ? 0 : (side == 2) ? GRID_H - 1 : i;
        char c = r->grid[ty] ? r->grid[ty][tx] : '#';
        if (c == '.' || c == ',' || c == 'F' || c == 'S' || c == '=' || c == 'I') {
            if (i < lo) lo = i;
            if (i > hi) hi = i;
        }
    }
    if (hi < 0) return (side == 0 || side == 2) ? 80.0f : PLAY_Y + 50.0f;
    if (side == 0 || side == 2) return ((lo + hi) * 0.5f + 0.5f) * TILE;
    return PLAY_Y + ((lo + hi) * 0.5f + 0.5f) * TILE;
}
static int lock_open(const ExitDef *ex) {
    if (ex->to < 0) return 0;
    if (g.boss.alive && g.boss.sealed) return 0;
    switch (ex->lock) {
    case 0: return 1;
    case 1: return flag_get(198 + ex->to) ||
                   (ex->flag >= 0 && flag_get(ex->flag));
    case 2:
        if (room_def()->puzzle == PZ_TIMED_CRYSTAL) return g.puzzle_t > 0;
        return gate_open() || (ex->flag >= 0 && flag_get(ex->flag));
    case 3: return !g.boss.sealed;
    case 4: return cracked_open() || (ex->flag >= 0 && flag_get(ex->flag));
    default: return 1;
    }
}
static int gate_open(void) {
    const RoomDef *r = room_def();
    if (r->puzzle == PZ_TIMED_CRYSTAL) return g.puzzle_t > 0;
    if (puzzle_done) return 1;
    if (r->puzzle_flag >= 0 && flag_get(r->puzzle_flag)) return 1;
    return 0;
}
static int cracked_open(void) {
    const RoomDef *r = room_def();
    if (r->puzzle == PZ_CRACKED_WALL && puzzle_done) return 1;
    if ((r->exit_n.lock == 4 && r->exit_n.flag >= 0 && flag_get(r->exit_n.flag)) ||
        (r->exit_e.lock == 4 && r->exit_e.flag >= 0 && flag_get(r->exit_e.flag)) ||
        (r->exit_s.lock == 4 && r->exit_s.flag >= 0 && flag_get(r->exit_s.flag)) ||
        (r->exit_w.lock == 4 && r->exit_w.flag >= 0 && flag_get(r->exit_w.flag)))
        return 1;
    return 0;
}
static int tile_altered(int tx, int ty) {
    if (tx < 0 || tx >= GRID_W || ty < 0 || ty >= GRID_H) return 0;
    return altered_tile[ty * GRID_W + tx];
}
/* agua rasa pisavel: mare baixa no puzzle de mare, ou Passo das Mares
 * nas salas do ato 3 (nao muda o lago da Naiara nas campanhas antigas) */
static int water_walkable(void) {
    const RoomDef *r = room_def();
    if (r->puzzle == PZ_TIDE && g.puzzle_state == 0 && !puzzle_done) return 1;
    if ((g.powers & POW_MARES) && g.room >= R_TRILHA_PORTO) return 1;
    return 0;
}
static int solid_char_at(char c, int tx, int ty) {
    if (tile_altered(tx, ty)) return 0;     /* quebrado/congelado/derretido */
    switch (c) {
    case '#': case 'T': case 'H': case 'R': case 'C': case 'P':
    case '*': case '!': case 'A': case ' ':
    case 'V': case 'G':                     /* estaca / poste (se usados) */
        return 1;
    case '~': return !water_walkable();
    case 'X': return !cracked_open();
    case 'D': return !gate_open();
    case '=':
        return room_def()->puzzle == PZ_BRIDGE && g.puzzle_state == 0;
    default: return 0; /* . , F S I O B e desconhecidos: chao */
    }
}
static int box_collides(float x, float y, float hx, float hy, int is_player) {
    int tx0 = (int)floor((double)((x - hx) / TILE));
    int tx1 = (int)floor((double)((x + hx - 0.01f) / TILE));
    int ty0 = (int)floor((double)((y - hy - PLAY_Y) / TILE));
    int ty1 = (int)floor((double)((y + hy - 0.01f - PLAY_Y) / TILE));
    int tx, ty;
    for (ty = ty0; ty <= ty1; ty++) {
        for (tx = tx0; tx <= tx1; tx++) {
            if (tx < 0 || tx >= GRID_W || ty < 0 || ty >= GRID_H) {
                /* fora da sala: so passa pela faixa da porta aberta */
                int side = tx < 0 ? 3 : tx >= GRID_W ? 1 : ty < 0 ? 0 : 2;
                const ExitDef *ex = exit_for_side(room_def(), side);
                float lane = door_lane_center(room_def(), side);
                float perp = (side == 0 || side == 2) ? x : y;
                if (is_player && lock_open(ex) && fabsf(perp - lane) < 13.0f)
                    continue;
                /* porta sem abertura desenhada: faixa central da borda vale */
                if (is_player && lock_open(ex)) {
                    char edge = tile_at(clampi(tx, 0, GRID_W - 1),
                                        clampi(ty, 0, GRID_H - 1));
                    if ((edge == '#' || edge == 'D') && fabsf(perp - lane) < 11.0f)
                        continue;
                }
                return 1;
            }
            if (solid_char_at(tile_at(tx, ty), tx, ty)) {
                /* borda sem abertura mas com saida aberta: faixa central passa */
                if (is_player && (tx == 0 || ty == 0 || tx == GRID_W - 1 || ty == GRID_H - 1)) {
                    int side = tx == 0 ? 3 : tx == GRID_W - 1 ? 1 : ty == 0 ? 0 : 2;
                    const ExitDef *ex = exit_for_side(room_def(), side);
                    float lane = door_lane_center(room_def(), side);
                    float perp = (side == 0 || side == 2) ? x : y;
                    char c = tile_at(tx, ty);
                    if (lock_open(ex) && (c == '#' || c == 'D') &&
                        fabsf(perp - lane) < 11.0f)
                        continue;
                }
                return 1;
            }
        }
    }
    return 0;
}
static int block_overlap(float x, float y, int ignore) {
    int i;
    for (i = 0; i < g.n_blocks; i++) {
        if (i == ignore) continue;
        if (fabsf(x - g.blocks[i].x) < 8.5f && fabsf(y - g.blocks[i].y) < 7.5f)
            return 1;
    }
    return 0;
}
static int can_stand_player(float x, float y) {
    if (box_collides(x, y, 4.0f, 3.0f, 1)) return 0;
    if (block_overlap(x, y, -1)) return 0;
    if (room_def()->npc != NPC_NONE && distf(x, y, npc_x, npc_y) < 8.0f) return 0;
    return 1;
}
/* dash/gancho atravessam vao e agua, mas nao parede */
static int can_stand_dash(float x, float y) {
    int tx0 = (int)floor((double)((x - 4.0f) / TILE));
    int tx1 = (int)floor((double)((x + 4.0f - 0.01f) / TILE));
    int ty0 = (int)floor((double)((y - 3.0f - PLAY_Y) / TILE));
    int ty1 = (int)floor((double)((y + 3.0f - 0.01f - PLAY_Y) / TILE));
    int tx, ty;
    for (ty = ty0; ty <= ty1; ty++)
        for (tx = tx0; tx <= tx1; tx++) {
            char c;
            if (tx < 0 || tx >= GRID_W || ty < 0 || ty >= GRID_H) {
                /* borda: so pela faixa da porta aberta (como o normal) */
                if (!can_stand_player(x, y)) return 0;
                continue;
            }
            c = tile_at(tx, ty);
            if (c == ' ' || c == '~') continue;     /* vao/agua: voa por cima */
            if (solid_char_at(c, tx, ty)) return 0;
        }
    if (block_overlap(x, y, -1)) return 0;
    return 1;
}
static int can_block_stand(float x, float y, int self) {
    int i;
    if (x < 8 || x > LW - 8 || y < PLAY_Y + 8 || y > PLAY_Y + PLAY_H - 8) return 0;
    if (box_collides(x, y, 4.5f, 4.5f, 0)) return 0;
    for (i = 0; i < g.n_blocks; i++) {
        if (i == self) continue;
        if (fabsf(x - g.blocks[i].x) < 9.0f && fabsf(y - g.blocks[i].y) < 9.0f)
            return 0;
    }
    if (room_def()->npc != NPC_NONE && distf(x, y, npc_x, npc_y) < 10.0f) return 0;
    return 1;
}
static int walkable_tile(int tx, int ty) {
    char c = tile_at(tx, ty);
    return !solid_char_at(c, tx, ty) && c != 'B' && c != 'O';
}
/* posicao livre perto de um tile (espiral simples por varredura) */
static void find_free_near(int ctx, int cty, float *ox, float *oy) {
    int tx, ty, best = 99999;
    *ox = 80; *oy = PLAY_Y + 55;
    for (ty = 1; ty < GRID_H - 1; ty++)
        for (tx = 1; tx < GRID_W - 1; tx++) {
            int d;
            if (!walkable_tile(tx, ty)) continue;
            d = (tx - ctx) * (tx - ctx) + (ty - cty) * (ty - cty);
            if (d < best) {
                best = d;
                *ox = tx * TILE + 5.0f;
                *oy = PLAY_Y + ty * TILE + 6.0f;
            }
        }
}
static void room_spawn_pos(float *ox, float *oy) { find_free_near(8, 6, ox, oy); }
static void compute_npc_chest(void) {
    const RoomDef *r = room_def();
    int tx, ty;
    chest_tx = chest_ty = -1;
    chest2_tx = chest2_ty = -1;
    for (ty = 0; ty < GRID_H; ty++)
        for (tx = 0; tx < GRID_W; tx++)
            if (tile_at(tx, ty) == 'C') {
                if (chest_tx < 0) { chest_tx = tx; chest_ty = ty; }
                else if (chest2_tx < 0) { chest2_tx = tx; chest2_ty = ty; }
            }
    npc_x = 80; npc_y = PLAY_Y + 50;
    if (r->npc == NPC_NONE) return;
    /* mesma posicao que o render desenha: chao '.'/',' mais perto de
     * (8,3) com peso |dx|*2+|dy|*3; npc_y = pes (centro do sprite +5) */
    {
        int best = 9999, bx = 8, by = 3;
        for (ty = 1; ty < GRID_H - 1; ty++)
            for (tx = 1; tx < GRID_W - 1; tx++) {
                char c = tile_at(tx, ty);
                int d;
                if (c != '.' && c != ',') continue;
                d = abs(tx - 8) * 2 + abs(ty - 3) * 3;
                if (d < best) { best = d; bx = tx; by = ty; }
            }
        npc_x = bx * TILE + 5.0f;
        npc_y = PLAY_Y + by * TILE + 10.0f;
    }
}

/* ------------------------------------------------------- save (texto) */
static int appendf(char *buf, int cap, int len, const char *fmt, ...) {
    va_list ap;
    int n;
    if (len >= cap - 1) return len;
    va_start(ap, fmt);
    n = vsnprintf(buf + len, (size_t)(cap - len), fmt, ap);
    va_end(ap);
    if (n < 0) return len;
    len += n;
    return len >= cap ? cap - 1 : len;
}
/* Formato v2 (texto chave=valor, compativel com o v1):
 * - campos sem prefixo = campanha NORMAL (mesmos do v1 + novos:
 *   sword_level shield_level rupee_bag potions_big fire_arrows
 *   ice_arrows bait temp_heart_half timer_frames arrow_type);
 * - campos tw_* = campanha CREPUSCULO (slot separado; ausentes no
 *   save antigo = sem crepusculo, padrao seguro);
 * - save antigo zerado (flag 255 do final ou FL_BOSS_ESPELHO) libera
 *   FL_GAME_BEATEN ao carregar: ato 3, Crepusculo e Arena destravam
 *   sem apagar progresso. Jogando o crepusculo, o normal fica no
 *   normal_slot em memoria e e gravado sem prefixo; idem o contrario. */
static void slot_from_game(CampaignSlot *sl) {
    int i;
    memset(sl, 0, sizeof *sl);
    sl->valid = 1;
    sl->checkpoint_room = g.checkpoint_room;
    sl->checkpoint_x = g.checkpoint_x; sl->checkpoint_y = g.checkpoint_y;
    /* v14: Continuar volta de onde parou. Jogando (play/dialogo/loja/
     * pause/mensagem/recompensa), o ponto exato e a sala/posicao
     * atuais; em chefe selado, volta ao checkpoint pre-chefe; na
     * arena, mantem o ponto da campanha guardado em g.resume_*. */
    if (!g.arena && (g.mode == MODE_PLAY || g.mode == MODE_DIALOG ||
                     g.mode == MODE_SHOP || g.mode == MODE_PAUSE ||
                     g.mode == MODE_MAP ||
                     g.mode == MODE_MESSAGE || g.mode == MODE_REWARD)) {
        if (g.boss.alive && g.boss.sealed) {
            g.resume_room = g.checkpoint_room;
            g.resume_x = g.checkpoint_x; g.resume_y = g.checkpoint_y;
            g.resume_dir = 0;
        } else {
            g.resume_room = g.room;
            g.resume_x = g.px; g.resume_y = g.py;
            g.resume_dir = g.pdir;
        }
        g.resume_valid = 1;
    }
    sl->resume_room = g.resume_valid ? g.resume_room : g.checkpoint_room;
    sl->resume_x = g.resume_valid ? g.resume_x : g.checkpoint_x;
    sl->resume_y = g.resume_valid ? g.resume_y : g.checkpoint_y;
    sl->resume_dir = g.resume_valid ? g.resume_dir : 0;
    sl->resume_valid = 1;
    sl->hp_half = g.hp_half; sl->max_hp_half = g.max_hp_half;
    sl->rupees = g.rupees; sl->keys = g.keys; sl->arrows = g.arrows;
    sl->bombs = g.bombs; sl->potions = g.potions;
    for (i = 0; i < ITEM_COUNT; i++) if (g.has_item[i]) sl->items |= 1 << i;
    sl->selected = g.selected;
    sl->shield_reinforced = g.shield_reinforced;
    sl->secret_blade = g.secret_blade;
    sl->crystal_boots = g.crystal_boots;
    sl->powers = g.powers; sl->fragments = g.fragments;
    sl->kills = g.kills; sl->deaths = g.deaths;
    sl->play_frames = g.play_frames; sl->timer_frames = g.timer_frames;
    sl->sword_level = g.sword_level; sl->shield_level = g.shield_level;
    sl->rupee_bag = g.rupee_bag; sl->potions_big = g.potions_big;
    sl->fire_arrows = g.fire_arrows; sl->ice_arrows = g.ice_arrows;
    sl->bait = g.bait; sl->temp_heart_half = g.temp_heart_half;
    memcpy(sl->flags, g.flags, FLAG_BYTES);
    memcpy(sl->visited, g.visited, sizeof sl->visited);
    sl->visited_valid = 1;
}
static void slot_to_game(const CampaignSlot *sl) {
    int i;
    g.checkpoint_room = clampi(sl->checkpoint_room, 0, ROOM_COUNT - 1);
    g.checkpoint_x = clampf(sl->checkpoint_x, 6, LW - 6);
    g.checkpoint_y = clampf(sl->checkpoint_y, PLAY_Y + 5, PLAY_Y + PLAY_H - 5);
    g.max_hp_half = clampi(sl->max_hp_half, 2, 40);
    g.hp_half = clampi(sl->hp_half, 0, g.max_hp_half);
    g.rupees = clampi(sl->rupees, 0, 9999);
    g.keys = clampi(sl->keys, 0, 99);
    g.arrows = clampi(sl->arrows, 0, 999);
    g.bombs = clampi(sl->bombs, 0, 999);
    g.potions = clampi(sl->potions, 0, 99);
    for (i = 0; i < ITEM_COUNT; i++) g.has_item[i] = (sl->items >> i) & 1;
    g.selected = clampi(sl->selected, -1, ITEM_COUNT - 1);
    g.shield_level = clampi(sl->shield_level, 0, 3);
    g.shield_reinforced = (sl->shield_reinforced || g.shield_level >= 1) ? 1 : 0;
    if (g.shield_reinforced && g.shield_level < 1) g.shield_level = 1;
    g.secret_blade = sl->secret_blade ? 1 : 0;
    g.crystal_boots = sl->crystal_boots ? 1 : 0;
    g.powers = sl->powers & POW_ALL;
    g.fragments = clampi(sl->fragments, 0, 99);
    g.kills = clampi(sl->kills, 0, 999999);
    g.deaths = clampi(sl->deaths, 0, 999999);
    g.play_frames = clampi(sl->play_frames, 0, 2000000000);
    g.timer_frames = clampi(sl->timer_frames, 0, 2000000000);
    g.sword_level = clampi(sl->sword_level, 0, 1);
    g.rupee_bag = clampi(sl->rupee_bag, 0, 2);
    g.potions_big = clampi(sl->potions_big, 0, 9);
    g.fire_arrows = clampi(sl->fire_arrows, 0, 99);
    g.ice_arrows = clampi(sl->ice_arrows, 0, 99);
    g.bait = clampi(sl->bait, 0, 99);
    g.temp_heart_half = clampi(sl->temp_heart_half, 0, 4);
    memcpy(g.flags, sl->flags, FLAG_BYTES);
    memcpy(g.visited, sl->visited, sizeof g.visited);
    g.has_item[ITEM_POTION] = (g.potions > 0 || g.potions_big > 0);
    if (g.selected >= 0 && !g.has_item[g.selected]) {
        g.selected = -1;
        for (i = 0; i < ITEM_COUNT; i++)
            if (g.has_item[i]) { g.selected = i; break; }
    }
    /* save antigo sem resume_*: Continuar cai no checkpoint */
    g.resume_valid = sl->resume_valid;
    g.resume_room = clampi(sl->resume_valid ? sl->resume_room
                                            : sl->checkpoint_room,
                           0, ROOM_COUNT - 1);
    g.resume_x = clampf(sl->resume_valid ? sl->resume_x : sl->checkpoint_x,
                        6, LW - 6);
    g.resume_y = clampf(sl->resume_valid ? sl->resume_y : sl->checkpoint_y,
                        PLAY_Y + 5, PLAY_Y + PLAY_H - 5);
    g.resume_dir = clampi(sl->resume_dir, 0, 3);
    g.room = g.resume_room;
    g.px = g.resume_x; g.py = g.resume_y; g.pdir = g.resume_dir;
    g.invis_t = 0; g.invis_cd = 0;
}
static int write_slot(char *buf, int cap, int len, const char *pre,
                      const CampaignSlot *sl) {
    int i;
    len = appendf(buf, cap, len, "%scheckpoint_room=%d\n%scheckpoint_x=%.1f\n%scheckpoint_y=%.1f\n",
                  pre, sl->checkpoint_room, pre, (double)sl->checkpoint_x,
                  pre, (double)sl->checkpoint_y);
    len = appendf(buf, cap, len,
                  "%sresume_room=%d\n%sresume_x=%.1f\n%sresume_y=%.1f\n%sresume_dir=%d\n",
                  pre, sl->resume_room, pre, (double)sl->resume_x,
                  pre, (double)sl->resume_y, pre, sl->resume_dir);
    len = appendf(buf, cap, len, "%shp_half=%d\n%smax_hp_half=%d\n",
                  pre, sl->hp_half, pre, sl->max_hp_half);
    len = appendf(buf, cap, len,
                  "%srupees=%d\n%skeys=%d\n%sarrows=%d\n%sbombs=%d\n%spotions=%d\n",
                  pre, sl->rupees, pre, sl->keys, pre, sl->arrows,
                  pre, sl->bombs, pre, sl->potions);
    len = appendf(buf, cap, len, "%sitems=%d\n%sselected=%d\n%sshield=%d\n%ssecret_blade=%d\n%sboots_crystal=%d\n",
                  pre, sl->items, pre, sl->selected, pre, sl->shield_reinforced,
                  pre, sl->secret_blade, pre, sl->crystal_boots);
    len = appendf(buf, cap, len,
                  "%spowers=%d\n%sfragments=%d\n%skills=%d\n%sdeaths=%d\n%splay_frames=%d\n",
                  pre, sl->powers, pre, sl->fragments, pre, sl->kills,
                  pre, sl->deaths, pre, sl->play_frames);
    len = appendf(buf, cap, len,
                  "%stimer_frames=%d\n%ssword_level=%d\n%sshield_level=%d\n%srupee_bag=%d\n",
                  pre, sl->timer_frames, pre, sl->sword_level,
                  pre, sl->shield_level, pre, sl->rupee_bag);
    len = appendf(buf, cap, len,
                  "%spotions_big=%d\n%sfire_arrows=%d\n%sice_arrows=%d\n%sbait=%d\n%stemp_heart_half=%d\n",
                  pre, sl->potions_big, pre, sl->fire_arrows, pre, sl->ice_arrows,
                  pre, sl->bait, pre, sl->temp_heart_half);
    len = appendf(buf, cap, len, "%sflags=", pre);
    for (i = 0; i < FLAG_BYTES; i++)
        len = appendf(buf, cap, len, "%02x", sl->flags[i]);
    len = appendf(buf, cap, len, "\n%svisited=", pre);
    for (i = 0; i < (int)sizeof sl->visited; i++)
        len = appendf(buf, cap, len, "%02x", sl->visited[i]);
    len = appendf(buf, cap, len, "\n");
    return len;
}
int game_serialize(char *buf, int cap) {
    int len = 0;
    CampaignSlot cur, normal, tw;
    if (!buf || cap < 256) return 0;
    slot_from_game(&cur);
    if (g.arena && arena_saved_valid) {
        /* arena nao grava por cima da campanha: grava a normal salva */
        Game keep;
        memcpy(&keep, &g, sizeof g);
        memcpy(&g, &arena_saved, sizeof g);
        slot_from_game(&normal);
        memcpy(&g, &keep, sizeof g);
        tw = tw_slot;
    } else if (g.twilight) {
        normal = normal_slot.valid ? normal_slot : cur;
        tw = cur;
    } else {
        normal = cur;
        tw = tw_slot;
    }
    len = appendf(buf, cap, len, "version=2\n");
    len = appendf(buf, cap, len, "lang=%d\nmusic_vol=%d\nsfx_vol=%d\narrow_type=%d\n",
                  g.lang, g.music_vol, g.sfx_vol, arrow_type);
    len = appendf(buf, cap, len, "room=%d\n", normal.checkpoint_room);
    len = write_slot(buf, cap, len, "", &normal);
    if (tw.valid) len = write_slot(buf, cap, len, "tw_", &tw);
    return len;
}
static int slot_set_field(CampaignSlot *sl, const char *key,
                          long iv, double fv, const char *v) {
    if (!strcmp(key, "checkpoint_room")) sl->checkpoint_room = (int)iv;
    else if (!strcmp(key, "checkpoint_x")) sl->checkpoint_x = (float)fv;
    else if (!strcmp(key, "checkpoint_y")) sl->checkpoint_y = (float)fv;
    else if (!strcmp(key, "resume_room")) { sl->resume_room = (int)iv; sl->resume_valid = 1; }
    else if (!strcmp(key, "resume_x")) sl->resume_x = (float)fv;
    else if (!strcmp(key, "resume_y")) sl->resume_y = (float)fv;
    else if (!strcmp(key, "resume_dir")) sl->resume_dir = (int)iv;
    else if (!strcmp(key, "hp_half")) sl->hp_half = (int)iv;
    else if (!strcmp(key, "max_hp_half")) sl->max_hp_half = (int)iv;
    else if (!strcmp(key, "rupees")) sl->rupees = (int)iv;
    else if (!strcmp(key, "keys")) sl->keys = (int)iv;
    else if (!strcmp(key, "arrows")) sl->arrows = (int)iv;
    else if (!strcmp(key, "bombs")) sl->bombs = (int)iv;
    else if (!strcmp(key, "potions")) sl->potions = (int)iv;
    else if (!strcmp(key, "items")) sl->items = (int)iv;
    else if (!strcmp(key, "selected")) sl->selected = (int)iv;
    else if (!strcmp(key, "shield")) sl->shield_reinforced = iv ? 1 : 0;
    else if (!strcmp(key, "secret_blade")) sl->secret_blade = iv ? 1 : 0;
    else if (!strcmp(key, "boots_crystal")) sl->crystal_boots = iv ? 1 : 0;
    else if (!strcmp(key, "powers")) sl->powers = (int)iv;
    else if (!strcmp(key, "fragments")) sl->fragments = (int)iv;
    else if (!strcmp(key, "kills")) sl->kills = (int)iv;
    else if (!strcmp(key, "deaths")) sl->deaths = (int)iv;
    else if (!strcmp(key, "play_frames")) sl->play_frames = (int)iv;
    else if (!strcmp(key, "timer_frames")) sl->timer_frames = (int)iv;
    else if (!strcmp(key, "sword_level")) sl->sword_level = (int)iv;
    else if (!strcmp(key, "shield_level")) sl->shield_level = (int)iv;
    else if (!strcmp(key, "rupee_bag")) sl->rupee_bag = (int)iv;
    else if (!strcmp(key, "potions_big")) sl->potions_big = (int)iv;
    else if (!strcmp(key, "fire_arrows")) sl->fire_arrows = (int)iv;
    else if (!strcmp(key, "ice_arrows")) sl->ice_arrows = (int)iv;
    else if (!strcmp(key, "bait")) sl->bait = (int)iv;
    else if (!strcmp(key, "temp_heart_half")) sl->temp_heart_half = (int)iv;
    else if (!strcmp(key, "flags")) {
        int i;
        for (i = 0; i < FLAG_BYTES; i++) {
            char hx[3];
            if (!v[2 * i] || !v[2 * i + 1]) break;
            hx[0] = v[2 * i]; hx[1] = v[2 * i + 1]; hx[2] = 0;
            sl->flags[i] = (unsigned char)strtol(hx, NULL, 16);
        }
    } else if (!strcmp(key, "visited")) {
        int i;
        for (i = 0; i < (int)sizeof sl->visited; i++) {
            char hx[3];
            if (!v[2 * i] || !v[2 * i + 1]) break;
            hx[0] = v[2 * i]; hx[1] = v[2 * i + 1]; hx[2] = 0;
            sl->visited[i] = (unsigned char)strtol(hx, NULL, 16);
        }
        sl->visited_valid = 1;
    } else return 0;
    sl->valid = 1;
    return 1;
}
/* v16: save antigo sem campo visited — deriva o mapa do progresso
 * (chefes derrotados = campanha linear ate ali). Segredos nunca sao
 * derivados; ala nao alcancada continua silhueta/oculta. */
static void derive_visited(CampaignSlot *sl) {
    int i, ceil_room = R_VILA;
    static const struct { int flag, room; } steps[] = {
        { FL_BOSS_ALDAN, R_ALDAN }, { FL_BOSS_GOLEM, R_GOLEM },
        { FL_BOSS_ELIO, R_ELIO }, { FL_BOSS_NAIARA, R_NAIARA },
        { FL_BOSS_ESPELHO, R_FINAL }, { FL_BOSS_ONDINA, R_ONDINA },
        { FL_BOSS_VERME, R_VERME }, { FL_BOSS_ECLIPSE, R_ECLIPSE },
        { FL_BOSS_CORUJA, R_CELEIRO }, { FL_BOSS_GUARDIAO, R_ALVORADA },
        { FL_BOSS_PRISMA, R_CRISTAL_SALAO },
        { FL_BOSS_CORACAO, R_CRISTAL_ALTAR },
    };
    if (sl->visited_valid) return;
    for (i = 0; i < (int)(sizeof steps / sizeof steps[0]); i++) {
        int f = steps[i].flag;
        if ((sl->flags[f >> 3] >> (f & 7)) & 1)
            ceil_room = steps[i].room;
    }
    if ((sl->flags[FL_GAME_BEATEN >> 3] >> (FL_GAME_BEATEN & 7)) & 1) {
        if (ceil_room < R_FINAL) ceil_room = R_FINAL;
    }
    if ((sl->flags[FL_ACT3_STARTED >> 3] >> (FL_ACT3_STARTED & 7)) & 1) {
        if (ceil_room < R_PORTO) ceil_room = R_PORTO;
    }
    memset(sl->visited, 0, sizeof sl->visited);
    for (i = 0; i <= ceil_room && i < ROOM_COUNT; i++) {
        if (room_is_secret(i)) continue;
        sl->visited[i >> 3] |= (unsigned char)(1 << (i & 7));
    }
    if ((sl->flags[FL_ARENA_CLEARED >> 3] >> (FL_ARENA_CLEARED & 7)) & 1)
        sl->visited[R_ARENA >> 3] |= (unsigned char)(1 << (R_ARENA & 7));
    if (sl->checkpoint_room >= 0 && sl->checkpoint_room < ROOM_COUNT)
        sl->visited[sl->checkpoint_room >> 3] |=
            (unsigned char)(1 << (sl->checkpoint_room & 7));
    if (sl->resume_valid && sl->resume_room >= 0 &&
        sl->resume_room < ROOM_COUNT)
        sl->visited[sl->resume_room >> 3] |=
            (unsigned char)(1 << (sl->resume_room & 7));
    sl->visited_valid = 1;
}
int game_deserialize(const char *buf) {
    const char *p;
    int parsed = 0;
    CampaignSlot normal, tw;
    if (!buf || !*buf) return 0;
    memset(&normal, 0, sizeof normal);
    memset(&tw, 0, sizeof tw);
    normal.max_hp_half = START_MAX_HP_HALF;
    normal.hp_half = START_MAX_HP_HALF;
    normal.selected = -1; normal.resume_room = -1;
    tw.max_hp_half = START_MAX_HP_HALF;
    tw.hp_half = START_MAX_HP_HALF;
    tw.selected = -1; tw.resume_room = -1;
    p = buf;
    while (*p) {
        char key[48];
        const char *eq, *eol;
        int klen;
        while (*p == '\n' || *p == '\r' || *p == ' ' || *p == '\t') p++;
        if (!*p) break;
        eq = strchr(p, '=');
        eol = strchr(p, '\n');
        if (!eq || (eol && eq > eol)) { p = eol ? eol + 1 : p + strlen(p); continue; }
        klen = (int)(eq - p);
        if (klen <= 0 || klen >= (int)sizeof key) { p = eol ? eol + 1 : p + strlen(p); continue; }
        memcpy(key, p, (size_t)klen); key[klen] = 0;
        {
            const char *v = eq + 1;
            long iv = strtol(v, NULL, 10);
            double fv = strtod(v, NULL);
            if (!strcmp(key, "lang")) { g.lang = clampi((int)iv, 0, 1); parsed++; }
            else if (!strcmp(key, "music_vol")) { g.music_vol = clampi((int)iv, 0, 3); parsed++; }
            else if (!strcmp(key, "sfx_vol")) { g.sfx_vol = clampi((int)iv, 0, 3); parsed++; }
            else if (!strcmp(key, "arrow_type")) { arrow_type = clampi((int)iv, 0, 2); parsed++; }
            else if (!strncmp(key, "tw_", 3)) {
                if (slot_set_field(&tw, key + 3, iv, fv, v)) parsed++;
            } else if (slot_set_field(&normal, key, iv, fv, v)) parsed++;
        }
        p = eol ? eol + 1 : p + strlen(p);
    }
    if (!parsed || !normal.valid) return 0;
    /* save antigo (3 coracoes): sobe p/ 4 e enche o coracao novo */
    if (normal.max_hp_half < START_MAX_HP_HALF) {
        if (normal.hp_half > 0)
            normal.hp_half += START_MAX_HP_HALF - normal.max_hp_half;
        normal.max_hp_half = START_MAX_HP_HALF;
    }
    g.twilight = 0; g.arena = 0; g.arena_boss_idx = 0;
    derive_visited(&normal);
    derive_visited(&tw);
    slot_to_game(&normal);
    tw_slot = tw;
    normal_slot = normal;
    /* save antigo zerado destrava ato 3 / Crepusculo / Arena */
    if (flag_get(255) || flag_get(FL_BOSS_ESPELHO))
        flag_set(FL_GAME_BEATEN);
    if (tw.valid) {
        /* crepusculo vencido tambem marca o meta na campanha normal */
        int tw_beaten = ((tw.flags[FL_BOSS_ECLIPSE >> 3] >>
                          (FL_BOSS_ECLIPSE & 7)) & 1) ||
                        ((tw.flags[FL_BOSS_GUARDIAO >> 3] >>
                          (FL_BOSS_GUARDIAO & 7)) & 1);
        if (tw_beaten) flag_set(FL_TWILIGHT_BEATEN);
    }
    g.has_save = 1;
    if (!quiet) audio_set_volumes(g.music_vol, g.sfx_vol);
    return 1;
}

/* ------------------------------------------------------- boot/novo jogo */
static void reset_runtime_statics(void) {
    int i;
    for (i = 0; i < MAX_ENEMIES; i++) {
        en_cd[i] = en_aux[i] = 0;
        en_seen_x[i] = 80; en_seen_y[i] = PLAY_Y + 60; en_seen_t[i] = 0;
        en_kx[i] = en_ky[i] = 0;
        enemy_hit_mark[i] = -1;
        copy_enemy[i] = 0;
    }
    for (i = 0; i < MAX_PROJ; i++) {
        int k;
        proj_aux[i] = 0; proj_target_y[i] = 0; proj_hit_mask[i] = 0;
        for (k = 0; k < (GRID_W * GRID_H + 31) / 32; k++)
            proj_tile_mask[i][k] = 0;
    }
    for (i = 0; i < MAX_PICKUPS; i++) pickup_carried_by[i] = -1;
    for (i = 0; i < MAX_BLOCKS; i++) block_vx[i] = block_vy[i] = 0;
    for (i = 0; i < GRID_W * GRID_H; i++) tile_hit_frame[i] = -9999;
    shock.active = 0; slow_t = 0; mare_t = 0;
    dialog_age = 0; dialog_swallow = 0;
    pvx = pvy = 0; charge_blocked = 0;
    boss_pattern = 0; boss_cd = 90; boss_aux = 0;
    boss_last_pattern = -1; boss_combo = 0; boss_feint = 0;
    boss_feint_frames = 0; boss_reposition_cd = 0;
    boss_predict_roll = 0; prev_roll_t = 0;
    prev_px = g.px; prev_py = g.py; player_vx = player_vy = 0;
    boss_confuse_t = 0; boss_seen_x = 80; boss_seen_y = PLAY_Y + 60;
}
void game_boot(void) {
    memset(&g, 0, sizeof g);
    g.mode = MODE_TITLE;
    g.lang = 0; g.music_vol = 3; g.sfx_vol = 2;
    prev_music_vol = 3;
    g.max_hp_half = START_MAX_HP_HALF; g.hp_half = START_MAX_HP_HALF;
    g.selected = -1; g.reward_power = -1; g.message_id = -1;
    g.room = R_VILA; g.checkpoint_room = R_VILA;
    g.checkpoint_x = 80; g.checkpoint_y = PLAY_Y + 60;
    g.px = 80; g.py = PLAY_Y + 60; g.pdir = 0;
    g.resume_room = R_VILA; g.resume_x = 80; g.resume_y = PLAY_Y + 60;
    g.resume_dir = 0; g.resume_valid = 0;
    g.rng = 0xA0A11A5u;
    g.dialog_id = -1;
    cur_music = -1;
    memset(&tw_slot, 0, sizeof tw_slot);
    memset(&normal_slot, 0, sizeof normal_slot);
    arena_saved_valid = 0;
    lantern_on = 0; arrow_type = 0;
    reset_runtime_statics();
    pending_intro = -1; pending_final = 0; pending_shop = -1;
    puzzle_done = 0;
    if (!quiet) audio_set_volumes(g.music_vol, g.sfx_vol);
    set_music(MUS_TITLE);
}
void game_new(int plus) {
    int lang = g.lang, mv = g.music_vol, sv = g.sfx_vol;
    int keep_items[ITEM_COUNT], keep_powers = 0, keep_max = START_MAX_HP_HALF, keep_rupees = 0;
    int keep_shield = 0, keep_blade = 0, keep_arrows = 0, keep_bombs = 0;
    int keep_potions = 0, keep_kills = 0, keep_deaths = 0, keep_frames = 0;
    int keep_sword = 0, keep_shield_lvl = 0, keep_bag = 0, keep_big = 0;
    int keep_fire = 0, keep_ice = 0, keep_bait = 0, keep_temp = 0;
    int keep_boots = 0;
    unsigned char keep_visited[12];
    memset(keep_visited, 0, sizeof keep_visited);
    int meta_beaten = flag_get(FL_GAME_BEATEN) || flag_get(255) ||
                      flag_get(FL_BOSS_ESPELHO);
    int meta_twilight = flag_get(FL_TWILIGHT_BEATEN);
    int meta_arena = flag_get(FL_ARENA_CLEARED);
    float sx, sy;
    int i;
    for (i = 0; i < ITEM_COUNT; i++) keep_items[i] = plus ? g.has_item[i] : 0;
    if (plus) {
        keep_powers = g.powers;
        keep_max = g.max_hp_half > START_MAX_HP_HALF ? g.max_hp_half : START_MAX_HP_HALF;
        keep_rupees = g.rupees; keep_shield = g.shield_reinforced;
        keep_blade = g.secret_blade; keep_arrows = g.arrows;
        keep_bombs = g.bombs; keep_potions = g.potions;
        keep_kills = g.kills; keep_deaths = g.deaths; keep_frames = g.play_frames;
        keep_sword = g.sword_level; keep_shield_lvl = g.shield_level;
        keep_bag = g.rupee_bag; keep_big = g.potions_big;
        keep_fire = g.fire_arrows; keep_ice = g.ice_arrows;
        keep_bait = g.bait; keep_temp = g.temp_heart_half;
        keep_boots = g.crystal_boots;
        memcpy(keep_visited, g.visited, sizeof keep_visited);
    }
    memset(&g, 0, sizeof g);
    g.lang = lang; g.music_vol = mv; g.sfx_vol = sv;
    g.max_hp_half = keep_max; g.hp_half = keep_max;
    for (i = 0; i < ITEM_COUNT; i++) g.has_item[i] = keep_items[i];
    g.powers = keep_powers; g.rupees = keep_rupees;
    g.shield_reinforced = keep_shield; g.secret_blade = keep_blade;
    g.arrows = keep_arrows; g.bombs = keep_bombs; g.potions = keep_potions;
    g.has_item[ITEM_POTION] = g.potions > 0;
    g.kills = keep_kills; g.deaths = keep_deaths; g.play_frames = keep_frames;
    g.sword_level = keep_sword; g.shield_level = keep_shield_lvl;
    g.rupee_bag = keep_bag; g.potions_big = keep_big;
    g.fire_arrows = keep_fire; g.ice_arrows = keep_ice;
    g.bait = keep_bait; g.temp_heart_half = keep_temp;
    g.crystal_boots = keep_boots;
    memcpy(g.visited, keep_visited, sizeof g.visited);
    g.has_item[ITEM_POTION] = (g.potions > 0 || g.potions_big > 0);
    /* meta-progresso nunca apaga: destrava Crepusculo/Arena e o
     * cosmetico de titulo sobrevivem a NG+/novo jogo; o slot do
     * crepusculo tambem (save separado) */
    if (meta_beaten) flag_set(FL_GAME_BEATEN);
    if (meta_twilight) flag_set(FL_TWILIGHT_BEATEN);
    if (meta_arena) flag_set(FL_ARENA_CLEARED);
    g.selected = -1;
    for (i = 0; i < ITEM_COUNT; i++)
        if (g.has_item[i]) { g.selected = i; break; }
    g.reward_power = -1; g.message_id = -1; g.dialog_id = -1;
    if (plus) {
        static const int pow_flags[12] = {
            FL_POWER_GIRO, FL_POWER_PEDRA, FL_POWER_LUZ, FL_POWER_MARE,
            FL_POWER_REFLEXO, FL_POWER_MARES, FL_POWER_VIDRO, FL_POWER_ECLIPSE,
            FL_POWER_VENTO_CALMO, FL_POWER_LUZ_ALVORADA,
            FL_POWER_PASSO_CRISTAL, FL_POWER_AURORA_ETERNA
        };
        for (i = 0; i < 12; i++)
            if (g.powers & (1 << i)) flag_set(pow_flags[i]);
        if (g.sword_level > 0) flag_set(FL_BIA_SWORD);
        if (g.shield_level >= 1) flag_set(FL_BIA_SHIELD);
    }
    g.room = R_VILA; g.checkpoint_room = R_VILA;
    g.rng = 0xA0A11A5u;
    g.has_save = plus ? 1 : 0;
    reset_runtime_statics();
    pending_intro = -1; pending_final = 0; pending_shop = -1;
    pending_aviso = -1;
    room_spawn_pos(&sx, &sy);
    g.checkpoint_x = sx; g.checkpoint_y = sy;
    g.resume_room = R_VILA; g.resume_x = sx; g.resume_y = sy;
    g.resume_dir = 0; g.resume_valid = 1;
    enter_room(R_VILA, sx, sy, ENTER_INTRO);
    g.mode = MODE_STORY; g.mode_t = 0; g.story_page = 0;
    set_music(MUS_TITLE);
}
/* v16: save que ja derrotou a Rainha (antes da v16) recebe o aviso
 * dos Girassois uma vez ao Continuar; quem derrota agora ouve no
 * dialogo pos-chefe (flag marcada la). */
static void maybe_girassol_aviso(void) {
    int id, flag;
    if (g.arena) return;
    if (flag_get(FL_BOSS_GUARDIAO) && !flag_get(FL_BOSS_CORACAO) &&
        !flag_get(FL_CRISTAL_AVISO)) {
        id = DLG_CRISTAL_AVISO; flag = FL_CRISTAL_AVISO;
    } else if (flag_get(FL_BOSS_ECLIPSE) &&
               !flag_get(FL_BOSS_GUARDIAO) &&
               !flag_get(FL_GIRASSOL_AVISO)) {
        id = DLG_GIRASSOL_AVISO; flag = FL_GIRASSOL_AVISO;
    } else return;
    if (g.mode == MODE_DIALOG) { pending_aviso = id; return; }
    flag_set(flag);
    save_game();
    start_dialog(id, 0);
}
void game_continue(void) {
    /* v14: volta de onde parou (sala/posicao/direcao salvas);
     * save antigo sem resume cai no checkpoint */
    int room = g.resume_valid ? g.resume_room : g.checkpoint_room;
    float x = g.resume_valid ? g.resume_x : g.checkpoint_x;
    float y = g.resume_valid ? g.resume_y : g.checkpoint_y;
    if (g.hp_half <= 0) g.hp_half = g.max_hp_half;
    enter_room(room, x, y, ENTER_INTRO | ENTER_SEAL);
    if (g.resume_valid) g.pdir = g.resume_dir;
    g.mode = MODE_PLAY; g.mode_t = 0;
    music_for_context();
    maybe_trigger_intro();
    maybe_girassol_aviso();
}
static void start_after_story(void) {
    g.mode = MODE_PLAY; g.mode_t = 0;
    g.checkpoint_room = R_VILA;
    g.checkpoint_x = g.px; g.checkpoint_y = g.py;
    save_game();
    music_for_context();
    maybe_trigger_intro();
}

/* ------------------------------------------------------- entrar na sala */
/* ponto de nascimento valido: chao livre (sem parede/agua/obstaculo,
 * bloco ou NPC). Morcego voa, mas reposicionado tambem cai em chao. */
static int spawn_point_valid(float x, float y) {
    int tx = (int)floor((double)(x / TILE));
    int ty = (int)floor((double)((y - PLAY_Y) / TILE));
    if (!walkable_tile(tx, ty)) return 0;
    if (box_collides(x, y, 3.5f, 3.0f, 0)) return 0;
    if (block_overlap(x, y, -1)) return 0;
    if (room_def()->npc != NPC_NONE && distf(x, y, npc_x, npc_y) < 10.0f)
        return 0;
    return 1;
}
/* Nenhum inimigo nasce sobreposto/colado no heroina, venha ele da sala,
 * de invocacao de chefe/maguinho ou da divisao do slime: se o ponto
 * pretendido esta perto demais (ou invalido), reposiciona para o tile
 * livre valido mais perto do pretendido a >= min_dist do heroina
 * (SPAWN_MIN_DIST normal; WAVE_SPAWN_MIN_DIST p/ wave/invocado);
 * sem nenhum tile a essa distancia, o valido mais distante do heroina. */
static void safe_spawn_pos(int type, float ix, float iy, float min_dist,
                           float *ox, float *oy) {
    int pass, gx, gy;
    float best_x = ix, best_y = iy, best_score = 1e18f;
    int intended_ok = (type == EN_BAT || type == EN_FANTASMA || type == EN_VAGALUME)
        ? (ix > 6 && ix < LW - 6 && iy > PLAY_Y + 6 && iy < PLAY_Y + PLAY_H - 4)
        : spawn_point_valid(ix, iy);
    if (intended_ok && distf(ix, iy, g.px, g.py) >= min_dist) {
        *ox = ix; *oy = iy;
        return;
    }
    for (pass = 0; pass < 2; pass++) {
        int found = 0;
        best_score = 1e18f;
        for (gy = 1; gy < GRID_H - 1; gy++)
            for (gx = 1; gx < GRID_W - 1; gx++) {
                float cx = gx * TILE + 5.0f, cy = PLAY_Y + gy * TILE + 6.0f;
                float dh, score;
                int i, crowded = 0;
                if (!spawn_point_valid(cx, cy)) continue;
                dh = distf(cx, cy, g.px, g.py);
                if (pass == 0 && dh < min_dist) continue;
                for (i = 0; i < MAX_ENEMIES; i++)
                    if (g.enemies[i].alive &&
                        distf(cx, cy, g.enemies[i].x, g.enemies[i].y) < 9.0f)
                        crowded = 1;
                if (pass == 0 && crowded) continue;
                /* perto do pretendido; no fallback, longe do heroina */
                score = (pass == 0)
                    ? distf(cx, cy, ix, iy) + (crowded ? 40.0f : 0.0f)
                    : -dh * 4.0f + distf(cx, cy, ix, iy) * 0.1f;
                if (score < best_score) {
                    best_score = score; best_x = cx; best_y = cy; found = 1;
                }
            }
        if (found) break;
    }
    *ox = best_x; *oy = best_y;
}
static int spawn_enemy_ex(int type, float x, float y, float min_dist,
                          int telegraph) {
    int i;
    float sx, sy;
    if (type <= EN_NONE || type > EN_ESCORPIAO) return -1;
    safe_spawn_pos(type, x, y, min_dist, &sx, &sy);
    for (i = 0; i < MAX_ENEMIES; i++) {
        Enemy *e = &g.enemies[i];
        if (e->alive) continue;
        memset(e, 0, sizeof *e);
        e->type = type; e->alive = 1;
        e->hp = ENEMY_HP[type] + (g.twilight && type != EN_MINI_SLIME ? 1 : 0);
        e->x = sx; e->y = sy; e->home_x = sx; e->home_y = sy;
        e->dir = 0; e->spawn_grace = 45;    /* graca sem dano de contato */
        e->stun_t = 0;
        e->t = type == EN_SAPO ? 55 : type == EN_FANTASMA ? 150 :
               type == EN_LEEVER ? 70 :
               (type == EN_SLIME || type == EN_MINI_SLIME) ? 30 :
               type == EN_MAGE ? 200 : 0;
        en_cd[i] = 60 + rng_range(90);
        if (g.twilight) en_cd[i] = en_cd[i] * 3 / 4;
        en_aux[i] = rng_range(360);
        en_seen_x[i] = sx; en_seen_y[i] = sy; en_seen_t[i] = 0;
        en_kx[i] = en_ky[i] = 0; copy_enemy[i] = 0;
        enemy_hit_mark[i] = -1;
        if (telegraph) {
            /* surgindo: invisivel/inofensivo por ~45 frames, so a
             * poeira avisa onde vai nascer (ver game.h) */
            e->state = ENEMY_STATE_SPAWNING;
            e->t = ENEMY_SPAWN_TELEGRAPH_FRAMES;
            burst(sx, sy - 2, 0xC8B898, 8, 20);
        }
        return i;
    }
    return -1;
}
static void spawn_enemy(int type, float x, float y) {
    spawn_enemy_ex(type, x, y, SPAWN_MIN_DIST, 0);
}
/* wave/invocado: nasce longe (>= WAVE_SPAWN_MIN_DIST) e com telegraph */
static int spawn_enemy_far(int type, float x, float y) {
    return spawn_enemy_ex(type, x, y, WAVE_SPAWN_MIN_DIST, 1);
}
static void place_enemy_spawn(int type, int tx, int ty) {
    /* spawn_enemy garante distancia do heroina e ponto livre valido */
    spawn_enemy(type, tx * TILE + 5.0f, PLAY_Y + ty * TILE + 6.0f);
}
static void place_enemy_spawn_far(int type, int tx, int ty) {
    spawn_enemy_far(type, tx * TILE + 5.0f, PLAY_Y + ty * TILE + 6.0f);
}
static void boss_init(const RoomDef *r, int seal) {
    int boss = g.arena ? ARENA_BOSSES[clampi(g.arena_boss_idx, 0, 11)]
                       : r->boss;
    memset(&g.boss, 0, sizeof g.boss);
    g.boss.boss = boss;
    if (boss == BOSS_NONE || boss < BOSS_ALDAN || boss > BOSS_CORACAO) {
        g.boss.boss = BOSS_NONE; return;
    }
    if (!g.arena && flag_get(boss_flag(boss)))
        return;                     /* ja derrotado: sala livre */
    g.boss.alive = 1;
    g.boss.max_hp = BOSS_HP[boss] * 2;   /* meios-pontos */
    g.boss.hp = g.boss.max_hp;
    g.boss.stun_t = 0; g.boss.stun_cd = 0;
    find_free_near(8, 4, &g.boss.x, &g.boss.y);
    if (distf(g.boss.x, g.boss.y, g.px, g.py) < 35.0f) {
        int gx, gy;
        float best = 1e9f;
        for (gy = 1; gy < GRID_H - 1; gy++)
            for (gx = 1; gx < GRID_W - 1; gx++) {
                float cx = gx * TILE + 5.0f, cy = PLAY_Y + gy * TILE + 6.0f;
                float d = distf(cx, cy, 80, PLAY_Y + 45);
                if (!walkable_tile(gx, gy)) continue;
                if (distf(cx, cy, g.px, g.py) < 35.0f) d += 200.0f;
                if (d < best) { best = d; g.boss.x = cx; g.boss.y = cy; }
            }
    }
    g.boss.state = (boss == BOSS_NAIARA || boss == BOSS_VERME) ? 4 : 0;
    g.boss.t = (boss == BOSS_NAIARA) ? 150 : (boss == BOSS_VERME) ? 170 : 60;
    g.boss.sealed = seal ? 1 : 0;
    if (g.twilight) g.boss.phase = 1;   /* crepusculo: furia desde o inicio */
    boss_pattern = 0;
    boss_last_pattern = -1; boss_combo = 0; boss_feint = 0;
    boss_reposition_cd = 240;
    boss_cd = (boss == BOSS_ALDAN) ? 150 : 110;  /* Aldan respira mais */
    boss_aux = 0;
    /* Luz da Alvorada: coracao temporario ao entrar em sala de
     * chefe da campanha/crepusculo (arena mantem o desafio) */
    if (!g.arena && has_luz_alvorada() && g.temp_heart_half < 4) {
        g.temp_heart_half = clampi(g.temp_heart_half + 2, 0, 4);
        burst(g.px, g.py - 10, 0xFFE28A, 14, 30);
    }
    eclipse_cycle_t = 0;
    anchor_phase = 0;
    if (seal) { sfx(SFX_DOOR_SEAL); pending_seal_msg = 1; }
}
/* v17: se o ponto de nascimento cair dentro de parede/obstaculo
 * (transicao, Continuar de save antigo, checkpoint), empurra a
 * Sofia p/ o ponto livre mais proximo, preferindo p/ dentro da
 * sala. Sem isso ela ficava presa p/ sempre: todo passo a partir
 * de uma posicao sobreposta continua colidindo. */
static void ensure_free_spawn(void) {
    int dx, dy, ix = 0, iy = 0, found = 0;
    float best_x = g.px, best_y = g.py, best_score = 1e18f;
    if (can_stand_player(g.px, g.py)) return;
    if (g.px < 40.0f) ix = 1;
    else if (g.px > LW - 40.0f) ix = -1;
    if (g.py < PLAY_Y + 30.0f) iy = 1;
    else if (g.py > PLAY_Y + PLAY_H - 30.0f) iy = -1;
    for (dy = -44; dy <= 44; dy++) {
        for (dx = -44; dx <= 44; dx++) {
            float cx = g.px + dx, cy = g.py + dy;
            float score;
            if (cx < 5.0f || cx > LW - 5.0f ||
                cy < PLAY_Y + 5.0f || cy > PLAY_Y + PLAY_H - 4.0f)
                continue;
            score = (float)(dx * dx + dy * dy) -
                    2.0f * (float)(dx * ix + dy * iy);
            if (score >= best_score) continue;
            if (!can_stand_player(cx, cy)) continue;
            best_score = score; best_x = cx; best_y = cy; found = 1;
        }
    }
    if (found) {
        g.px = best_x; g.py = best_y;
        entry_x = g.px; entry_y = g.py;
    }
}
static void enter_room(int room, float x, float y, int opts) {
    const RoomDef *r;
    int tx, ty, i;
    if (room == R_ARENA && !g.arena && !g.twilight) {
        /* entrada fisica da arena (norte do Porto): comeca o boss
         * rush guardando a campanha normal p/ restaurar ao sair */
        memcpy(&arena_saved, &g, sizeof g);
        arena_saved_valid = 1;
        g.arena = 1;
        g.arena_boss_idx = 0;
        g.hp_half = g.max_hp_half;
        g.temp_heart_half = 0;
    }
    g.room = clampi(room, 0, ROOM_COUNT - 1);
    r = room_def();
    /* v14: faixinha nunca atravessa de sala (contexto da sala antiga) */
    g.toast_t = 0; g.toast[0] = 0;
    buttons_covered_prev = -1;
    g.px = clampf(x, 5, LW - 5);
    g.py = clampf(y, PLAY_Y + 5, PLAY_Y + PLAY_H - 4);
    memset(g.enemies, 0, sizeof g.enemies);
    memset(g.projs, 0, sizeof g.projs);
    memset(g.parts, 0, sizeof g.parts);
    memset(g.pickups, 0, sizeof g.pickups);
    memset(g.blocks, 0, sizeof g.blocks);
    g.n_blocks = 0;
    reset_runtime_statics();
    memset(altered_tile, 0, sizeof altered_tile);
    entry_x = g.px; entry_y = g.py;
    dash_grace = 0; ice_crack_t = 0; hook_pull_t = 0;
    g.dash_t = 0; g.hook_t = 0;
    g.roll_t = 0; g.roll_cd = 0; g.defending = 0;
    compute_npc_chest();
    for (ty = 0; ty < GRID_H; ty++)
        for (tx = 0; tx < GRID_W; tx++)
            if (tile_at(tx, ty) == 'B' && g.n_blocks < MAX_BLOCKS) {
                g.blocks[g.n_blocks].x = tx * TILE + 5.0f;
                g.blocks[g.n_blocks].y = PLAY_Y + ty * TILE + 5.0f;
                g.blocks[g.n_blocks].seated = 0;
                g.n_blocks++;
            }
    puzzle_done = (r->puzzle_flag >= 0 && flag_get(r->puzzle_flag)) ? 1 : 0;
    g.puzzle_state = (r->puzzle == PZ_BRIDGE && puzzle_done) ? 1 : 0;
    g.puzzle_t = 0; g.puzzle_step = 0; g.wave = 0; g.wind_t = 0;
    /* puzzles do ato 3 resetam ao sair/voltar (sem softlock) */
    if (r->puzzle == PZ_TIDE) { g.puzzle_state = 0; g.puzzle_t = 300; }
    if (r->puzzle == PZ_LIGHT_SHADOW) { g.puzzle_state = 0; g.puzzle_t = 360; }
    if (r->puzzle == PZ_MIRAGE)
        g.puzzle_state = count_char('*') > 0 ? (g.room % count_char('*')) : 0;
    if (r->puzzle == PZ_BELL_ECLIPSE) g.puzzle_t = 900;
    /* espelhos/placas: sequencia recomeca ao entrar (sem softlock) */
    if (r->puzzle == PZ_MIRROR_LIGHT || r->puzzle == PZ_WEIGHT_SEQ) {
        g.puzzle_step = 0; g.puzzle_state = 0; g.puzzle_t = 0;
    }
    g.dark_lit = ((r->puzzle == PZ_DARK_SWITCH ||
                   r->puzzle == PZ_LANTERN_DARK) && puzzle_done) ? 1 : 0;
    if (lantern_on || (g.powers & POW_ECLIPSE) || has_luz_alvorada())
        g.dark_lit = 1;
    g.torches_lit = 0;
    if ((r->puzzle == PZ_MIRROR_LIGHT || r->puzzle == PZ_WEIGHT_SEQ) &&
        puzzle_done)
        g.torches_lit = 0xF;        /* lampadas de progresso acesas */
    if (r->puzzle == PZ_TORCHES && puzzle_done) {
        int n = 0;
        for (ty = 0; ty < GRID_H; ty++)
            for (tx = 0; tx < GRID_W; tx++)
                if (tile_at(tx, ty) == '!') n++;
        g.torches_lit = n >= 30 ? 0x3fffffff : ((1 << n) - 1);
    }
    ensure_free_spawn();
    g.chest_opened_here = flag_get(chest_seen_flag(r));
    g.extra_chest_opened_here = flag_get(FL_INVIS_CAPE_CHEST);
    boss_confuse_t = 0;
    boss_seen_x = g.px; boss_seen_y = g.py;
    g.atk_t = g.atk_buffer = g.charge_t = g.spin_t = g.item_cd = 0;
    g.knock_t = 0; g.hurt_t = 0;
    /* graca ao entrar na sala (casa com o spawn_grace dos inimigos) */
    if (g.invuln_t < 45) g.invuln_t = 45;
    pending_intro = -1; pending_final = 0; pending_seal_msg = 0;
    boss_init(r, (opts & ENTER_SEAL) != 0);
    for (i = 0; i < MAX_ENEMIES; i++) {
        int type = r->spawns[i][0];
        if (type == EN_NONE) break;
        /* sala de waves ainda nao vencida: a 1a leva tambem e wave
         * (longe + telegraph); sala comum nasce normal */
        if (r->puzzle == PZ_WAVES && !puzzle_done)
            place_enemy_spawn_far(type, r->spawns[i][1], r->spawns[i][2]);
        else
            place_enemy_spawn(type, r->spawns[i][1], r->spawns[i][2]);
    }
    if (r->puzzle == PZ_WAVES && !puzzle_done) {
        int any = 0;
        for (i = 0; i < MAX_ENEMIES; i++) if (g.enemies[i].alive) any = 1;
        if (!any) {
            place_enemy_spawn_far(EN_OCTOROK, 2, 2);
            place_enemy_spawn_far(EN_OCTOROK, 13, 2);
            place_enemy_spawn_far(EN_SLIME, 8, 2);
        }
    }
    mark_visited(g.room);
    /* v16: segredo nao descoberto nesta sala — jinglezinho uma vez
     * por entrada + brilhinhos no ar (sem revelar o ponto) */
    g.secret_hint_t = 0;
    if (!g.arena && room_secret_undiscovered(r)) {
        g.secret_hint_t = 240;
        sfx(SFX_SECRET_HINT);
    }
    if ((opts & ENTER_CHECKPOINT) && r->checkpoint && !g.boss.alive &&
        !g.arena) {
        g.checkpoint_room = g.room;
        show_toast(g.lang ? "Checkpoint saved" : "Checkpoint salvo");
        g.checkpoint_x = g.px; g.checkpoint_y = g.py;
        save_game();
    }
    /* v16: faixinha contextual na Trilha enquanto a ala nao conclui */
    if (!g.arena && g.room == R_TRILHA_PORTO &&
        flag_get(FL_BOSS_ECLIPSE) && !flag_get(FL_BOSS_GUARDIAO))
        show_toast(g.lang ? "South: Sunflower Fields"
                          : "Ao sul: Campos de Girassol");
    if (!g.arena && g.room == R_GIRASSOL &&
        flag_get(FL_BOSS_GUARDIAO) && !flag_get(FL_BOSS_CORACAO))
        show_toast(g.lang ? "South: Crystal Caverns"
                          : "Ao sul: Cavernas de Cristal");
    if (opts & ENTER_INTRO) {
        int id = (g.lang == 1 && r->intro_en >= 0) ? r->intro_en : r->intro_pt;
        if (id < 0 && g.boss.alive && !g.arena)
            id = boss_dialog_pre(g.boss.boss);
        if (g.arena) id = -1;       /* arena: sem dialogo, direto a luta */
        if (g.room == R_FINAL && id < 0 && !g.arena) pending_final = 1;
        if (id >= 0 && id < DLG_COUNT && !flag_get(intro_seen_flag(g.room))) {
            flag_set(intro_seen_flag(g.room));
            pending_intro = id;
            pending_intro_after = (g.room == R_FINAL) ? 3 : 0;
        }
    }
    if (g.mode == MODE_PLAY || g.mode == MODE_DIALOG || g.mode == MODE_MESSAGE)
        music_for_context();
}
static void maybe_trigger_intro(void) {
    if (pending_final) {
        pending_final = 0;
        g.mode = MODE_ENDING; g.mode_t = 0;
        flag_set(255);
        if (!g.twilight) flag_set(FL_GAME_BEATEN);
        save_game();
        set_music(MUS_ENDING);
        return;
    }
    if (pending_intro >= 0) {
        int id = pending_intro, after = pending_intro_after;
        pending_intro = -1;
        start_dialog(id, after);
    } else if (pending_seal_msg) {
        pending_seal_msg = 0;
        show_message(TX_DOORS_SEALED);
    }
}

/* ------------------------------------------------------- dialogo/loja */
/* v15: botoes que avancam dialogo (qualquer um, sem mirar) */
#define DIALOG_ADVANCE_BTNS (BTN_Y | BTN_A | BTN_B | BTN_X | BTN_L | BTN_R | BTN_START | BTN_SELECT)
/* conta codepoints UTF-8 (acentos contam 1) */
static int utf8_count(const char *s) {
    int n = 0;
    if (!s) return 0;
    while (*s) { if (((unsigned char)*s & 0xC0) != 0x80) n++; s++; }
    return n;
}
static const char *dialog_line_text(const DialogDef *d, int line) {
    const char *s;
    if (!d || line < 0 || line > 5) return "";
    s = g.lang == 1 ? d->lines_en[line] : d->lines_pt[line];
    if (!s) s = d->lines_pt[line];
    return s ? s : "";
}
static int dialog_line_count(const DialogDef *d) {
    int n = 0;
    if (!d) return 0;
    while (n < 6 && (g.lang == 1 ? d->lines_en[n] : d->lines_pt[n])) n++;
    if (n == 0) while (n < 6 && d->lines_pt[n]) n++;
    return n;
}
static void start_dialog(int id, int after) {
    const DialogDef *d = (id >= 0 && id < DLG_COUNT) ? dialog_get(id) : NULL;
    if (!d || dialog_line_count(d) == 0) {
        g.dialog_after = after;
        dialog_finish();
        return;
    }
    g.dialog_id = id; g.dialog_line = 0; g.dialog_after = after;
    g.dialog_chars = 0; dialog_age = 0;
    g.mode = MODE_DIALOG; g.mode_t = 0;
}
static void dialog_finish(void) {
    int after = g.dialog_after;
    g.dialog_after = 0;
    if (after == 1) {           /* recompensa do chefe: portas abrem */
        g.boss.sealed = 0;
        sfx(SFX_GATE);
        g.mode = MODE_REWARD; g.mode_t = 0;
        set_music(MUS_CALM);
    } else if (after == 2) {    /* abre portas */
        g.boss.sealed = 0;
        sfx(SFX_GATE);
        show_message(TX_DOORS_OPEN);
    } else if (after == 3) {    /* final */
        g.mode = MODE_ENDING; g.mode_t = 0;
        flag_set(255);
        if (!g.twilight) flag_set(FL_GAME_BEATEN);
        save_game();
        set_music(MUS_ENDING);
    } else if (pending_shop >= 0) {
        int npc = pending_shop;
        pending_shop = -1;
        open_shop(npc);
    } else if (pending_aviso >= 0) {
        int id = pending_aviso;
        pending_aviso = -1;
        flag_set(id == DLG_CRISTAL_AVISO ? FL_CRISTAL_AVISO
                                         : FL_GIRASSOL_AVISO);
        save_game();
        start_dialog(id, 0);
    } else if (pending_seal_msg) {
        pending_seal_msg = 0;
        show_message(TX_DOORS_SEALED);
    } else {
        g.mode = MODE_PLAY; g.mode_t = 0;
        music_for_context();
    }
}
static void open_shop(int npc) {
    g.shop_npc = npc; g.shop_sel = 0;
    if (g.shop_sel >= shop_count(npc)) g.shop_sel = 0;
    g.mode = MODE_SHOP; g.mode_t = 0;
    set_music(MUS_CALM);
}

/* ------------------------------------------------------- recompensas */
static void heal_player(int half) {
    g.hp_half = clampi(g.hp_half + half, 0, g.max_hp_half);
}
static void give_item(int item) {
    g.has_item[item] = 1;
    if (g.selected < 0) g.selected = item;
}
static void apply_reward(int rw, int *tx_out) {
    int tx = TX_GOT_ITEM;
    switch (rw) {
    case RW_KEY: g.keys++; tx = TX_KEY_GOT; break;
    case RW_RUPEES30: add_rupees(30); break;
    case RW_HEART_CONTAINER:
        g.max_hp_half += 2; g.hp_half = g.max_hp_half; tx = TX_HEART_GOT; break;
    case RW_BOOMERANG: give_item(ITEM_BOOMERANG); g.selected = ITEM_BOOMERANG; break;
    case RW_BOW: give_item(ITEM_BOW); g.arrows += 20; g.selected = ITEM_BOW; break;
    case RW_BOMBS: give_item(ITEM_BOMB); g.bombs += 10; g.selected = ITEM_BOMB; break;
    case RW_POTION:
        g.potions++; g.has_item[ITEM_POTION] = 1;
        if (g.selected < 0) g.selected = ITEM_POTION;
        break;
    case RW_ARROWS: g.arrows += 20; break;
    case RW_FRAGMENT: g.fragments++; tx = TX_FRAGMENT; break;
    case RW_SECRET_BLADE: g.secret_blade = 1; tx = TX_SECRET_GOT; break;
    case RW_SECRET_HEART:
        g.max_hp_half += 2; g.hp_half = g.max_hp_half; tx = TX_SECRET_GOT; break;
    case RW_SECRET_TREASURE: add_rupees(100); tx = TX_SECRET_GOT; break;
    case RW_HOOK: give_item(ITEM_HOOK); g.selected = ITEM_HOOK; tx = TX_HOOK; break;
    case RW_CAPE: give_item(ITEM_CAPE); g.selected = ITEM_CAPE; tx = TX_CAPE; break;
    case RW_HAMMER: give_item(ITEM_HAMMER); g.selected = ITEM_HAMMER; tx = TX_HAMMER; break;
    case RW_LANTERN: give_item(ITEM_LANTERN); g.selected = ITEM_LANTERN; tx = TX_LANTERN; break;
    case RW_ICE_BOOTS: give_item(ITEM_ICE_BOOTS); g.selected = ITEM_ICE_BOOTS; tx = TX_ICE_BOOTS; break;
    case RW_INVIS_CAPE: give_item(ITEM_INVIS_CAPE); g.selected = ITEM_INVIS_CAPE; tx = TX_INVIS_CAPE; break;
    case RW_SWORD_LONG:
        g.sword_level = 1; flag_set(FL_BIA_SWORD); tx = TX_SWORD_LONG; break;
    case RW_SHIELD_STEEL:
        if (g.shield_level < 1) g.shield_level = 1;
        g.shield_reinforced = 1; flag_set(FL_BIA_SHIELD);
        tx = TX_SHIELD_STEEL; break;
    case RW_RUPEE_BAG:
        if (g.rupee_bag < 2) g.rupee_bag++;
        tx = TX_RUPEE_BAG; break;
    case RW_POTION_BIG:
        g.potions_big++; g.has_item[ITEM_POTION] = 1;
        tx = TX_POTION_BIG; break;
    case RW_CRYSTAL_MANTLE:
        g.shield_level = 3; g.shield_reinforced = 1;
        tx = TX_CRYSTAL_MANTLE; break;
    case RW_CRYSTAL_BOOTS:
        g.crystal_boots = 1;
        tx = TX_CRYSTAL_BOOTS; break;
    default: add_rupees(10); break;
    }
    g.arrows = clampi(g.arrows, 0, 999);
    g.bombs = clampi(g.bombs, 0, 999);
    if (tx_out) *tx_out = tx;
}
/* apresentacao do conteudo do bau: tela MODE_REWARD com o item
 * erguido, nome e descricao (render pelo codigo 100+RW_* em
 * reward_power); so fecha confirmando com A/B (update_reward).
 * Bau ja aberto nao repete nem duplica (flag persistente). */
static void present_chest_reward(int rw) {
    g.reward_power = REWARD_CHEST_BASE + rw;
    g.message_id = TX_GOT_ITEM;
    g.mode = MODE_REWARD; g.mode_t = 0;
    sfx(SFX_FANFARE);
    burst(g.px, g.py - 14, 0xFFD94A, 22, 40);
}
static void open_chest(void) {
    const RoomDef *r = room_def();
    int tx;
    if (g.chest_opened_here || chest_tx < 0) return;
    g.chest_opened_here = 1;
    flag_set(chest_seen_flag(r));
    sfx(SFX_CHEST);
    burst(chest_tx * TILE + 5.0f, PLAY_Y + chest_ty * TILE + 3.0f, 0xFFD94A, 18, 34);
    apply_reward(r->chest_reward, &tx);
    (void)tx;
    save_game();
    present_chest_reward(r->chest_reward);
}
/* bau extra (segundo 'C' da sala): recompensa propria com flag nova,
 * sem tocar na recompensa/flag do bau principal — quem ja abriu o
 * principal em versao antiga ainda encontra este fechado. */
static void open_extra_chest(void) {
    int tx;
    if (g.extra_chest_opened_here || chest2_tx < 0) return;
    g.extra_chest_opened_here = 1;
    flag_set(FL_INVIS_CAPE_CHEST);
    sfx(SFX_CHEST);
    burst(chest2_tx * TILE + 5.0f, PLAY_Y + chest2_ty * TILE + 3.0f, 0xBFE8FF, 18, 34);
    apply_reward(RW_INVIS_CAPE, &tx);
    (void)tx;
    save_game();
    present_chest_reward(RW_INVIS_CAPE);
}
static void spawn_pickup(int type, float x, float y) {
    int i;
    for (i = 0; i < MAX_PICKUPS; i++) {
        if (g.pickups[i].alive) continue;
        g.pickups[i].alive = 1; g.pickups[i].type = type; g.pickups[i].t = 0;
        g.pickups[i].carried = 0; pickup_carried_by[i] = -1;
        g.pickups[i].x = clampf(x, 8, LW - 8);
        g.pickups[i].y = clampf(y, PLAY_Y + 8, PLAY_Y + PLAY_H - 6);
        return;
    }
}
static void drop_roll(float x, float y) {
    int roll = rng_range(100);
    if (roll < (g.hp_half < g.max_hp_half ? 26 : 12)) spawn_pickup(0, x, y);
    else if (roll < 56) spawn_pickup(1, x, y);
    else if (roll < 64) spawn_pickup(2, x, y);
    else if (roll < 76 && g.has_item[ITEM_BOW]) spawn_pickup(4, x, y);
    else if (roll < 88 && g.has_item[ITEM_BOMB]) spawn_pickup(5, x, y);
}
static void update_pickups(void) {
    int i;
    for (i = 0; i < MAX_PICKUPS; i++) {
        Pickup *p = &g.pickups[i];
        if (!p->alive) continue;
        if (pickup_carried_by[i] >= 0) {
            /* trazido pelo bumerangue: segue ele ate o heroina pegar */
            Proj *b = &g.projs[pickup_carried_by[i]];
            if (b->alive && b->type == 5 && b->friendly) {
                p->x = b->x; p->y = b->y + 2.0f; p->carried = 1;
            } else {
                pickup_carried_by[i] = -1; p->carried = 0;
            }
        }
        p->t++;
        if (p->t > 600 && !p->carried) { p->alive = 0; continue; }
        if (distf(p->x, p->y, g.px, g.py - 3) < 9.0f) {
            p->alive = 0; p->carried = 0; pickup_carried_by[i] = -1;
            switch (p->type) {
            case 0: heal_player(2); sfx(SFX_HEAL); break;
            case 1: add_rupees(1); sfx(SFX_RUPEE); break;
            case 2: add_rupees(5); sfx(SFX_RUPEE); break;
            case 3: g.keys++; sfx(SFX_PICKUP); break;
            case 4: g.arrows += 5; sfx(SFX_PICKUP); break;
            case 5: g.bombs += 3; sfx(SFX_PICKUP); break;
            default: sfx(SFX_PICKUP); break;
            }
            burst(p->x, p->y, 0xFFF2A8, 6, 22);
        }
    }
}

/* ------------------------------------------------------- dano/morte */
static void hurt_player(int dmg_half, float from_x, float from_y) {
    float dx, dy, d;
    if (g.invuln_t > 0 || g.hp_half <= 0) return;
    if (g.mode != MODE_PLAY && g.mode != MODE_MESSAGE) return;
    if (g.dash_t > 0) return;               /* capa: invencivel no dash */
    if (g.roll_t > 0) return;               /* rolamento: esquiva (v10) */
    if (g.defending && dmg_half > 0) {
        /* Defesa ativa (L/R segurado): golpe corpo a corpo/contato
         * frontal ou lateral reduzido, sem knockback, com clang.
         * Reforcado/espelhado anulam golpe leve (1 meio-coracao).
         * Pelas costas nao protege. Sem defender, o escudo passivo
         * NAO reduz melee/contato (so bloqueia projetil frontal). */
        float sx = from_x - g.px, sy = from_y - g.py;
        float sd = (float)sqrt((double)(sx * sx + sy * sy));
        float dot = sd > 0.1f
            ? (DIR_X[g.pdir] * sx + DIR_Y[g.pdir] * sy) / sd : 1.0f;
        if (dot > -0.2f) {
            int reduced = (dmg_half + 1) / 2;
            if ((g.shield_reinforced || g.shield_level >= 1) &&
                dmg_half <= 1)
                reduced = 0;
            sfx(SFX_SHIELD);
            burst(g.px + DIR_X[g.pdir] * 8, g.py - 5 + DIR_Y[g.pdir] * 6,
                  0xFFE9A8, 9, 30);
            if (reduced <= 0) { g.invuln_t = 24; return; }
            dmg_half = reduced;
            g.hp_half -= dmg_half;
            g.invuln_t = 45; g.hurt_t = 8; g.since_hurt_t = 0; mare_t = 0;
            g.charge_t = 0; g.knock_t = 0;
            if (g.hp_half <= 0) {   /* morte segue o fluxo normal abaixo */
                g.hp_half = 1;      /* devolve p/ o fluxo decidir */
                dmg_half = 1;
            } else {
                return;
            }
        }
    }
    if ((g.powers & POW_VIDRO) && g.glass_cd <= 0 && dmg_half > 0) {
        /* Pele de Vidro: anula um golpe, recarga longa */
        g.glass_cd = 1800;                  /* 30s */
        g.invuln_t = 45;
        sfx(SFX_GLASS);
        burst(g.px, g.py - 8, 0xBFE8FF, 16, 36);
        return;
    }
    if (g.powers & POW_PEDRA) dmg_half = (dmg_half + 1) / 2;
    if (g.shield_level >= 3 && dmg_half > 1) dmg_half--; /* Manto */
    if (g.temp_heart_half > 0) {            /* coracao temporario absorve */
        int absorbed = g.temp_heart_half < dmg_half
                           ? g.temp_heart_half : dmg_half;
        g.temp_heart_half -= absorbed;
        dmg_half -= absorbed;
        if (dmg_half <= 0) {
            g.invuln_t = 45;
            sfx(SFX_GLASS);
            burst(g.px, g.py - 8, 0xFFB8C8, 10, 28);
            return;
        }
    }
    g.hp_half -= dmg_half;
    g.invuln_t = 60; g.hurt_t = 14; g.since_hurt_t = 0; mare_t = 0;
    g.charge_t = 0;
    dx = g.px - from_x; dy = g.py - from_y;
    d = (float)sqrt((double)(dx * dx + dy * dy));
    if (d < 0.1f) { dx = -DIR_X[g.pdir]; dy = -DIR_Y[g.pdir]; d = 1; }
    if (!(g.powers & POW_PEDRA)) {
        g.knock_t = 12;
        g.knock_vx = dx / d * 78.0f;
        g.knock_vy = dy / d * 78.0f;
    } else {
        g.knock_t = 0; g.knock_vx = g.knock_vy = 0;
    }
    sfx(SFX_HURT);
    burst(g.px, g.py - 6, 0xE8453C, 8, 30);
    if (g.hp_half <= 0 && g.potions_big > 0 && !g.arena) {
        /* pocao grande: revive uma vez com metade dos coracoes */
        g.potions_big--;
        g.has_item[ITEM_POTION] = (g.potions > 0 || g.potions_big > 0);
        g.hp_half = g.max_hp_half / 2 > 0 ? g.max_hp_half / 2 : 2;
        g.invuln_t = 120;
        sfx(SFX_HEAL); sfx(SFX_FANFARE);
        show_banner(TX_POTION_BIG, 110);
        burst(g.px, g.py - 8, 0x8FE88F, 24, 40);
        save_if_has();
        return;
    }
    if (g.hp_half <= 0) {
        g.hp_half = 0;
        g.deaths++;
        /* morte: Continuar volta ao checkpoint, nao ao ponto da queda */
        g.resume_room = g.checkpoint_room;
        g.resume_x = g.checkpoint_x; g.resume_y = g.checkpoint_y;
        g.resume_dir = 0; g.resume_valid = 1;
        g.mode = MODE_GAMEOVER; g.mode_t = 0; g.menu_sel = 0;
        set_music(MUS_OFF);
        sfx(SFX_BOSS_DIE);
        save_if_has();
    }
}
static void mare_update(void) {
    int aurora = (g.powers & POW_AURORA_ETERNA) ||
                 flag_get(FL_POWER_AURORA_ETERNA);
    if (g.twilight && !aurora) return;      /* crepusculo: sem Mare */
    if (!(g.powers & POW_MARE) && !aurora) return;
    if (g.hp_half <= 0 || g.hp_half >= g.max_hp_half) { mare_t = 0; return; }
    if (g.boss.alive && g.boss.sealed && !aurora) return;
    if (!aurora && g.since_hurt_t < 480) { mare_t = 0; return; }
    mare_t++;
    if (mare_t >= (aurora ? 420 : 300)) {
        mare_t = 0;
        heal_player(1);
        sfx(SFX_HEAL);
        burst(g.px, g.py - 8, 0x7FE8C8, 8, 20);
    }
}
static void kill_enemy(int idx) {
    Enemy *e = &g.enemies[idx];
    int type = e->type;
    float x = e->x, y = e->y;
    e->alive = 0;
    g.kills++;
    sfx(SFX_ENEMY_DIE);
    burst(x, y - 4, 0xB8E986, 14, 38);
    if (type == EN_SLIME) {
        /* spawn_enemy afasta os minis do heroina e da graca de contato */
        spawn_enemy(EN_MINI_SLIME, clampf(x - 7, 10, LW - 10), y);
        spawn_enemy(EN_MINI_SLIME, clampf(x + 7, 10, LW - 10), y);
    } else {
        drop_roll(x, y);
    }
    /* ondas: limpar a onda chama a proxima; ultima abre a grade */
    if (room_def()->puzzle == PZ_WAVES && !puzzle_done) {
        int i, any = 0;
        for (i = 0; i < MAX_ENEMIES; i++) if (g.enemies[i].alive) any = 1;
        if (!any) {
            g.wave++;
            show_toast(g.lang ? "Wave %d of 3" : "Onda %d de 3", g.wave);
            if (g.wave >= 3) {
                solve_puzzle(1);
            } else {
                int n = 2 + g.wave, k;
                static const int types[3] = { EN_OCTOROK, EN_SLIME, EN_SPIDER };
                static const int types_lagoa[3] = {
                    EN_SAPO, EN_CARANGUEJO, EN_PORCO_ESPINHO
                };
                static const int types_cristal[3] = {
                    EN_VAGALUME, EN_ESCORPIAO, EN_CRISTALINO
                };
                const int *tt = g.room == R_LAGOA ? types_lagoa :
                    (g.room >= R_CRISTAL_ENTRADA &&
                     g.room <= R_CRISTAL_ALTAR) ? types_cristal : types;
                sfx(SFX_TELEPORT);
                for (k = 0; k < n; k++)
                    place_enemy_spawn_far(tt[(g.wave + k) % 3],
                                          2 + (k * 5) % 12, 2 + (k % 2) * 5);
            }
        }
    }
}
static void damage_enemy(int idx, int dmg, float kx, float ky, int src) {
    Enemy *e = &g.enemies[idx];
    if (!e->alive) return;
    if (e->state == ENEMY_STATE_SPAWNING) return;  /* ainda surgindo */
    if (e->type == EN_FANTASMA && e->state == 2) return; /* escondido */
    if (e->type == EN_LEEVER && e->state == 0) { sfx(SFX_SHIELD); return; }
    if (e->type == EN_PORCO_ESPINHO && e->state == 2) {
        /* enrolado: invulneravel (inclusive bumerangue/bomba) */
        sfx(SFX_SHIELD);
        burst(e->x, e->y - 5, 0xC8D4E8, 5, 24);
        return;
    }
    if (e->type == EN_CARANGUEJO && src != SRC_BOOMERANG) {
        /* escudo frontal: so apanha pelas costas (rolar p/ tras e
         * bater). kx/ky = direcao do golpe; frente = DIR[e->dir].
         * Golpe de frente/lado rebate com clang e ele vira p/ Sofia. */
        float fx = (float)DIR_X[e->dir], fy = (float)DIR_Y[e->dir];
        float kd = (float)sqrt((double)(kx * kx + ky * ky));
        if (kd < 0.1f || (kx * fx + ky * fy) / kd > -0.20f) {
            float dx = g.px - e->x, dy = g.py - e->y;
            sfx(SFX_SHIELD);
            burst(e->x + fx * 7, e->y - 4 + fy * 5, 0xFFE9A8, 7, 28);
            if (e->state == 0 && en_aux[idx] > 18) en_aux[idx] = 18;
            if (fabsf(dx) > fabsf(dy)) e->dir = dx > 0 ? 3 : 2;
            else if (dy != 0) e->dir = dy > 0 ? 0 : 1;
            return;
        }
    }
    if (e->type == EN_CRISTALINO && e->state != 3 &&
        src != SRC_BOOMERANG && src != SRC_BOMB && src != SRC_HAMMER) {
        /* frente de cristal blindada: lado/costas ou tonto apanha;
         * bomba e martelo quebram a guarda de qualquer lado */
        float fx = (float)DIR_X[e->dir], fy = (float)DIR_Y[e->dir];
        float kd = (float)sqrt((double)(kx * kx + ky * ky));
        if (kd < 0.1f || (kx * fx + ky * fy) / kd < -0.35f) {
            sfx(SFX_SHIELD);
            burst(e->x + fx * 7, e->y - 5 + fy * 5, 0xBFE8FF, 7, 28);
            return;
        }
    }
    if (src == SRC_BOOMERANG) {
        /* bumerangue nao fere inimigo comum: so deixa tonto, parado,
         * sem andar/atacar/dar contato, e depois volta ao normal.
         * Leever so atordoa fora da terra (state 2). */
        if (e->type == EN_LEEVER && e->state != 2) { sfx(SFX_SHIELD); return; }
        if (e->hp <= 0) return;
        /* tontura cancela telegrafos/pulos: volta ao estado calmo */
        if (e->type == EN_SAPO) { e->state = 0; e->t = 60; }
        if (e->type == EN_PORCO_ESPINHO && e->state == 1) e->state = 0;
        if (e->type == EN_CARANGUEJO && e->state != 3) e->state = 0;
        if (e->type == EN_FANTASMA && e->state == 1) { e->state = 0; e->t = 150; }
        e->stun_t = BOOMERANG_STUN_FRAMES;
        e->hurt_t = 8;
        e->vx = e->vy = 0;
        en_kx[idx] = en_ky[idx] = 0;
        sfx(SFX_STUN);
        burst(e->x, e->y - 9, 0xFFE28A, 7, 22);
        return;
    }
    e->hp -= dmg;
    e->hurt_t = 8;
    en_kx[idx] = kx; en_ky[idx] = ky;
    sfx(SFX_HIT);
    burst(e->x, e->y - 4, 0xFFFFFF, 5, 26);
    if (src == SRC_SWORD) { /* faiscas do corte */
        burst(e->x, e->y - 5, 0xFFE28A, 8, 40);
        burst(e->x, e->y - 5, 0x9FE8FF, 5, 30);
    }
    if (e->hp <= 0) kill_enemy(idx); /* tonto tambem morre na hora;
        slime divide ja, minis nascem longe do heroina com graca */
}
static void boss_defeated(void) {
    int idx = g.boss.boss - BOSS_ALDAN;
    int boss = g.boss.boss;
    float x = g.boss.x, y = g.boss.y;
    g.boss.alive = 0; g.boss.hp = 0;
    if (g.arena) {
        /* arena: cura entre lutas, proximo chefe ou fim; campanha
         * normal intocada (restaurada ao sair) */
        int i;
        sfx(SFX_BOSS_DIE); sfx(SFX_FANFARE);
        burst(x, y - 6, 0xFFD94A, 42, 58);
        for (i = 0; i < MAX_PROJ; i++)
            if (g.projs[i].alive && !g.projs[i].friendly) g.projs[i].alive = 0;
        for (i = 0; i < MAX_ENEMIES; i++)
            if (copy_enemy[i]) { g.enemies[i].alive = 0; copy_enemy[i] = 0; }
        g.arena_boss_idx++;
        g.hp_half = g.max_hp_half;
        g.boss.sealed = 0;
        if (g.arena_boss_idx >= 12) {
            if (arena_saved_valid) memcpy(&g, &arena_saved, sizeof g);
            arena_saved_valid = 0;
            g.arena = 0;
            flag_set(FL_ARENA_CLEARED);
            g.menu_sel = 0;
            g.mode = MODE_TITLE; g.mode_t = 0;
            save_game();
            set_music(MUS_TITLE);
        } else {
            float sx, sy;
            show_banner(TX_ARENA, 110);
            room_spawn_pos(&sx, &sy);
            enter_room(R_ARENA, sx, sy, ENTER_SEAL);
            g.mode = MODE_MESSAGE; g.mode_t = 0;
            g.message_id = TX_ARENA; g.message_t = 110;
            music_for_context();
        }
        return;
    }
    /* sealed continua 1 ate o dialogo pos terminar */
    if (boss <= BOSS_ESPELHO) g.fragments++;   /* ato 3: sem fragmento novo */
    flag_set(boss_flag(boss));
    flag_set(boss_power_flag(boss));
    g.powers |= boss_power_bit(boss);
    g.reward_power = idx;
    if (boss == BOSS_ECLIPSE) {
        if (g.twilight) flag_set(FL_TWILIGHT_BEATEN);
        else flag_set(FL_GAME_BEATEN);
        flag_set(FL_GIRASSOL_AVISO); /* dialogo pos ja avisa a grade */
    }
    if (boss == BOSS_GUARDIAO && g.twilight)
        flag_set(FL_TWILIGHT_BEATEN);
    if (boss == BOSS_CORACAO) {
        if (g.twilight) flag_set(FL_TWILIGHT_BEATEN);
        else flag_set(FL_GAME_BEATEN);
    }
    g.checkpoint_room = g.room;
    g.checkpoint_x = g.px; g.checkpoint_y = g.py;
    sfx(SFX_BOSS_DIE); sfx(SFX_FANFARE);
    burst(x, y - 6, 0xFFD94A, 42, 58);
    burst(x, y - 6, 0xFFFFFF, 24, 40);
    {
        int i;
        for (i = 0; i < MAX_PROJ; i++)
            if (g.projs[i].alive && !g.projs[i].friendly) g.projs[i].alive = 0;
        for (i = 0; i < MAX_ENEMIES; i++)
            if (copy_enemy[i]) { g.enemies[i].alive = 0; copy_enemy[i] = 0; }
    }
    save_game();
    start_dialog(boss_dialog_pos(boss), 1);
}
static void damage_boss(int dmg, int src) { damage_boss_half(dmg * 2, src); }
static void damage_boss_half(int dmg_half_in, int src) {
    Boss *b = &g.boss;
    int vulnerable, dmg_half;
    if (!b->alive) return;
    if (src == SRC_BOOMERANG) {
        /* So o Aldan (primeiro chefe) toma dano e atordoa com o
         * bumerangue: meio golpe de espada, interrompe o ataque e
         * abre janela p/ bater; cooldown impede loop infinito.
         * Nos outros chefes o bumerangue so rebate (sem dano, sem
         * atordoar, vulnerabilidades intactas). */
        if (b->boss != BOSS_ALDAN || b->stun_t > 0 || b->stun_cd > 0) {
            sfx(SFX_SHIELD);
            burst(b->x, b->y - 8, 0xC8D4E8, 4, 24);
            return;
        }
        b->stun_t = ALDAN_STUN_FRAMES;
        b->stun_cd = ALDAN_STUN_COOLDOWN;
        b->state = 3;                   /* atordoado */
        b->t = ALDAN_STUN_FRAMES;
        b->telegraph = 0;
        b->vx = b->vy = 0;
        sfx(SFX_STUN);
        burst(b->x, b->y - 14, 0xFFE28A, 12, 30);
        dmg_half = 1;                   /* metade da espada (2) */
    } else {
        switch (b->boss) {
        case BOSS_GOLEM: vulnerable = (b->state == 3); break;
        case BOSS_NAIARA: vulnerable = (b->state == 2 || b->state == 5); break;
        case BOSS_ESPELHO: vulnerable = (b->state == 3 || src == SRC_REFLECTED); break;
        case BOSS_VERME:
            /* boca aberta apos bater no pilar/parede (ou martelada na
             * investida, que o faz bater e abrir a boca) */
            if (src == SRC_HAMMER && b->state == 8) {
                b->state = 3; b->t = 300; b->telegraph = 0;
                sfx(SFX_HAMMER);
                burst(b->x, b->y - 10, 0xFFE28A, 16, 40);
            }
            vulnerable = (b->state == 3);
            break;
        case BOSS_ECLIPSE:
            /* luz e sino: vulneravel; sombra: invulneravel */
            vulnerable = (b->state == 0 || b->state == 3 ||
                          src == SRC_REFLECTED);
            break;
        case BOSS_CORUJA:
            /* voando invulneravel; pousada (state 3) vulneravel */
            vulnerable = (b->state == 3);
            break;
        case BOSS_PRISMA:
            /* tecendo no ar invulneravel; pousada no casulo (3) apanha */
            vulnerable = (b->state == 3);
            break;
        case BOSS_CORACAO:
            /* nucleo exposto, exceto no pulso de guarda (state 6) */
            vulnerable = (b->state != 6);
            break;
        case BOSS_GUARDIAO:
            /* escudo de luz: so sem escudo (state 3). Projetil
             * devolvido derruba o escudo sem ferir. */
            if (src == SRC_REFLECTED && b->state != 3) {
                b->state = 3; b->t = 280; b->telegraph = 0;
                sfx(SFX_GLASS); sfx(SFX_BELL);
                burst(b->x, b->y - 10, 0xFFE28A, 22, 44);
                return;
            }
            vulnerable = (b->state == 3);
            break;
        default: vulnerable = 1; break;     /* Aldan, Elio, Ondina */
        }
        if (!vulnerable) {
            sfx(SFX_SHIELD);
            burst(b->x, b->y - 8, 0xC8D4E8, 4, 24);
            return;
        }
        dmg_half = dmg_half_in;         /* hp em meios-pontos */
    }
    b->hp -= dmg_half;
    b->hurt_t = 8;
    sfx(SFX_BOSS_HIT);
    burst(b->x, b->y - 8, 0xFFE28A, 7, 32);
    if (src == SRC_SWORD) burst(b->x, b->y - 8, 0xFFFFFF, 8, 44);
    if (b->hp > 0 && !b->phase && b->hp * 10 < b->max_hp * 3) {
        b->phase = 1;   /* furia: combos, fintas e reposicionamento */
        boss_combo = 0; boss_reposition_cd = 90;
        sfx(SFX_DOOR_SEAL);
        burst(b->x, b->y - 8, 0xE8453C, 20, 46);
    }
    if (b->hp <= 0) boss_defeated();
}

/* ------------------------------------------------------- puzzles */
static void solve_puzzle(int announce) {
    const RoomDef *r = room_def();
    int tx, ty;
    if (puzzle_done) return;
    puzzle_done = 1;
    if (r->puzzle_flag >= 0) flag_set(r->puzzle_flag);
    {
        const ExitDef *ex[4] = { &r->exit_n, &r->exit_e, &r->exit_s, &r->exit_w };
        int i;
        for (i = 0; i < 4; i++)
            if (ex[i]->lock == 2 && ex[i]->flag >= 0) flag_set(ex[i]->flag);
    }
    sfx(SFX_GATE);
    for (ty = 0; ty < GRID_H; ty++)
        for (tx = 0; tx < GRID_W; tx++)
            if (tile_at(tx, ty) == 'D')
                burst(tx * TILE + 5.0f, PLAY_Y + ty * TILE + 5.0f, 0xC8D4E8, 10, 30);
    if (announce && g.mode == MODE_PLAY) show_message(TX_DOORS_OPEN);
    else show_banner(TX_DOORS_OPEN, 100);
    save_if_has();
}
static int count_char(char c) {
    int tx, ty, n = 0;
    for (ty = 0; ty < GRID_H; ty++)
        for (tx = 0; tx < GRID_W; tx++)
            if (tile_at(tx, ty) == c) n++;
    return n;
}
static int index_of_char(char c, int tx, int ty) {
    int x, y, n = 0;
    for (y = 0; y < GRID_H; y++)
        for (x = 0; x < GRID_W; x++) {
            if (x == tx && y == ty) return n;
            if (tile_at(x, y) == c) n++;
        }
    return n;
}
static void hit_crystal(int tx, int ty, int src) {
    const RoomDef *r = room_def();
    float cx = tx * TILE + 5.0f, cy = PLAY_Y + ty * TILE + 5.0f;
    int idx, total;
    burst(cx, cy, 0x9FE8FF, 8, 28);
    /* cristais do altar derrubam o escudo do Guardiao */
    if (g.boss.alive && g.boss.boss == BOSS_GUARDIAO &&
        g.boss.state != 3 &&
        (src == SRC_BOOMERANG || src == SRC_ARROW || src == SRC_BEAM)) {
        g.boss.state = 3; g.boss.t = 280; g.boss.telegraph = 0;
        sfx(SFX_GLASS); sfx(SFX_BELL);
        burst(g.boss.x, g.boss.y - 10, 0xFFE28A, 22, 44);
        return;
    }
    switch (r->puzzle) {
    case PZ_MIRROR_LIGHT: {
        /* espelhos na ordem do objetivo (oeste, norte, leste, sul);
         * leitura do grid: norte=0, oeste=1, leste=2, sul=3.
         * So bumerangue/flecha/feixe contam; erro zera a sequencia.
         * Lampadas '!' do topo mostram o progresso. */
        static const int seq[4] = { 1, 0, 2, 3 };
        if (src != SRC_BOOMERANG && src != SRC_ARROW && src != SRC_BEAM) {
            sfx(SFX_SHIELD);
            break;
        }
        if (puzzle_done) { sfx(SFX_SWITCH); break; }
        idx = index_of_char('*', tx, ty);
        total = count_char('*');
        if (total <= 0) total = 1;
        if (idx == seq[g.puzzle_step % 4] % total) {
            g.puzzle_step++;
            show_toast(g.lang ? "Progress: %d of 4" : "Progresso: %d de 4", g.puzzle_step);
            g.puzzle_t = 900;           /* 15s p/ o proximo espelho */
            g.torches_lit = (1 << g.puzzle_step) - 1;
            sfx(SFX_BELL);
            burst(cx, cy, 0xFFE28A, 16, 36);
            if (g.puzzle_step >= 4) solve_puzzle(1);
        } else {
            g.puzzle_step = 0;
            g.torches_lit = 0;
            sfx(SFX_CANCEL);
        }
        break;
    }
    case PZ_BOOMERANG_CRYSTAL:
        if (src == SRC_BOOMERANG) { sfx(SFX_SWITCH); solve_puzzle(1); }
        else sfx(SFX_SHIELD);
        break;
    case PZ_COLOR_SEQ: case PZ_BELLS: {
        static const int seq_color[4] = { 0, 1, 2, 3 };
        static const int seq_bells[4] = { 0, 1, 2, 3 };
        const int *seq = (r->puzzle == PZ_COLOR_SEQ) ? seq_color : seq_bells;
        idx = index_of_char('*', tx, ty);
        total = count_char('*');
        if (total <= 0) total = 1;
        if (puzzle_done) { sfx(SFX_SWITCH); break; }
        if (idx == seq[g.puzzle_step % 4] % total) {
            g.puzzle_step++;
            show_toast(g.lang ? "Progress: %d of 4" : "Progresso: %d de 4", g.puzzle_step);
            g.puzzle_t = 600;
            sfx(SFX_SWITCH);
            if (g.puzzle_step >= (total < 4 ? total : 4)) solve_puzzle(1);
        } else {
            g.puzzle_step = 0;
            sfx(SFX_CANCEL);
        }
        break;
    }
    case PZ_DARK_SWITCH:
        g.dark_lit = 1;
        sfx(SFX_SWITCH);
        solve_puzzle(0);
        break;
    case PZ_BRIDGE:
        if (g.puzzle_state == 0) {
            g.puzzle_state = 1;
            sfx(SFX_SWITCH);
            solve_puzzle(0);
        } else {
            /* nao baixa com o heroina sobre a ponte */
            if (tile_at_px(g.px, g.py) == '=') { sfx(SFX_LOCKED); break; }
            g.puzzle_state = 0;
            sfx(SFX_SWITCH);
        }
        break;
    case PZ_TIDE:
        /* cristal alterna a mare na hora (tambem cicla sozinha) */
        g.puzzle_state = g.puzzle_state ? 0 : 1;
        g.puzzle_t = 300;
        sfx(SFX_SPLASH); sfx(SFX_SWITCH);
        burst(cx, cy, 0x9FE8FF, 14, 32);
        break;
    case PZ_MIRAGE: {
        /* so um cristal e verdadeiro; o falso some e a miragem muda */
        idx = index_of_char('*', tx, ty);
        total = count_char('*');
        if (puzzle_done) { sfx(SFX_SWITCH); break; }
        if (total <= 1 || idx == g.puzzle_state % total) {
            sfx(SFX_SWITCH);
            solve_puzzle(1);
        } else {
            g.puzzle_state = (g.puzzle_state + 1) % total;
            sfx(SFX_TELEPORT);
            burst(cx, cy, 0xE8D8FF, 16, 36);
        }
        break;
    }
    case PZ_LIGHT_SHADOW:
        /* cristal so responde na sombra; na luz, ele apaga a luz */
        if (puzzle_done) { sfx(SFX_SWITCH); break; }
        if (g.puzzle_state == 1) { sfx(SFX_SWITCH); solve_puzzle(1); }
        else {
            g.puzzle_state = 1; g.puzzle_t = 360;
            sfx(SFX_SWITCH);
            burst(cx, cy, 0x8A7FE8, 14, 32);
        }
        break;
    case PZ_BELL_ECLIPSE: {
        /* sinos em sequencia (ordem de leitura), com tempo folgado */
        idx = index_of_char('*', tx, ty);
        total = count_char('*');
        if (total <= 0) total = 1;
        sfx(SFX_BELL);
        if (puzzle_done) break;
        if (idx == g.puzzle_step % total) {
            g.puzzle_step++;
            show_toast(g.lang ? "Progress: %d of 4" : "Progresso: %d de 4", g.puzzle_step);
            g.puzzle_t = 900;
            if (g.puzzle_step >= (total < 4 ? total : 4)) solve_puzzle(1);
        } else {
            g.puzzle_step = 0;
            sfx(SFX_CANCEL);
        }
        break;
    }
    case PZ_TIMED_CRYSTAL:
        g.puzzle_t = 720;               /* 12s de corrida */
        if (r->puzzle_flag >= 0) flag_set(r->puzzle_flag);
        sfx(SFX_SWITCH); sfx(SFX_GATE);
        show_banner(TX_DOORS_OPEN, 80);
        break;
    default:
        sfx(SFX_SWITCH);
        if (r->puzzle != PZ_NONE && r->puzzle != PZ_BLOCK_BUTTON &&
            r->puzzle != PZ_MULTI_BLOCK && r->puzzle != PZ_ICE_BLOCK &&
            r->puzzle != PZ_WAVES && r->puzzle != PZ_WIND &&
            r->puzzle != PZ_TORCHES && r->puzzle != PZ_CRACKED_WALL &&
            r->puzzle != PZ_HOOK_POST && r->puzzle != PZ_DASH_GAP &&
            r->puzzle != PZ_HAMMER_STAKE && r->puzzle != PZ_LANTERN_DARK &&
            r->puzzle != PZ_ICE_SLIDE && r->puzzle != PZ_MIRROR_LIGHT &&
            r->puzzle != PZ_WEIGHT_SEQ)
            solve_puzzle(1);
        break;
    }
}
static void hit_tile(int tx, int ty, int src) {
    char c;
    int slot;
    if (tx < 0 || tx >= GRID_W || ty < 0 || ty >= GRID_H) return;
    c = tile_at(tx, ty);
    if (c != '*' && c != '!' && c != 'A') return;
    slot = ty * GRID_W + tx;
    if (g.frame - tile_hit_frame[slot] < 25) return;
    tile_hit_frame[slot] = g.frame;
    if (c == '*') { hit_crystal(tx, ty, src); return; }
    if (c == '!') {
        int idx;
        /* lampadas de progresso dos espelhos/placas: nao acendem
         * na mao, so pela sequencia certa */
        if (room_def()->puzzle == PZ_MIRROR_LIGHT ||
            room_def()->puzzle == PZ_WEIGHT_SEQ)
            return;
        idx = index_of_char('!', tx, ty);
        if (!(g.torches_lit & (1 << idx))) {
            int total = count_char('!');
            if (g.torches_lit == 0 && room_def()->puzzle == PZ_TORCHES)
                g.puzzle_t = 480;       /* 8s para acender todas */
            g.torches_lit |= 1 << idx;
            { int n = 0, b; for (b = 0; b < 16; b++) if (g.torches_lit & (1 << b)) n++;
              /* v14: so avisa onde tocha e o puzzle da sala */
              if (room_def()->puzzle == PZ_TORCHES ||
                  room_def()->puzzle == PZ_LANTERN_DARK)
                  show_toast(g.lang ? "Torches: %d of %d" : "Tochas: %d de %d", n, total); }
            sfx(SFX_SWITCH);
            burst(tx * TILE + 5.0f, PLAY_Y + ty * TILE + 3.0f, 0xFFB84A, 10, 26);
            if ((room_def()->puzzle == PZ_TORCHES ||
                 room_def()->puzzle == PZ_LANTERN_DARK) && total > 0 &&
                g.torches_lit == ((1 << total) - 1)) {
                g.dark_lit = 1;
                solve_puzzle(1);
            }
        }
        return;
    }
    /* alvo 'A': so flecha */
    if (src == SRC_ARROW) {
        sfx(SFX_SWITCH);
        burst(tx * TILE + 5.0f, PLAY_Y + ty * TILE + 5.0f, 0xFFE28A, 12, 32);
        if (room_def()->puzzle == PZ_ARROW_TARGET) solve_puzzle(1);
    } else {
        sfx(SFX_SHIELD);
    }
}
static void check_block_buttons(void) {
    int tx, ty, buttons = 0, covered = 0, i;
    const RoomDef *r = room_def();
    for (i = 0; i < g.n_blocks; i++) g.blocks[i].seated = 0;
    for (ty = 0; ty < GRID_H; ty++)
        for (tx = 0; tx < GRID_W; tx++) {
            if (tile_at(tx, ty) != 'O') continue;
            buttons++;
            for (i = 0; i < g.n_blocks; i++) {
                if ((int)floor((double)(g.blocks[i].x / TILE)) == tx &&
                    (int)floor((double)((g.blocks[i].y - PLAY_Y) / TILE)) == ty) {
                    g.blocks[i].seated = 1;
                    covered++;
                    break;
                }
            }
        }
    if (r->puzzle == PZ_WEIGHT_SEQ && !puzzle_done) {
        /* bloco sobre a placa certa da sequencia tambem conta como
         * peso (placa errada com bloco nao pune: da p/ empurrar) */
        static const int seq[4] = { 0, 2, 3, 1 };
        int want = seq[g.puzzle_step % 4];
        int seen = 0;
        for (ty = 0; ty < GRID_H; ty++)
            for (tx = 0; tx < GRID_W; tx++) {
                if (tile_at(tx, ty) != 'O') continue;
                if (seen++ != want) continue;
                for (i = 0; i < g.n_blocks; i++)
                    if ((int)floor((double)(g.blocks[i].x / TILE)) == tx &&
                        (int)floor((double)((g.blocks[i].y - PLAY_Y) / TILE)) == ty &&
                        g.puzzle_state != want + 1) {
                        g.puzzle_state = want + 1;
                        g.puzzle_step++;
            show_toast(g.lang ? "Progress: %d of 4" : "Progresso: %d de 4", g.puzzle_step);
                        g.puzzle_t = 900;
                        g.torches_lit = (1 << g.puzzle_step) - 1;
                        sfx(SFX_BELL);
                        if (g.puzzle_step >= 4) solve_puzzle(1);
                    }
            }
    }
    /* v14: "Botoes: X de Y" so na sala do puzzle de botoes e so
     * quando o progresso muda (nunca fora de contexto) */
    if ((r->puzzle == PZ_BLOCK_BUTTON || r->puzzle == PZ_MULTI_BLOCK) &&
        buttons > 0 && !puzzle_done) {
        if (buttons_covered_prev >= 0 && covered != buttons_covered_prev)
            show_toast(g.lang ? "Buttons: %d of %d" : "Botoes: %d de %d",
                       covered, buttons);
        buttons_covered_prev = covered;
    } else {
        buttons_covered_prev = -1;
    }
    if (buttons > 0 && covered >= buttons &&
        (r->puzzle == PZ_BLOCK_BUTTON || r->puzzle == PZ_MULTI_BLOCK ||
         r->puzzle == PZ_ICE_BLOCK || r->puzzle == PZ_HOOK_POST ||
         r->puzzle == PZ_DASH_GAP || r->puzzle == PZ_HAMMER_STAKE ||
         r->puzzle == PZ_LANTERN_DARK || r->puzzle == PZ_ICE_SLIDE ||
         r->puzzle == PZ_TIDE || r->puzzle == PZ_MIRAGE))
        solve_puzzle(1);
}

/* ------------------------------------------------------- projeteis */
static int spawn_proj(int type, float x, float y, float vx, float vy,
                      int friendly, int dmg, int life) {
    int i;
    for (i = 0; i < MAX_PROJ; i++) {
        Proj *p = &g.projs[i];
        if (p->alive) continue;
        memset(p, 0, sizeof *p);
        p->type = type; p->alive = 1; p->friendly = friendly;
        p->dmg = dmg; p->t = life;
        p->x = x; p->y = y; p->vx = vx; p->vy = vy;
        proj_aux[i] = 0; proj_target_y[i] = 0; proj_hit_mask[i] = 0;
        memset(proj_tile_mask[i], 0, sizeof proj_tile_mask[i]);
        return i;
    }
    return -1;
}
static int proj_solid_at(float x, float y, int *tx, int *ty) {
    char c;
    *tx = (int)floor((double)(x / TILE));
    *ty = (int)floor((double)((y - PLAY_Y) / TILE));
    if (*tx < 0 || *tx >= GRID_W || *ty < 0 || *ty >= GRID_H) return 1;
    c = tile_at(*tx, *ty);
    if (tile_altered(*tx, *ty)) return 0;
    switch (c) {
    case '#': case 'T': case 'H': case 'R': case 'C': case 'P':
    case '*': case '!': case 'A': case 'V': case 'G':
        return 1;
    case 'X': return !cracked_open();
    case 'D': return !gate_open();
    default: return 0; /* voa sobre agua/abismo/ponte */
    }
}
static void explode_bomb(float x, float y) {
    int i, tx, ty;
    sfx(SFX_EXPLOSION);
    burst(x, y - 3, 0xFF9A3C, 26, 52);
    burst(x, y - 3, 0x5A5A5A, 14, 34);
    for (i = 0; i < MAX_ENEMIES; i++) {
        Enemy *e = &g.enemies[i];
        if (e->alive && distf(e->x, e->y, x, y) < 24.0f)
            damage_enemy(i, 3, (e->x - x) * 2.2f, (e->y - y) * 2.2f, SRC_BOMB);
    }
    if (g.boss.alive && distf(g.boss.x, g.boss.y, x, y) < 30.0f) {
        if (g.boss.boss == BOSS_GOLEM && g.boss.state != 3) {
            g.boss.state = 3; g.boss.t = 260;   /* bomba atordoa o Golem */
            sfx(SFX_SWITCH);
            burst(g.boss.x, g.boss.y - 14, 0xFFE28A, 12, 30);
        }
        damage_boss(3, SRC_BOMB);
    }
    if (distf(g.px, g.py, x, y) < 16.0f) hurt_player(2, x, y);
    /* quebra parede rachada / segredos perto */
    for (ty = 0; ty < GRID_H; ty++)
        for (tx = 0; tx < GRID_W; tx++) {
            float cx, cy;
            if (tile_at(tx, ty) == '!') {
                cx = tx * TILE + 5.0f; cy = PLAY_Y + ty * TILE + 5.0f;
                if (distf(cx, cy, x, y) < 20.0f) hit_tile(tx, ty, SRC_BOMB);
            }
            if (tile_at(tx, ty) == 'R' &&
                room_def()->puzzle == PZ_HAMMER_STAKE &&
                distf(tx * TILE + 5.0f, PLAY_Y + ty * TILE + 5.0f, x, y) < 22.0f) {
                altered_tile[ty * GRID_W + tx] = 1;
                burst(tx * TILE + 5.0f, PLAY_Y + ty * TILE + 5.0f, 0xB8A888, 16, 40);
                solve_puzzle(1);
            }
            if (tile_at(tx, ty) != 'X') continue;
            cx = tx * TILE + 5.0f; cy = PLAY_Y + ty * TILE + 5.0f;
            if (distf(cx, cy, x, y) >= 22.0f) continue;
            {
                const RoomDef *r = room_def();
                const ExitDef *ex[4] = { &r->exit_n, &r->exit_e, &r->exit_s, &r->exit_w };
                int k;
                for (k = 0; k < 4; k++)
                    if (ex[k]->lock == 4 && ex[k]->flag >= 0) flag_set(ex[k]->flag);
                burst(cx, cy, 0xB8A888, 20, 44);
                sfx(SFX_GATE);
                if (r->puzzle == PZ_CRACKED_WALL) solve_puzzle(1);
                else show_banner(TX_DOORS_OPEN, 100);
                save_if_has();
            }
        }
}
static int sword_active(void) {
    /* golpe descendente (v10): levanta a espada (atk 12..10, ainda
     * sem acerto) e desce cortando (atk 9..3). v15: a recuperacao
     * (atk 2..1) tambem acerta — a lamina continua desenhada na
     * frente, entao inimigo que encosta nela apanha. */
    return (g.atk_t >= 1 && g.atk_t <= 9) || g.spin_t > 0;
}
/* Capa da Invisibilidade: desfaz o efeito (ataque, outro item,
 * fim do tempo ou cancelar) e comeca a recarga. Inimigos que
 * perderam o alvo ganham um respiro antes de atirar de novo. */
#define INVIS_FRAMES 300            /* 5s invisivel */
#define INVIS_COOLDOWN_FRAMES 480   /* 8s de recarga */
static void end_invisibility(void) {
    int i;
    if (g.invis_t <= 0) return;
    g.invis_t = 0;
    g.invis_cd = INVIS_COOLDOWN_FRAMES;
    burst(g.px, g.py - 6, 0xBFE8FF, 10, 26);
    for (i = 0; i < MAX_ENEMIES; i++)
        if (g.enemies[i].alive && en_cd[i] < 40) en_cd[i] = 40;
}
/* Caixa generosa IGUAL nas 4 direcoes (v13): origem nos pes do
 * heroina (px,py) e alvo medido nos pes dela — sem o deslocamento
 * vertical que encolhia/esticava o alcance conforme a direcao.
 * Caixa 33x33 centrada 10px a frente: alcance 26,5px a frente,
 * 16,5px p/ cada lado (diagonais e colado/sobreposto pegam) e so
 * 6,5px atras (atras longe nao pega). Espada Longa: 39x39, centro
 * 13px, alcance 32,5px, mesma sobra atras. Giro: raio 22 ao redor
 * dos pes, igual em qualquer direcao. Quem chama confere a linha
 * de visao (sword_los_clear). */
/* raio do giro: 22 normal; coracoes cheios 27; cheios + Lamina
 * de Luz 31 (a luz amplia o giro, combinando os dois poderes) */
static float spin_radius(void) {
    if (g.hp_half >= g.max_hp_half)
        return (g.powers & POW_LUZ) ? 31.0f : 27.0f;
    return 22.0f;
}
static int point_in_sword(float x, float y) {
    if (g.spin_t > 0) return distf(x, y, g.px, g.py) <= spin_radius();
    if (g.atk_t >= 1 && g.atk_t <= 9) {
        float reach = g.sword_level > 0 ? 13.0f : 10.0f; /* Espada Longa */
        float half = g.sword_level > 0 ? 19.5f : 16.5f;
        float cx = g.px + DIR_X[g.pdir] * reach;
        float cy = g.py + DIR_Y[g.pdir] * reach;
        return fabsf(x - cx) <= half && fabsf(y - cy) <= half;
    }
    return 0;
}
/* linha de visao do corte (v15, pedido do Robson): a espada e o giro
 * ATRAVESSAM os obstaculos do cenario — arvore, pedra, caixa/bloco,
 * cerca baixa, pilar, casa, bau — porque os inimigos se escondiam
 * atras deles. So a PAREDE DA SALA limita: '#' da borda, grade
 * fechada e parede rachada ainda fechada. Agua/abismo nao bloqueiam.
 * O tile do alvo nao bloqueia o proprio acerto. */
static int sword_los_clear(float x, float y) {
    float x1 = g.px, y1 = g.py - 4;
    float d = distf(x1, y1, x, y);
    int steps, i, ttx, tty;
    if (d < 4.0f) return 1;             /* sobreposto ao heroina */
    ttx = (int)floor((double)(x / TILE));
    tty = (int)floor((double)((y - PLAY_Y) / TILE));
    steps = (int)(d / 2.0f) + 1;
    for (i = 1; i < steps; i++) {
        float t = (float)i / (float)steps;
        float sx = x1 + (x - x1) * t, sy = y1 + (y - y1) * t;
        int tx = (int)floor((double)(sx / TILE));
        int ty = (int)floor((double)((sy - PLAY_Y) / TILE));
        char c;
        if (tx < 0 || tx >= GRID_W || ty < 0 || ty >= GRID_H) return 0;
        if (tx == ttx && ty == tty && tile_at(tx, ty) != '#') continue;
        c = tile_at(tx, ty);
        if (tile_altered(tx, ty)) continue;
        if (c == '#') return 0;                    /* parede da sala */
        if (c == 'D' && !gate_open()) return 0;    /* grade fechada */
        if (c == 'X' && !cracked_open()) return 0; /* rachada fechada */
        /* arvore/pedra/casa/bau/pilar/alvo/cristal/tocha e blocos: obstaculo, nao bloqueia */
    }
    return 1;
}
/* v15: raio do corpo desenhado de cada inimigo. A espada acerta o
 * CORPO (sprite), nao so o ponto central: era por isso que a lamina
 * encostava visualmente — principalmente no slime verde, o sprite
 * mais largo (16px) — e nao dava dano. Slime 9 / mini 7 (maior que
 * o desenho, com folga), demais 7, chefe 11. */
static float enemy_body_radius(const Enemy *e) {
    if (e->type == EN_SLIME) return 9.0f;
    if (e->type == EN_MINI_SLIME) return 7.0f;
    return 7.0f;
}
/* corpo dentro do arco E com alguma parte visivel alcancavel: testa
 * varios pontos do corpo (centro, bordas, alto). Nos cantos, basta a
 * parte exposta estar no arco e sem parede na frente dela; atras de
 * parede de verdade, nenhum ponto passa. Sobreposto sempre passa. */
static int body_in_sword(float x, float y, float r) {
    static const float OFF[9][2] = {
        {0,0},{-1,0},{1,0},{0,-1},{0,1},
        {-0.7f,-0.7f},{0.7f,-0.7f},{-0.7f,0.7f},{0.7f,0.7f}
    };
    int i;
    if (distf(x, y, g.px, g.py) < 6.0f) return 1;   /* sobreposto */
    if (g.spin_t <= 0) {
        /* corte normal nao acerta quem esta todo atras dela (o corpo
         * colado atras, a menos de 6px do centro, ja passou acima) */
        float fwd = (x - g.px) * DIR_X[g.pdir] + (y - g.py) * DIR_Y[g.pdir];
        if (fwd < -6.0f) return 0;
    }
    for (i = 0; i < 9; i++) {
        float px2 = x + OFF[i][0] * r, py2 = y + OFF[i][1] * r - 3.0f;
        if (point_in_sword(px2, py2) && sword_los_clear(px2, py2))
            return 1;
    }
    return 0;
}
static void sword_hit_checks(void) {
    int i, tx, ty, dmg, base;
    if (!sword_active()) return;
    /* corte normal = base; giro = 1,5x (chefe em meios-pontos
     * exatos; inimigo arredonda p/ cima: 2/3/5 conforme upgrades).
     * A carga de 30 frames continua sendo o custo do giro. */
    base = 1 + (g.secret_blade ? 1 : 0) + (g.sword_level > 0 ? 1 : 0);
    dmg = g.spin_t > 0 ? (base * 3 + 1) / 2 : base;
    for (i = 0; i < MAX_ENEMIES; i++) {
        Enemy *e = &g.enemies[i];
        if (!e->alive || enemy_hit_mark[i] == swing_counter) continue;
        if (e->state == ENEMY_STATE_SPAWNING) continue;
        if (e->type == EN_FANTASMA && e->state == 2) continue;
        if (body_in_sword(e->x, e->y, enemy_body_radius(e))) {
            float kx = (e->x - g.px) * 3.0f, ky = (e->y - g.py) * 3.0f;
            /* sobreposto: direcao do golpe = direcao encarada (sem
             * isso o escudo do caranguejo rebatia p/ sempre colado) */
            if (distf(e->x, e->y, g.px, g.py) < 9.0f) {
                kx += DIR_X[g.pdir] * 24.0f;
                ky += DIR_Y[g.pdir] * 24.0f;
            }
            enemy_hit_mark[i] = swing_counter;
            damage_enemy(i, dmg, kx, ky, SRC_SWORD);
        }
    }
    if (g.boss.alive && boss_hit_mark != swing_counter &&
        body_in_sword(g.boss.x, g.boss.y, 11.0f)) {
        boss_hit_mark = swing_counter;
        if (g.spin_t > 0) damage_boss_half(base * 3, SRC_SWORD);
        else damage_boss(dmg, SRC_SWORD);
    }
    /* cristais/tochas/alvos dentro do corte */
    for (ty = 0; ty < GRID_H; ty++)
        for (tx = 0; tx < GRID_W; tx++) {
            char c = tile_at(tx, ty);
            if (c != '*' && c != '!') continue;
            if (point_in_sword(tx * TILE + 5.0f, PLAY_Y + ty * TILE + 5.0f) &&
                sword_los_clear(tx * TILE + 5.0f, PLAY_Y + ty * TILE + 5.0f))
                hit_tile(tx, ty, SRC_SWORD);
        }
    /* reflexo: rebate projeteis inimigos (so com o poder) */
    if (g.powers & POW_REFLEXO) {
        for (i = 0; i < MAX_PROJ; i++) {
            Proj *p = &g.projs[i];
            float tx2, ty2, d;
            if (!p->alive || p->friendly || p->type == 7) continue;
            if (!point_in_sword(p->x, p->y) || !sword_los_clear(p->x, p->y))
                continue;
            p->friendly = 1; p->reflected = 1;
            if (p->dmg < 2) p->dmg = 2;
            p->t = p->t < 90 ? 90 : p->t;
            proj_aux[i] = 0;
            if (g.boss.alive) { tx2 = g.boss.x; ty2 = g.boss.y - 6; }
            else {
                int k; float best = 1e9f;
                tx2 = p->x - p->vx; ty2 = p->y - p->vy;
                for (k = 0; k < MAX_ENEMIES; k++) {
                    if (!g.enemies[k].alive) continue;
                    if (g.enemies[k].state == ENEMY_STATE_SPAWNING) continue;
                    d = distf(p->x, p->y, g.enemies[k].x, g.enemies[k].y);
                    if (d < best) { best = d; tx2 = g.enemies[k].x; ty2 = g.enemies[k].y - 4; }
                }
            }
            d = distf(p->x, p->y, tx2, ty2);
            if (d < 1.0f) d = 1.0f;
            p->vx = (tx2 - p->x) / d * 150.0f;
            p->vy = (ty2 - p->y) / d * 150.0f;
            sfx(SFX_REFLECT);
            burst(p->x, p->y, 0xBFE8FF, 8, 30);
        }
    }
}
static void start_swing(void) {
    end_invisibility();             /* atacar desfaz a capa */
    g.atk_t = 12;
    g.atk_buffer = 0;
    swing_counter++;
    sfx(SFX_SWORD);
    if ((g.powers & POW_LUZ) && g.hp_half >= g.max_hp_half) {
        int i = spawn_proj(4, g.px + DIR_X[g.pdir] * 10.0f,
                           g.py - 6 + DIR_Y[g.pdir] * 10.0f,
                           DIR_X[g.pdir] * 150.0f, DIR_Y[g.pdir] * 150.0f,
                           1, 1 + (g.secret_blade ? 1 : 0), 28);
        if (i >= 0) sfx(SFX_BEAM);
    }
}
static void start_spin(void) {
    end_invisibility();             /* atacar desfaz a capa */
    g.spin_t = 18;
    g.charge_t = 0;
    swing_counter++;
    sfx(SFX_SPIN);
    burst(g.px, g.py - 6, 0xFFE9A8, 12, 42);
    if (g.hp_half >= g.max_hp_half) {
        /* giro ampliado de coracao cheio (+ luz com Lamina) */
        burst(g.px, g.py - 6, 0xFFF6C8, 16,
              (g.powers & POW_LUZ) ? 72.0f : 58.0f);
        if (g.powers & POW_LUZ) sfx(SFX_BEAM);
    }
}
static void switch_item(int dir) {
    int i, cur = g.selected;
    /* trocar item NUNCA ataca nem carrega giro */
    g.atk_buffer = 0;
    g.charge_t = 0;
    charge_blocked = 1;
    for (i = 1; i <= ITEM_COUNT; i++) {
        int cand = ((cur + dir * i) % ITEM_COUNT + ITEM_COUNT) % ITEM_COUNT;
        if (g.has_item[cand]) {
            if (cand != cur) sfx(SFX_CURSOR);
            g.selected = cand;
            return;
        }
    }
    g.selected = -1;
}
static void use_item(const Input *in) {
    if (g.item_cd > 0) return;
    /* usar outro item desfaz a invisibilidade */
    if (g.selected != ITEM_INVIS_CAPE) end_invisibility();
    switch (g.selected) {
    case ITEM_BOOMERANG: {
        int i;
        float ax = 0, ay = 0, inv;
        for (i = 0; i < MAX_PROJ; i++)
            if (g.projs[i].alive && g.projs[i].type == 5 && g.projs[i].friendly)
                return;
        /* 8 direcoes: mira pelo D-pad segurado ao usar o item
         * (diagonais inclusive); sem direcao, a que o heroina encara */
        if (in) {
            if (in->held & BTN_LEFT) ax -= 1;
            if (in->held & BTN_RIGHT) ax += 1;
            if (in->held & BTN_UP) ay -= 1;
            if (in->held & BTN_DOWN) ay += 1;
        }
        if (ax == 0 && ay == 0) {
            ax = (float)DIR_X[g.pdir]; ay = (float)DIR_Y[g.pdir];
        } else if (ax == 0 || ay == 0) {
            g.pdir = ax > 0 ? 3 : ax < 0 ? 2 : ay > 0 ? 0 : 1;
        }
        inv = (ax != 0 && ay != 0) ? 0.7071f : 1.0f;
        ax *= inv; ay *= inv;
        spawn_proj(5, g.px + ax * 7.0f, g.py - 6 + ay * 7.0f,
                   ax * 115.0f, ay * 115.0f, 1, 1, 26);
        g.item_cd = 16;
        sfx(SFX_BOOMERANG);
        break;
    }
    case ITEM_BOW: {
        int type = 1, dmg = 2;
        if (arrow_type == 1 && g.fire_arrows > 0) { type = 10; dmg = 3; }
        else if (arrow_type == 2 && g.ice_arrows > 0) { type = 11; dmg = 1; }
        else if (g.arrows > 0) { type = 1; }
        else if (g.fire_arrows > 0) { type = 10; dmg = 3; }
        else if (g.ice_arrows > 0) { type = 11; dmg = 1; }
        else { sfx(SFX_LOCKED); return; }
        if (type == 10) g.fire_arrows--;
        else if (type == 11) g.ice_arrows--;
        else g.arrows--;
        spawn_proj(type, g.px + DIR_X[g.pdir] * 8.0f,
                   g.py - 6 + DIR_Y[g.pdir] * 8.0f,
                   DIR_X[g.pdir] * 155.0f, DIR_Y[g.pdir] * 155.0f, 1, dmg, 70);
        g.item_cd = 18;
        sfx(SFX_ARROW);
        break;
    }
    case ITEM_BOMB:
        if (g.bombs <= 0) { sfx(SFX_LOCKED); return; }
        g.bombs--;
        spawn_proj(7, g.px + DIR_X[g.pdir] * 9.0f, g.py + DIR_Y[g.pdir] * 9.0f,
                   0, 0, 1, 3, 90);
        g.item_cd = 20;
        sfx(SFX_BOMB);
        break;
    case ITEM_POTION:
        if (g.hp_half >= g.max_hp_half && g.temp_heart_half >= 4) {
            sfx(SFX_LOCKED); return;
        }
        if (g.potions > 0) {
            g.potions--;
            g.hp_half = g.max_hp_half;
        } else if (g.potions_big > 0) {
            /* grande: cura tudo e deixa coracao temporario */
            g.potions_big--;
            g.hp_half = g.max_hp_half;
            g.temp_heart_half = 4;
        } else { sfx(SFX_LOCKED); return; }
        g.has_item[ITEM_POTION] = (g.potions > 0 || g.potions_big > 0);
        g.item_cd = 20;
        sfx(SFX_HEAL);
        burst(g.px, g.py - 8, 0x8FE88F, 14, 28);
        if (!g.has_item[ITEM_POTION]) switch_item(1);
        break;
    case ITEM_HOOK: {
        int i;
        float ax = 0, ay = 0, inv;
        for (i = 0; i < MAX_PROJ; i++)
            if (g.projs[i].alive && g.projs[i].type == 9 && g.projs[i].friendly)
                return;
        if (in) {
            if (in->held & BTN_LEFT) ax -= 1;
            if (in->held & BTN_RIGHT) ax += 1;
            if (in->held & BTN_UP) ay -= 1;
            if (in->held & BTN_DOWN) ay += 1;
        }
        if (ax == 0 && ay == 0) {
            ax = (float)DIR_X[g.pdir]; ay = (float)DIR_Y[g.pdir];
        } else if (ax == 0 || ay == 0) {
            g.pdir = ax > 0 ? 3 : ax < 0 ? 2 : ay > 0 ? 0 : 1;
        }
        inv = (ax != 0 && ay != 0) ? 0.7071f : 1.0f;
        ax *= inv; ay *= inv;
        i = spawn_proj(9, g.px + ax * 7.0f, g.py - 6 + ay * 7.0f,
                       ax * 170.0f, ay * 170.0f, 1, 1, 44);
        if (i >= 0) {
            g.hook_t = 44;
            g.hook_x = g.projs[i].x; g.hook_y = g.projs[i].y;
        }
        g.item_cd = 22;
        sfx(SFX_HOOK);
        break;
    }
    case ITEM_CAPE: {
        float ax = 0, ay = 0, inv;
        if (g.dash_cd > 0 || g.dash_t > 0) { sfx(SFX_LOCKED); return; }
        if (in) {
            if (in->held & BTN_LEFT) ax -= 1;
            if (in->held & BTN_RIGHT) ax += 1;
            if (in->held & BTN_UP) ay -= 1;
            if (in->held & BTN_DOWN) ay += 1;
        }
        if (ax == 0 && ay == 0) {
            ax = (float)DIR_X[g.pdir]; ay = (float)DIR_Y[g.pdir];
        } else if (ax == 0 || ay == 0) {
            g.pdir = ax > 0 ? 3 : ax < 0 ? 2 : ay > 0 ? 0 : 1;
        }
        inv = (ax != 0 && ay != 0) ? 0.7071f : 1.0f;
        g.dash_vx = ax * inv * 195.0f;
        g.dash_vy = ay * inv * 195.0f;
        g.dash_t = 13;                      /* ~42px: atravessa vao marcado */
        g.dash_cd = 48;
        dash_start_x = g.px; dash_start_y = g.py;
        dash_grace = 0;
        if (g.invuln_t < 16) g.invuln_t = 16;
        g.item_cd = 10;
        sfx(SFX_DASH);
        burst(g.px, g.py - 6, 0xE8F4FF, 10, 30);
        break;
    }
    case ITEM_HAMMER: {
        int i, tx, ty, broke = 0;
        float cx = g.px + DIR_X[g.pdir] * 11.0f;
        float cy = g.py - 3 + DIR_Y[g.pdir] * 11.0f;
        g.item_cd = 42;                     /* lento, dano alto */
        sfx(SFX_HAMMER);
        burst(cx, cy, 0xD8C8A8, 12, 34);
        shock.active = 1; shock.dmg_done = 1; shock.dmg = 0;
        shock.x = cx; shock.y = cy + 3; shock.r = 4;
        for (i = 0; i < MAX_ENEMIES; i++) {
            Enemy *e = &g.enemies[i];
            if (e->alive && e->state != ENEMY_STATE_SPAWNING &&
                distf(e->x, e->y - 3, cx, cy) < 17.0f)
                damage_enemy(i, 3, (e->x - g.px) * 3.2f,
                             (e->y - g.py) * 3.2f, SRC_HAMMER);
        }
        if (g.boss.alive && distf(g.boss.x, g.boss.y - 5, cx, cy) < 20.0f)
            damage_boss(3, SRC_HAMMER);
        for (ty = 0; ty < GRID_H; ty++)
            for (tx = 0; tx < GRID_W; tx++) {
                char c = tile_at(tx, ty);
                float ccx = tx * TILE + 5.0f, ccy = PLAY_Y + ty * TILE + 5.0f;
                if (distf(ccx, ccy, cx, cy) > 16.0f) continue;
                if (c == 'R' || c == 'V' ||
                    ((c == 'X' || c == 'P') &&
                     room_def()->puzzle == PZ_HAMMER_STAKE)) {
                    /* 'P' nas Ruinas de Vidro = estaca do martelo */
                    if (!tile_altered(tx, ty)) {
                        altered_tile[ty * GRID_W + tx] = 1;
                        broke = 1;
                        burst(ccx, ccy, 0xB8A888, 18, 42);
                    }
                } else if (c == '*' || c == '!') {
                    hit_tile(tx, ty, SRC_HAMMER);
                }
            }
        if (broke) {
            sfx(SFX_EXPLOSION);
            if (room_def()->puzzle == PZ_HAMMER_STAKE) solve_puzzle(1);
            else show_banner(TX_DOORS_OPEN, 70);
        }
        break;
    }
    case ITEM_LANTERN: {
        int tx, ty;
        lantern_on = !lantern_on;
        g.item_cd = 16;
        sfx(SFX_SWITCH);
        if (lantern_on) {
            g.dark_lit = 1;
            burst(g.px, g.py - 8, 0xFFD94A, 16, 30);
            /* acende braseiros/tochas proximos */
            for (ty = 0; ty < GRID_H; ty++)
                for (tx = 0; tx < GRID_W; tx++)
                    if (tile_at(tx, ty) == '!' &&
                        distf(tx * TILE + 5.0f, PLAY_Y + ty * TILE + 5.0f,
                              g.px, g.py) < 34.0f)
                        hit_tile(tx, ty, SRC_SWORD);
            if (room_def()->puzzle == PZ_LANTERN_DARK &&
                count_char('!') == 0 && !puzzle_done)
                show_banner(TX_LANTERN, 90);
        } else if (!(g.powers & POW_ECLIPSE) && !has_luz_alvorada() &&
                   !puzzle_done &&
                   (room_def()->puzzle == PZ_LANTERN_DARK ||
                    room_def()->puzzle == PZ_DARK_SWITCH)) {
            g.dark_lit = 0;
        }
        break;
    }
    case ITEM_ICE_BOOTS:
        /* passiva ao possuir: usar so confirma (sem escorregar) */
        g.item_cd = 12;
        sfx(SFX_SWITCH);
        show_banner(TX_ICE_BOOTS, 80);
        burst(g.px, g.py - 2, 0xBFE8FF, 8, 22);
        break;
    case ITEM_INVIS_CAPE:
        if (g.invis_t > 0) {            /* usar de novo: cancela */
            end_invisibility();
            g.item_cd = 16;
            sfx(SFX_SWITCH);
            break;
        }
        if (g.invis_cd > 0) { sfx(SFX_LOCKED); return; }
        g.invis_t = INVIS_FRAMES;
        boss_seen_x = g.px; boss_seen_y = g.py;  /* onde sumiu */
        g.item_cd = 20;
        sfx(SFX_TELEPORT);
        burst(g.px, g.py - 6, 0xBFE8FF, 16, 30);
        /* chefe perde o heroina de vista: pausa confuso por instantes
         * e depois mira no ultimo ponto onde viu (boss_seen) */
        if (g.boss.alive && g.boss.stun_t <= 0)
            boss_confuse_t = 90;
        break;
    default:
        sfx(SFX_CANCEL);
        break;
    }
}
static void boomerang_return(int i) {
    proj_aux[i] = 1;
    g.projs[i].returning = 1;
}
/* cristal/tocha/alvo perto do bumerangue (inclusive raspando na
 * diagonal): aciona uma vez por arremesso e ele volta. */
static int boomerang_tile_check(int i) {
    Proj *p = &g.projs[i];
    int ctx = (int)floor((double)(p->x / TILE));
    int cty = (int)floor((double)((p->y - PLAY_Y) / TILE));
    int dx, dy;
    for (dy = -1; dy <= 1; dy++)
        for (dx = -1; dx <= 1; dx++) {
            int tx = ctx + dx, ty = cty + dy, slot;
            char c;
            if (tx < 0 || tx >= GRID_W || ty < 0 || ty >= GRID_H) continue;
            c = tile_at(tx, ty);
            if (c != '*' && c != '!' && c != 'A') continue;
            if (distf(p->x, p->y, tx * TILE + 5.0f,
                      PLAY_Y + ty * TILE + 5.0f) > 7.5f)
                continue;
            slot = ty * GRID_W + tx;
            if (proj_tile_mask[i][slot >> 5] & (1u << (slot & 31)))
                continue;
            proj_tile_mask[i][slot >> 5] |= 1u << (slot & 31);
            hit_tile(tx, ty, SRC_BOOMERANG);
            boomerang_return(i);
            return 1;
        }
    return 0;
}
static void update_projs(void) {
    int i, k;
    for (i = 0; i < MAX_PROJ; i++) {
        Proj *p = &g.projs[i];
        int tx, ty;
        if (!p->alive) continue;
        if (p->type == 7) {                     /* bomba plantada */
            p->t--;
            if (p->t % 15 == 0) burst(p->x, p->y - 5, 0xFFD94A, 2, 14);
            if (p->t <= 0) { p->alive = 0; explode_bomb(p->x, p->y); }
            continue;
        }
        if (p->type == 12 && !p->friendly) {    /* ancora da Ondina */
            if (proj_aux[i] == 0) {             /* ida ate o ponto marcado */
                float d = distf(p->x, p->y, anchor_tx, anchor_ty);
                if (d < 7.0f || --p->t <= 0) {
                    proj_aux[i] = 1; p->t = 26; p->vx = p->vy = 0;
                    burst(p->x, p->y, 0x9FE8FF, 10, 30);
                    sfx(SFX_SPLASH);
                }
            } else if (proj_aux[i] == 1) {      /* presa, depois volta */
                if (--p->t <= 0) proj_aux[i] = 2;
            } else {                            /* volta pela corrente */
                float d = distf(p->x, p->y, g.boss.x, g.boss.y - 7);
                if (!g.boss.alive || d < 10.0f) { p->alive = 0; continue; }
                p->vx = (g.boss.x - p->x) / d * 165.0f;
                p->vy = (g.boss.y - 7 - p->y) / d * 165.0f;
            }
            p->x += p->vx * DT;
            p->y += p->vy * DT;
            if (distf(p->x, p->y, g.px, g.py - 5) < 9.0f) {
                float fx = p->x - p->vx * 0.1f, fy = p->y - p->vy * 0.1f;
                hurt_player(p->dmg, fx, fy);
                if (proj_aux[i] == 0) { proj_aux[i] = 1; p->t = 14; p->vx = p->vy = 0; }
            }
            continue;
        }
        if (p->type == 5 && p->friendly) {      /* bumerangue */
            if (proj_aux[i] == 0) {
                p->t--;
                if (p->t <= 0) boomerang_return(i);
            } else {
                float d = distf(p->x, p->y, g.px, g.py - 5);
                if (d < 8.0f) {
                    int j;
                    p->alive = 0;
                    /* entrega o que ele estava trazendo */
                    for (j = 0; j < MAX_PICKUPS; j++)
                        if (pickup_carried_by[j] == i && g.pickups[j].alive) {
                            g.pickups[j].x = g.px;
                            g.pickups[j].y = g.py - 3;
                        }
                    continue;
                }
                p->vx = (g.px - p->x) / d * 135.0f;
                p->vy = (g.py - 5 - p->y) / d * 135.0f;
            }
        } else {
            p->t--;
            if (p->t <= 0) { p->alive = 0; continue; }
        }
        if (p->type == 2 && !p->friendly && proj_aux[i] != 2 &&
            g.invis_t <= 0) {
            /* orbe teleguiado leve */
            float d = distf(p->x, p->y, g.px, g.py - 5);
            if (d > 4.0f) {
                p->vx += (g.px - p->x) / d * 55.0f * DT;
                p->vy += (g.py - 5 - p->y) / d * 55.0f * DT;
                d = (float)sqrt((double)(p->vx * p->vx + p->vy * p->vy));
                if (d > 62.0f) { p->vx *= 62.0f / d; p->vy *= 62.0f / d; }
            }
        }
        p->x += p->vx * DT;
        p->y += p->vy * DT;
        if (proj_aux[i] == 2) {                 /* caindo do ceu */
            if (p->y >= proj_target_y[i]) {
                p->alive = 0;
                burst(p->x, p->y, 0xC8B898, 10, 34);
                sfx(SFX_HIT);
                if (distf(p->x, p->y, g.px, g.py) < 12.0f)
                    hurt_player(p->dmg, p->x, p->y - 10);
            }
            continue;
        }
        if (p->x < 2 || p->x > LW - 2 || p->y < PLAY_Y + 2 || p->y > PLAY_Y + PLAY_H - 2) {
            if (p->type == 5 && p->friendly) boomerang_return(i);
            else if (p->type == 9 && p->friendly) {
                /* gancho prende na borda (ex.: abertura da porta) */
                hook_pull_x = clampf(p->x, 12, LW - 12);
                hook_pull_y = clampf(p->y + 5.0f, PLAY_Y + 12,
                                     PLAY_Y + PLAY_H - 8);
                hook_pull_t = 42;
                p->alive = 0;
                sfx(SFX_HOOK);
            } else p->alive = 0;
            continue;
        }
        if (p->type == 11 && p->friendly &&
            tile_at_px(p->x, p->y) == '~') {
            /* flecha de gelo congela a agua: vira chao da sala */
            int ftx = (int)floor((double)(p->x / TILE));
            int fty = (int)floor((double)((p->y - PLAY_Y) / TILE));
            if (ftx >= 0 && ftx < GRID_W && fty >= 0 && fty < GRID_H)
                altered_tile[fty * GRID_W + ftx] = 1;
            burst(p->x, p->y, 0xBFE8FF, 12, 30);
            sfx(SFX_GLASS);
            p->alive = 0;
            continue;
        }
        if (p->type == 9 && p->friendly) {      /* gancho de corrente */
            int j, latched = 0;
            g.hook_x = p->x; g.hook_y = p->y;
            if (g.hook_t > 0) g.hook_t--;
            for (j = 0; j < MAX_PICKUPS && !latched; j++) {
                if (!g.pickups[j].alive) continue;
                if (distf(p->x, p->y, g.pickups[j].x, g.pickups[j].y) < 9.0f) {
                    g.pickups[j].x = g.px; g.pickups[j].y = g.py - 3;
                    latched = 1;
                }
            }
            for (j = 0; j < MAX_ENEMIES && !latched; j++) {
                Enemy *e = &g.enemies[j];
                if (!e->alive) continue;
                if (e->state == ENEMY_STATE_SPAWNING) continue;
                if (e->type == EN_FANTASMA && e->state == 2) continue;
                if (e->type == EN_LEEVER && e->state != 2) continue;
                if (distf(p->x, p->y, e->x, e->y - 3) < 9.0f) {
                    if (e->type == EN_BAT || e->type == EN_SLIME ||
                        e->type == EN_MINI_SLIME || e->type == EN_OCTOROK ||
                        e->type == EN_SAPO || e->type == EN_FANTASMA) {
                        /* inimigo leve: puxa p/ perto do heroina, tonto */
                        float d = distf(e->x, e->y, g.px, g.py);
                        if (d > 1.0f) {
                            float nx = g.px + (e->x - g.px) / d * 15.0f;
                            float ny = g.py + (e->y - g.py) / d * 15.0f;
                            if (enemy_can_stand(e, nx, ny)) { e->x = nx; e->y = ny; }
                        }
                        e->stun_t = 90;
                        sfx(SFX_STUN);
                    } else {
                        /* pesado: heroina vai ate ele */
                        hook_pull_x = e->x; hook_pull_y = e->y;
                        hook_pull_t = 42;
                    }
                    latched = 1;
                }
            }
            if (!latched && g.boss.alive &&
                distf(p->x, p->y, g.boss.x, g.boss.y - 5) < 13.0f) {
                hook_pull_x = g.boss.x; hook_pull_y = g.boss.y;
                hook_pull_t = 42;
                latched = 1;
            }
            if (!latched && proj_solid_at(p->x, p->y, &tx, &ty)) {
                char c = tile_at(tx, ty);
                if (c == '*' || c == '!' || c == 'A')
                    hit_tile(tx, ty, SRC_HOOK);
                /* poste/parede/pilar: puxa o heroina ate perto do alvo */
                hook_pull_x = p->x; hook_pull_y = p->y + 5.0f;
                hook_pull_t = 42;
                latched = 1;
                sfx(SFX_HOOK);
                burst(p->x, p->y, 0xFFE28A, 8, 26);
            }
            if (latched || p->t <= 0) {
                p->alive = 0;
                if (!latched) g.hook_t = 0;
                continue;
            }
            continue;
        }
        if (p->type == 5 && p->friendly) {
            int j;
            /* pega itens no caminho (ida ou volta, qualquer direcao) */
            for (j = 0; j < MAX_PICKUPS; j++) {
                if (!g.pickups[j].alive || pickup_carried_by[j] >= 0) continue;
                if (distf(p->x, p->y, g.pickups[j].x, g.pickups[j].y) < 8.0f) {
                    pickup_carried_by[j] = i;
                    g.pickups[j].carried = 1;
                    boomerang_return(i);
                }
            }
            if (boomerang_tile_check(i)) continue;
        }
        if (p->type == 10 && p->friendly && tile_at_px(p->x, p->y) == 'I') {
            /* flecha de fogo derrete o gelo da sala */
            int ftx = (int)floor((double)(p->x / TILE));
            int fty = (int)floor((double)((p->y - PLAY_Y) / TILE));
            if (ftx >= 0 && ftx < GRID_W && fty >= 0 && fty < GRID_H)
                altered_tile[fty * GRID_W + ftx] = 1;
            burst(p->x, p->y, 0xFF9A3C, 10, 28);
            p->alive = 0;
            continue;
        }
        if (proj_solid_at(p->x, p->y, &tx, &ty)) {
            char c = tile_at(tx, ty);
            if (c == '*' || c == '!' || c == 'A') {
                int src = p->type == 5 ? SRC_BOOMERANG :
                          (p->type == 1 || p->type == 10 || p->type == 11)
                              ? SRC_ARROW :
                          p->type == 4 ? SRC_BEAM : SRC_SWORD;
                if (p->friendly && p->type != 5) hit_tile(tx, ty, src);
                if (p->type == 10 && c == '!') sfx(SFX_EXPLOSION);
            }
            if (p->type == 5 && p->friendly) boomerang_return(i);
            else {
                p->alive = 0;
                burst(p->x, p->y, 0xD8D8D8, 4, 20);
            }
            continue;
        }
        if (p->friendly) {
            int consumed = 0;
            for (k = 0; k < MAX_ENEMIES && !consumed; k++) {
                Enemy *e = &g.enemies[k];
                if (!e->alive) continue;
                if (e->state == ENEMY_STATE_SPAWNING) continue;
                if (e->type == EN_FANTASMA && e->state == 2) continue;
                if (e->type == EN_LEEVER && e->state == 0) continue;
                /* bumerangue: leever so fora da terra; um acerto por
                 * alvo por arremesso (sem isso ele feria todo frame
                 * e o inimigo morria antes de ficar tonto) */
                if (p->type == 5 && e->type == EN_LEEVER && e->state != 2)
                    continue;
                if (p->type == 5 && (proj_hit_mask[i] & (1u << k))) continue;
                if (distf(p->x, p->y, e->x, e->y - 3) < 8.0f) {
                    int src = p->reflected ? SRC_REFLECTED :
                              p->type == 5 ? SRC_BOOMERANG :
                              (p->type == 1 || p->type == 10 || p->type == 11)
                                  ? SRC_ARROW : SRC_BEAM;
                    if (p->type == 5) proj_hit_mask[i] |= 1u << k;
                    damage_enemy(k, p->dmg, p->vx * 0.35f, p->vy * 0.35f, src);
                    if (p->type == 11 && e->alive) {
                        e->stun_t = 200;    /* congelado */
                        burst(e->x, e->y - 5, 0xBFE8FF, 12, 30);
                        sfx(SFX_GLASS);
                    }
                    if (p->type == 10 && e->alive)
                        burst(e->x, e->y - 5, 0xFF9A3C, 12, 34);
                    if (p->type == 5) boomerang_return(i);
                    else { p->alive = 0; consumed = 1; }
                }
            }
            if (!consumed && g.boss.alive &&
                !(p->type == 5 && (proj_hit_mask[i] & (1u << 18))) &&
                distf(p->x, p->y, g.boss.x, g.boss.y - 5) < 12.0f) {
                if (g.boss.boss == BOSS_ESPELHO && p->type == 1 && !p->reflected &&
                    g.boss.state != 3) {
                    /* Espelho reflete flechas de volta */
                    p->friendly = 0; p->reflected = 0;
                    p->vx = -p->vx * 0.8f; p->vy = -p->vy * 0.8f;
                    if (fabsf(p->vx) + fabsf(p->vy) < 40.0f) {
                        float d = distf(p->x, p->y, g.px, g.py - 5);
                        if (d < 1) d = 1;
                        p->vx = (g.px - p->x) / d * 120.0f;
                        p->vy = (g.py - 5 - p->y) / d * 120.0f;
                    }
                    p->t = 80;
                    sfx(SFX_REFLECT);
                } else {
                    int src = p->reflected ? SRC_REFLECTED :
                              p->type == 5 ? SRC_BOOMERANG :
                              (p->type == 1 || p->type == 10 || p->type == 11)
                                  ? SRC_ARROW : SRC_BEAM;
                    if (p->type == 5) proj_hit_mask[i] |= 1u << 18;
                    damage_boss(p->dmg, src);
                    if (p->type == 5) boomerang_return(i);
                    else p->alive = 0;
                }
            }
        } else {
            if (g.roll_t > 0) continue;     /* rolando: tiro passa */
            if (distf(p->x, p->y, g.px, g.py - 5) < 8.0f) {
                /* Escudo passivo (v12): sem apertar nada, bloqueia
                 * projetil que vem de frente (inclusive de chefe).
                 * Nao protege lados/costas, qualquer que seja o nivel
                 * do escudo. Defesa ativa (L/R segurado) abre o arco
                 * para frente+laterais; so defendendo o espelhado
                 * reflete (inclusive lateral). */
                float sp = (float)sqrt((double)(p->vx * p->vx + p->vy * p->vy));
                float dot = 0;
                if (sp > 1.0f)
                    dot = DIR_X[g.pdir] * (-p->vx / sp) + DIR_Y[g.pdir] * (-p->vy / sp);
                if (dot > 0.5f || (g.defending && dot > -0.2f)) {
                    if (g.defending && g.shield_level >= 2 && p->type != 3) {
                        /* escudo espelhado: bloqueando, reflete */
                        float tx2, ty2, d2;
                        p->friendly = 1; p->reflected = 1;
                        if (p->dmg < 2) p->dmg = 2;
                        p->t = 90;
                        if (g.boss.alive) { tx2 = g.boss.x; ty2 = g.boss.y - 6; }
                        else { tx2 = p->x - p->vx; ty2 = p->y - p->vy; }
                        d2 = distf(p->x, p->y, tx2, ty2);
                        if (d2 < 1.0f) d2 = 1.0f;
                        p->vx = (tx2 - p->x) / d2 * 150.0f;
                        p->vy = (ty2 - p->y) / d2 * 150.0f;
                        sfx(SFX_REFLECT);
                        burst(p->x, p->y, 0xBFE8FF, 10, 32);
                    } else {
                        p->alive = 0;
                        sfx(SFX_SHIELD);
                        burst(p->x, p->y, 0xFFE9A8, 7, 28);
                    }
                } else {
                    int dmg = p->dmg;
                    float fx = p->x - p->vx * 0.1f, fy = p->y - p->vy * 0.1f;
                    p->alive = 0;
                    if (p->type == 3) {         /* agua/bolha lentifica */
                        slow_t = dmg <= 1 ? 240 : 150;
                        sfx(SFX_SPLASH);
                    }
                    hurt_player(dmg, fx, fy);
                }
            }
        }
    }
    /* onda de choque (salto de chefe) */
    if (shock.active) {
        shock.r += 58.0f * DT;
        burst(shock.x + shock.r, shock.y, 0xD8C8A8, 1, 10);
        burst(shock.x - shock.r, shock.y, 0xD8C8A8, 1, 10);
        if (!shock.dmg_done) {
            float d = distf(g.px, g.py, shock.x, shock.y);
            if (fabsf(d - shock.r) < 6.0f) {
                shock.dmg_done = 1;
                hurt_player(shock.dmg > 0 ? shock.dmg : 2, shock.x, shock.y);
            }
        }
        if (shock.r > 52.0f) shock.active = 0;
    }
}

/* ------------------------------------------------------- blocos */
static void update_blocks(void) {
    int i;
    for (i = 0; i < g.n_blocks; i++) {
        Block *b = &g.blocks[i];
        float nx, ny;
        if (block_vx[i] == 0 && block_vy[i] == 0) continue;
        nx = b->x + block_vx[i] * DT;
        ny = b->y + block_vy[i] * DT;
        /* para sobre o botao se alinhar com ele */
        if (tile_at_px(nx, ny) == 'O' &&
            fabsf(nx - ((int)(nx / TILE) * TILE + 5.0f)) < 3.0f &&
            fabsf(ny - (PLAY_Y + (int)((ny - PLAY_Y) / TILE) * TILE + 5.0f)) < 3.0f) {
            b->x = (int)(nx / TILE) * TILE + 5.0f;
            b->y = PLAY_Y + (int)((ny - PLAY_Y) / TILE) * TILE + 5.0f;
            block_vx[i] = block_vy[i] = 0;
            sfx(SFX_SWITCH);
            check_block_buttons();
            continue;
        }
        if (can_block_stand(nx, ny, i)) {
            b->x = nx; b->y = ny;
            if (tile_at_px(b->x, b->y) != 'I' &&
                room_def()->puzzle != PZ_ICE_BLOCK) {
                block_vx[i] *= 0.8f; block_vy[i] *= 0.8f;
                if (fabsf(block_vx[i]) + fabsf(block_vy[i]) < 4.0f)
                    block_vx[i] = block_vy[i] = 0;
            }
        } else {
            block_vx[i] = block_vy[i] = 0;
            sfx(SFX_PUSH);
        }
        check_block_buttons();
    }
    /* v14: checa sempre (linha de base ao entrar + mudanca de progresso) */
    check_block_buttons();
}
/* empurrar: retorna 1 se o bloco se moveu (heroina pode avancar) */
static int try_push_block(int idx, int dir) {
    Block *b = &g.blocks[idx];
    float step = 30.0f * DT;
    float nx = b->x + DIR_X[dir] * step;
    float ny = b->y + DIR_Y[dir] * step;
    /* auto-alinhamento generoso do heroina ao centro do bloco */
    if (dir == 2 || dir == 3) {
        float dy = b->y - g.py;
        if (fabsf(dy) > 0.5f && fabsf(dy) < 7.0f) {
            float ay = g.py + clampf(dy, -3.0f, 3.0f);
            if (can_stand_player(g.px, ay) || block_overlap(g.px, ay, idx) == 0)
                g.py = ay;
        }
    } else {
        float dx = b->x - g.px;
        if (fabsf(dx) > 0.5f && fabsf(dx) < 7.0f) {
            float ax = g.px + clampf(dx, -3.0f, 3.0f);
            if (!box_collides(ax, g.py, 4.0f, 3.0f, 1)) g.px = ax;
        }
    }
    if (!can_block_stand(nx, ny, idx)) return 0;
    b->x = nx; b->y = ny;
    if (g.frame - last_push_frame > 18) {
        last_push_frame = g.frame;
        sfx(SFX_PUSH);
    }
    if (tile_at_px(b->x, b->y) == 'I' || room_def()->puzzle == PZ_ICE_BLOCK) {
        block_vx[idx] = DIR_X[dir] * 72.0f;    /* desliza no gelo */
        block_vy[idx] = DIR_Y[dir] * 72.0f;
    }
    check_block_buttons();
    return 1;
}

/* ------------------------------------------------------- inimigos */
static int enemy_can_stand(Enemy *e, float x, float y) {
    if (e->type == EN_BAT || e->type == EN_FANTASMA || e->type == EN_VAGALUME)
        return x > 6 && x < LW - 6 && y > PLAY_Y + 6 &&
               y < PLAY_Y + PLAY_H - 4;
    if (e->type == EN_LEEVER && e->state == 0)
        return x > 8 && x < LW - 8 && y > PLAY_Y + 8 && y < PLAY_Y + PLAY_H - 6;
    return !box_collides(x, y, 3.5f, 3.0f, 0);
}
static void move_enemy(int idx, float vx, float vy) {
    Enemy *e = &g.enemies[idx];
    if (g.twilight) { vx *= 1.25f; vy *= 1.25f; }
    float nx = e->x + (vx + en_kx[idx]) * DT;
    float ny = e->y + (vy + en_ky[idx]) * DT;
    if (enemy_can_stand(e, nx, e->y)) e->x = nx;
    if (enemy_can_stand(e, e->x, ny)) e->y = ny;
    en_kx[idx] *= 0.82f; en_ky[idx] *= 0.82f;
    if (fabsf(vx) > fabsf(vy)) e->dir = vx > 0 ? 3 : 2;
    else if (vy != 0) e->dir = vy > 0 ? 0 : 1;
    e->vx = vx; e->vy = vy;
}
static void enemy_shoot(Enemy *e, int type, float speed, int dmg) {
    float d = distf(e->x, e->y - 4, g.px, g.py - 5);
    if (d < 1.0f) d = 1.0f;
    spawn_proj(type, e->x, e->y - 5,
               (g.px - e->x) / d * speed, (g.py - 5 - (e->y - 4)) / d * speed,
               0, dmg, 160);
}
static void update_enemies(void) {
    int i, j;
    for (i = 0; i < MAX_ENEMIES; i++) {
        Enemy *e = &g.enemies[i];
        float dx, dy, d, vx = 0, vy = 0;
        if (!e->alive) continue;
        if (e->hurt_t > 0) e->hurt_t--;
        if (e->state == ENEMY_STATE_SPAWNING) {
            /* surgindo (wave/invocado): invisivel, parado, inofensivo;
             * so a poeira avisa. Ao aparecer, graca de contato nova. */
            e->vx = e->vy = 0;
            if (e->t % 6 == 0) burst(e->x, e->y - 2, 0xC8B898, 2, 14);
            if (--e->t <= 0) {
                e->state = 0;
                e->spawn_grace = 45;
                e->t = copy_enemy[i] ? en_aux[i] :
                       e->type == EN_LEEVER ? 70 :
                       (e->type == EN_SLIME || e->type == EN_MINI_SLIME) ? 30 :
                       e->type == EN_MAGE ? 200 :
                       e->type == EN_SAPO ? 55 :
                       e->type == EN_FANTASMA ? 150 : 0;
                en_seen_x[i] = e->x; en_seen_y[i] = e->y; en_seen_t[i] = 0;
                burst(e->x, e->y - 2, 0xC8B898, 10, 26);
            }
            continue;
        }
        if (e->spawn_grace > 0) e->spawn_grace--;
        dx = g.px - e->x; dy = g.py - e->y;
        d = (float)sqrt((double)(dx * dx + dy * dy));
        if (d < 0.1f) d = 0.1f;
        if (e->stun_t > 0) {
            /* tonto: nao anda/ataca/da contato, mas continua
             * vulneravel (espada/giro/flecha) e reage com recuo */
            e->stun_t--;
            e->vx = e->vy = 0;
            if (en_kx[i] != 0 || en_ky[i] != 0) move_enemy(i, 0, 0);
            if (e->type == EN_BAT && e->stun_t > BOOMERANG_STUN_FRAMES - 30) {
                /* morcego para e cai de leve no comeco da tontura */
                e->y = clampf(e->y + 14.0f * DT, PLAY_Y + 8,
                              PLAY_Y + PLAY_H - 6);
            }
            continue;
        }
        if (g.invis_t > 0) {
            /* Capa da Invisibilidade: perde o alvo — nao persegue,
             * nao atira, nao teleporta atras; vagueia de volta p/
             * casa. Projetil ja lancado segue (update_projs), e o
             * contato fisico continua valendo abaixo. */
            float hx = e->home_x - e->x, hy = e->home_y - e->y;
            float hd = (float)sqrt((double)(hx * hx + hy * hy));
            if (copy_enemy[i]) {
                e->t--;
                if (e->t <= 0) { e->alive = 0; copy_enemy[i] = 0; burst(e->x, e->y, 0xBFE8FF, 10, 30); continue; }
            }
            if (e->type == EN_SPIDER && (e->state == 1 || e->state == 2)) {
                e->state = 3; e->t = 40;    /* bote cancelado */
            }
            /* novos perdem o alvo: cancelam telegrafos e voltam p/ casa */
            if (e->type == EN_PORCO_ESPINHO && e->state != 0) {
                e->state = 0; en_cd[i] = 120;
            }
            if (e->type == EN_SAPO && e->state != 2) {
                e->state = 0; e->t = 70;
            }
            if (e->type == EN_CARANGUEJO && e->state != 0) {
                e->state = 0; en_cd[i] = 120;
            }
            if (e->type == EN_FANTASMA && e->state == 2) {
                e->x = e->home_x; e->y = e->home_y;
                e->state = 3; e->t = 30;
            } else if (e->type == EN_FANTASMA && e->state == 1) {
                e->state = 0; e->t = 150;
            }
            if (e->type == EN_SAPO && e->state == 2) {
                e->t--;                     /* termina o pulo atual */
                move_enemy(i, e->vx, e->vy);
                if (e->t <= 0) { e->state = 0; e->t = 70; }
            } else if ((e->type == EN_SLIME || e->type == EN_MINI_SLIME) &&
                e->state == 1) {
                e->t--;                     /* termina o pulo atual */
                move_enemy(i, e->vx, e->vy);
                if (e->t <= 0) { e->state = 0; e->t = 40; }
            } else if (e->type == EN_LEEVER && e->state == 0) {
                move_enemy(i, 0, 0);        /* enterrado: fica */
            } else if (hd > 14.0f) {
                float sp = e->type == EN_BAT ? 16.0f : 11.0f;
                move_enemy(i, hx / hd * sp, hy / hd * sp);
            } else {
                float a = g.frame * 0.03f + en_aux[i];
                move_enemy(i, (float)cos((double)a) * 9.0f,
                              (float)sin((double)a) * 9.0f);
            }
        } else if (copy_enemy[i]) {
            /* copia do Espelho: investe no heroina */
            e->t--;
            if (e->t <= 0) { e->alive = 0; copy_enemy[i] = 0; burst(e->x, e->y, 0xBFE8FF, 10, 30); continue; }
            vx = dx / d * 82.0f; vy = dy / d * 82.0f;
            move_enemy(i, vx, vy);
        } else switch (e->type) {
        case EN_OCTOROK:
            if (d > 68) { vx = dx / d * 24; vy = dy / d * 24; }
            else if (d < 42) { vx = -dx / d * 24; vy = -dy / d * 24; }
            else { vx = -dy / d * 12; vy = dx / d * 12; }
            if (--en_cd[i] <= 0 && d < 100) {
                en_cd[i] = 150 + rng_range(50);
                enemy_shoot(e, 0, 72, 2);
                sfx(SFX_ARROW);
            }
            move_enemy(i, vx, vy);
            break;
        case EN_LEEVER:
            e->t--;
            if (e->state == 0) {                /* enterrado: persegue */
                vx = dx / d * 34; vy = dy / d * 34;
                if (e->t <= 0 && d < 46) { e->state = 1; e->t = 26; }
                else if (e->t <= 0) e->t = 40;
            } else if (e->state == 1) {         /* emergindo */
                if (e->t <= 0) { e->state = 2; e->t = 130; }
            } else {                            /* superficie */
                vx = dx / d * 27; vy = dy / d * 27;
                if (e->t <= 0) { e->state = 0; e->t = 95; }
            }
            move_enemy(i, vx, vy);
            break;
        case EN_BAT: {
            float wob = (float)sin((double)(g.frame * 0.11f + en_aux[i]));
            vx = dx / d * 30 + (-dy / d) * wob * 34;
            vy = dy / d * 30 + (dx / d) * wob * 34;
            move_enemy(i, vx, vy);
            break;
        }
        case EN_ARCHER:
            if (d < 55) { vx = -dx / d * 30; vy = -dy / d * 30; }
            else if (d > 88) { vx = dx / d * 22; vy = dy / d * 22; }
            else { vx = -dy / d * 14; vy = dx / d * 14; }
            if (--en_cd[i] <= 0 && d < 115) {
                en_cd[i] = 175 + rng_range(45);
                enemy_shoot(e, 1, 118, 2);
                sfx(SFX_ARROW);
            }
            move_enemy(i, vx, vy);
            break;
        case EN_SLIME: case EN_MINI_SLIME: {
            float hop = e->type == EN_SLIME ? 46.0f : 56.0f;
            e->t--;
            if (e->state == 0) {
                if (e->t <= 0) {
                    e->state = 1; e->t = 26;
                    en_aux[i] = (int)(dx / d * 1000);
                    e->vx = dx / d * hop; e->vy = dy / d * hop;
                }
                move_enemy(i, 0, 0);
            } else {
                move_enemy(i, e->vx, e->vy);
                if (e->t <= 0) { e->state = 0; e->t = 34 + rng_range(24); }
            }
            break;
        }
        case EN_SPIDER: {
            /* justa (v13): espreita devagar mirando onde o heroina
             * estava (reacao com atraso de ~20 frames, sem
             * perseguicao perfeita), PARA e telegrafa antes do
             * bote, bota em linha reta (da p/ desviar) e pausa
             * depois. state: 0 espreita 1 telegrafo 2 bote 3 pausa. */
            float sx2, sy2, sd;
            if (e->state == 0 && --en_seen_t[i] <= 0) {
                en_seen_x[i] = g.px; en_seen_y[i] = g.py;
                en_seen_t[i] = 20;
            }
            sx2 = en_seen_x[i] - e->x; sy2 = en_seen_y[i] - e->y;
            sd = (float)sqrt((double)(sx2 * sx2 + sy2 * sy2));
            if (sd < 0.1f) sd = 0.1f;
            if (e->state == 1) {            /* telegrafo: parada */
                move_enemy(i, 0, 0);
                if (--e->t <= 0) {
                    e->state = 2; e->t = 16;
                    e->vx = sx2 / sd * 78.0f;
                    e->vy = sy2 / sd * 78.0f;
                }
            } else if (e->state == 2) {     /* bote em linha reta */
                move_enemy(i, e->vx, e->vy);
                if (--e->t <= 0) { e->state = 3; e->t = 50; en_cd[i] = 150; }
            } else if (e->state == 3) {     /* pausa pos-bote */
                float hx = e->home_x - e->x, hy = e->home_y - e->y;
                float hd = (float)sqrt((double)(hx * hx + hy * hy));
                if (hd > 6.0f) move_enemy(i, hx / hd * 8.0f, hy / hd * 8.0f);
                else move_enemy(i, 0, 0);
                if (--e->t <= 0) e->state = 0;
            } else {                        /* espreitando devagar */
                float zig = (float)sin((double)(g.frame * 0.12f + en_aux[i]));
                vx = sx2 / sd * 20.0f + (-sy2 / sd) * zig * 10.0f;
                vy = sy2 / sd * 20.0f + (sx2 / sd) * zig * 10.0f;
                if (sd < 16.0f) { vx *= 0.4f; vy *= 0.4f; }
                move_enemy(i, vx, vy);
                if (--en_cd[i] <= 0 && d < 46.0f) {
                    e->state = 1; e->t = 28;    /* aviso antes do bote */
                    en_seen_x[i] = g.px; en_seen_y[i] = g.py;
                }
            }
            break;
        }
        case EN_MAGE:
            if (d < 48) { vx = -dx / d * 24; vy = -dy / d * 24; }
            else if (d > 82) { vx = dx / d * 20; vy = dy / d * 20; }
            e->t--;
            if (e->t <= 0) {                    /* teleporta em anel */
                float a = rng_float() * 6.28318f;
                float nx = clampf(g.px + (float)cos((double)a) * 58.0f, 14, LW - 14);
                float ny = clampf(g.py + (float)sin((double)a) * 42.0f,
                                  PLAY_Y + 14, PLAY_Y + PLAY_H - 10);
                burst(e->x, e->y - 5, 0xC89FE8, 10, 28);
                if (!box_collides(nx, ny, 3.5f, 3.0f, 0) &&
                    distf(nx, ny, g.px, g.py) > 30.0f) {
                    e->x = nx; e->y = ny;
                }
                burst(e->x, e->y - 5, 0xC89FE8, 10, 28);
                sfx(SFX_TELEPORT);
                e->t = 230 + rng_range(70);
                en_cd[i] = 36;
            }
            if (--en_cd[i] <= 0 && d < 110) {
                en_cd[i] = 205 + rng_range(50);
                enemy_shoot(e, 2, 52, 2);
                sfx(SFX_BEAM);
            }
            move_enemy(i, vx, vy);
            break;
        case EN_PORCO_ESPINHO: {
            /* anda mantendo distancia, atira espinhos em leque e se
             * enrola (invulneravel) quando Sofia chega perto ou apos
             * atirar; desenrolando fica vulneravel e parado. */
            if (e->state == 1) {            /* telegrafo de enrolar */
                move_enemy(i, 0, 0);
                if (g.frame % 5 == 0)
                    burst(e->x, e->y - 4, 0xD8C8A8, 1, 12);
                if (--e->t <= 0) {
                    e->state = 2;
                    e->t = g.twilight ? 170 : 145;
                    en_seen_x[i] = g.px; en_seen_y[i] = g.py;
                    sfx(SFX_ROLL);
                }
            } else if (e->state == 2) {     /* enrolado: rola devagar */
                float sx2 = en_seen_x[i] - e->x, sy2 = en_seen_y[i] - e->y;
                float sd = (float)sqrt((double)(sx2 * sx2 + sy2 * sy2));
                if (sd > 10.0f)
                    move_enemy(i, sx2 / sd * (g.twilight ? 42.0f : 34.0f),
                               sy2 / sd * (g.twilight ? 42.0f : 34.0f));
                else move_enemy(i, 0, 0);
                if (--e->t <= 0) { e->state = 3; e->t = 48; }
            } else if (e->state == 3) {     /* desenrolando: janela */
                move_enemy(i, 0, 0);
                if (--e->t <= 0) {
                    e->state = 0;
                    en_cd[i] = g.twilight ? 80 : 110;
                    en_aux[i] = 0;
                }
            } else {
                if (d > 72) { vx = dx / d * 21; vy = dy / d * 21; }
                else if (d < 44) { vx = -dx / d * 23; vy = -dy / d * 23; }
                else { vx = -dy / d * 13; vy = dx / d * 13; }
                if (en_cd[i] < 24) { vx = vy = 0; }  /* mira: telegrafo */
                if (--en_cd[i] <= 0 && d < 105) {
                    float a = (float)atan2((double)(g.py - 5 - (e->y - 5)),
                                           (double)(g.px - e->x));
                    int k, nsp = g.twilight ? 5 : 3;
                    for (k = 0; k < nsp; k++) {
                        float off = (k - (nsp - 1) * 0.5f) * 0.30f;
                        spawn_proj(6, e->x, e->y - 5,
                                   (float)cos((double)(a + off)) * 86.0f,
                                   (float)sin((double)(a + off)) * 86.0f,
                                   0, 2, 150);
                    }
                    sfx(SFX_ARROW);
                    en_cd[i] = g.twilight ? 125 : 165;
                    en_aux[i]++;
                }
                move_enemy(i, vx, vy);
                if (d < 32.0f || en_aux[i] >= 2) {
                    e->state = 1; e->t = 30;    /* vai se enrolar */
                    en_aux[i] = 0;
                }
            }
            break;
        }
        case EN_SAPO: {
            /* pula em arco telegrafado p/ o ponto marcado e cospe
             * agua que lentifica; pausa vulneravel entre acoes. */
            if (e->state == 1) {            /* agachado: telegrafo */
                move_enemy(i, 0, 0);
                if (--e->t <= 0) {
                    float tx2 = en_seen_x[i], ty2 = en_seen_y[i];
                    float jd = distf(e->x, e->y, tx2, ty2);
                    if (jd > 54.0f) {
                        tx2 = e->x + (tx2 - e->x) / jd * 54.0f;
                        ty2 = e->y + (ty2 - e->y) / jd * 54.0f;
                        jd = 54.0f;
                    }
                    e->state = 2; e->t = 34;
                    e->vx = (tx2 - e->x) * 60.0f / 34.0f;
                    e->vy = (ty2 - e->y) * 60.0f / 34.0f;
                    sfx(SFX_DASH);
                }
            } else if (e->state == 2) {     /* no ar, rumo ao ponto */
                move_enemy(i, e->vx, e->vy);
                if (--e->t <= 0) {
                    e->state = 3; e->t = 42;
                    burst(e->x, e->y, 0x9FE8FF, 8, 24);
                    sfx(SFX_SPLASH);
                }
            } else if (e->state == 4) {     /* telegrafo do cuspe */
                move_enemy(i, 0, 0);
                if (--e->t <= 0) {
                    float sd = distf(e->x, e->y - 5, en_seen_x[i],
                                     en_seen_y[i] - 5);
                    if (sd < 1.0f) sd = 1.0f;
                    spawn_proj(3, e->x, e->y - 6,
                               (en_seen_x[i] - e->x) / sd * 82.0f,
                               (en_seen_y[i] - 5 - (e->y - 6)) / sd * 82.0f,
                               0, 1, 150);
                    if (g.twilight)
                        spawn_proj(3, e->x, e->y - 6,
                                   (en_seen_x[i] - e->x) / sd * 70.0f,
                                   (en_seen_y[i] - 5 - (e->y - 6)) / sd * 70.0f,
                                   0, 1, 150);
                    sfx(SFX_SPLASH);
                    e->state = 0; e->t = g.twilight ? 48 : 68;
                }
            } else if (e->state == 3) {     /* pausa pos-pulo */
                move_enemy(i, 0, 0);
                if (--e->t <= 0) { e->state = 0; e->t = 34; }
            } else {                        /* sentado, decidindo */
                move_enemy(i, 0, 0);
                if (--e->t <= 0) {
                    en_seen_x[i] = g.px; en_seen_y[i] = g.py;
                    if (d < 26.0f) {        /* pula p/ longe */
                        en_seen_x[i] = clampf(e->x - dx / d * 44.0f,
                                              14, LW - 14);
                        en_seen_y[i] = clampf(e->y - dy / d * 34.0f,
                                              PLAY_Y + 14,
                                              PLAY_Y + PLAY_H - 10);
                        e->state = 1; e->t = 28;
                    } else if (d > 78.0f || (en_aux[i] & 1)) {
                        e->state = 1; e->t = 30;    /* pula p/ perto */
                    } else {
                        e->state = 4; e->t = 26;    /* cospe */
                    }
                    en_aux[i]++;
                }
            }
            break;
        }
        case EN_CARANGUEJO: {
            /* escudo de frente (dir), anda de lado mantendo distancia,
             * vira devagar (rolar p/ tras funciona) e investe com a
             * pinca telegrafada; pos-investida expoe as costas. */
            if (e->state == 1) {            /* telegrafo da pinca */
                move_enemy(i, 0, 0);
                if (--e->t <= 0) {
                    float sd = distf(e->x, e->y, en_seen_x[i], en_seen_y[i]);
                    if (sd < 1.0f) sd = 1.0f;
                    e->state = 2; e->t = 18;
                    e->vx = (en_seen_x[i] - e->x) / sd *
                            (g.twilight ? 96.0f : 84.0f);
                    e->vy = (en_seen_y[i] - e->y) / sd *
                            (g.twilight ? 96.0f : 84.0f);
                    sfx(SFX_DASH);
                }
            } else if (e->state == 2) {     /* investindo */
                move_enemy(i, e->vx, e->vy);
                if (--e->t <= 0) { e->state = 3; e->t = 58; }
            } else if (e->state == 3) {     /* pausa: costas expostas */
                move_enemy(i, 0, 0);
                if (--e->t <= 0) {
                    e->state = 0;
                    en_cd[i] = g.twilight ? 95 : 130;
                }
            } else {
                /* vira p/ Sofia com atraso (janela p/ rolar atras) */
                if (--en_aux[i] <= 0) {
                    en_aux[i] = g.twilight ? 34 : 48;
                    if (fabsf(dx) > fabsf(dy)) e->dir = dx > 0 ? 3 : 2;
                    else if (dy != 0) e->dir = dy > 0 ? 0 : 1;
                }
                if (d > 54) { vx = dx / d * 19; vy = dy / d * 19; }
                else if (d < 34) { vx = -dx / d * 17; vy = -dy / d * 17; }
                else { vx = -dy / d * 16; vy = dx / d * 16; }
                move_enemy(i, vx, vy);
                if (--en_cd[i] <= 0 && d < 52.0f) {
                    en_seen_x[i] = g.px; en_seen_y[i] = g.py;
                    e->state = 1; e->t = 27;
                }
            }
            break;
        }
        case EN_FANTASMA: {
            /* some com telegrafo e reaparece longe de Sofia, com
             * sombra avisando o destino antes de materializar. */
            if (e->state == 1) {            /* sumindo */
                move_enemy(i, 0, 0);
                if (g.frame % 4 == 0)
                    burst(e->x, e->y - 6, 0xBFE8FF, 2, 16);
                if (--e->t <= 0) {
                    float a = rng_float() * 6.28318f;
                    float nx = clampf(g.px + (float)cos((double)a) * 62.0f,
                                      14, LW - 14);
                    float ny = clampf(g.py + (float)sin((double)a) * 44.0f,
                                      PLAY_Y + 14, PLAY_Y + PLAY_H - 10);
                    float sx2, sy2;
                    safe_spawn_pos(e->type, nx, ny, WAVE_SPAWN_MIN_DIST,
                                   &sx2, &sy2);
                    e->x = sx2; e->y = sy2;
                    e->state = 2; e->t = 46;    /* sombra do destino */
                    e->spawn_grace = 70;
                    sfx(SFX_TELEPORT);
                }
            } else if (e->state == 2) {     /* escondido: so a sombra */
                e->vx = e->vy = 0;
                if (g.frame % 7 == 0)
                    burst(e->x, e->y - 2, 0x8A9FE8, 1, 10);
                if (--e->t <= 0) {
                    e->state = 3; e->t = 32;
                    burst(e->x, e->y - 6, 0xBFE8FF, 12, 28);
                }
            } else if (e->state == 3) {     /* materializando */
                move_enemy(i, 0, 0);
                if (--e->t <= 0) {
                    e->state = 0;
                    e->t = g.twilight ? 115 : 150;
                    if (d > 46.0f && d < 105.0f) {
                        enemy_shoot(e, 2, 56, 2);
                        sfx(SFX_BEAM);
                    }
                }
            } else {                        /* visivel, derivando */
                float wob = (float)sin((double)(g.frame * 0.09f + en_aux[i]));
                vx = dx / d * 17 + (-dy / d) * wob * 15;
                vy = dy / d * 17 + (dx / d) * wob * 15;
                if (d < 30.0f) { vx = -dx / d * 15; vy = -dy / d * 15; }
                move_enemy(i, vx, vy);
                if (--e->t <= 0) { e->state = 1; e->t = 36; }
            }
            break;
        }
        case EN_CRISTALINO: {
            /* golem de cristal: lento e pesado, telegrafa e investe
             * em linha; apos bater (ou errar) fica tonto e vulneravel.
             * Frente blindada: espada de frente so faísca (ver
             * damage_enemy) — bater de lado/costas ou no tonto. */
            if (e->state == 1) {            /* telegrafo da investida */
                move_enemy(i, 0, 0);
                if (g.frame % 4 == 0)
                    burst(e->x, e->y - 8, 0x9FE8FF, 1, 12);
                if (--e->t <= 0) {
                    float a = (float)atan2((double)(g.py - e->y),
                                           (double)(g.px - e->x));
                    e->state = 2; e->t = 30;
                    e->vx = (float)cos((double)a) * 118.0f;
                    e->vy = (float)sin((double)a) * 118.0f;
                    sfx(SFX_DASH);
                }
            } else if (e->state == 2) {     /* investindo */
                float ox = e->x, oy = e->y;
                move_enemy(i, e->vx, e->vy);
                if (g.frame % 3 == 0)
                    burst(e->x, e->y - 4, 0xBFE8FF, 1, 10);
                if ((fabsf(e->x - ox) < 0.2f && fabsf(e->y - oy) < 0.2f) ||
                    --e->t <= 0) {
                    e->state = 3; e->t = 85;    /* tonto: janela */
                    burst(e->x, e->y - 10, 0xFFE28A, 10, 28);
                    sfx(SFX_STUN);
                }
            } else if (e->state == 3) {     /* tonto */
                move_enemy(i, 0, 0);
                if (--e->t <= 0) {
                    e->state = 0;
                    en_cd[i] = g.twilight ? 95 : 130;
                }
            } else {
                if (d > 26) { vx = dx / d * 17; vy = dy / d * 17; }
                move_enemy(i, vx, vy);
                if (--en_cd[i] <= 0 && d < 92 && d > 20) {
                    e->state = 1; e->t = 34;
                }
            }
            break;
        }
        case EN_VAGALUME: {
            /* vagalume das cavernas: deriva voando, pisca e some
             * num teleporte curto, reaparece atirando faisca. */
            if (e->state == 1) {            /* piscando p/ sumir */
                move_enemy(i, 0, 0);
                if (g.frame % 3 == 0)
                    burst(e->x, e->y - 6, 0xFFE28A, 2, 14);
                if (--e->t <= 0) {
                    float a = rng_float() * 6.28318f;
                    float nx = clampf(g.px + (float)cos((double)a) * 54.0f,
                                      14, LW - 14);
                    float ny = clampf(g.py + (float)sin((double)a) * 38.0f,
                                      PLAY_Y + 14, PLAY_Y + PLAY_H - 10);
                    float sx2, sy2;
                    safe_spawn_pos(e->type, nx, ny, WAVE_SPAWN_MIN_DIST,
                                   &sx2, &sy2);
                    e->x = sx2; e->y = sy2;
                    e->state = 2; e->t = 30;
                    e->spawn_grace = 55;
                    sfx(SFX_TELEPORT);
                }
            } else if (e->state == 2) {     /* reaparecendo */
                move_enemy(i, 0, 0);
                if (--e->t <= 0) {
                    e->state = 0;
                    e->t = g.twilight ? 105 : 140;
                    if (d > 34.0f && d < 110.0f) {
                        enemy_shoot(e, 4, 72, 2);
                        sfx(SFX_BEAM);
                    }
                }
            } else {
                float wob = (float)sin((double)(g.frame * 0.11f + en_aux[i]));
                vx = dx / d * 20 + (-dy / d) * wob * 17;
                vy = dy / d * 20 + (dx / d) * wob * 17;
                if (d < 36.0f) { vx = -dx / d * 19; vy = -dy / d * 19; }
                move_enemy(i, vx, vy);
                if (--e->t <= 0) { e->state = 1; e->t = 30; }
            }
            break;
        }
        case EN_ESCORPIAO: {
            /* escorpiao de cristal: anda de lado mantendo distancia,
             * telegrafa com a cauda e da o bote da ferroada; depois
             * recua devagar, vulneravel. */
            if (e->state == 1) {            /* cauda erguida: telegrafo */
                move_enemy(i, 0, 0);
                if (--e->t <= 0) {
                    float a = (float)atan2((double)(g.py - e->y),
                                           (double)(g.px - e->x));
                    e->state = 2; e->t = 20;
                    e->vx = (float)cos((double)a) * 132.0f;
                    e->vy = (float)sin((double)a) * 132.0f;
                    sfx(SFX_DASH);
                }
            } else if (e->state == 2) {     /* ferroada */
                move_enemy(i, e->vx, e->vy);
                if (--e->t <= 0) { e->state = 3; e->t = 60; }
            } else if (e->state == 3) {     /* recuando, exposto */
                if (d > 1) move_enemy(i, -dx / d * 15, -dy / d * 15);
                if (--e->t <= 0) {
                    e->state = 0;
                    en_cd[i] = g.twilight ? 85 : 115;
                }
            } else {
                if (d > 58) { vx = dx / d * 24; vy = dy / d * 24; }
                else if (d < 40) { vx = -dx / d * 22; vy = -dy / d * 22; }
                else { vx = -dy / d * 20; vy = dx / d * 20; }
                move_enemy(i, vx, vy);
                if (--en_cd[i] <= 0 && d < 66 && d > 18) {
                    e->state = 1; e->t = 30;
                }
            }
            break;
        }
        default:
            move_enemy(i, 0, 0);
            break;
        }
        /* contato (rolando: atravessa o corpo sem dano — esquiva) */
        if (g.roll_t <= 0 && e->spawn_grace <= 0 &&
            !(e->type == EN_LEEVER && e->state != 2) &&
            !(e->type == EN_FANTASMA && (e->state == 2 || e->state == 3)) &&
            distf(e->x, e->y, g.px, g.py) < 9.0f)
            hurt_player(2, e->x, e->y);
    }
    /* v15: inimigo comum nao se enfia em canto/parede (o Robson notou
     * que eles iam p/ os cantos). Encurralado, ele desliza de volta
     * p/ area aberta, na direcao da Sofia; perto dela nao empurra
     * (a luta continua colada e justa). Escondido/enterrado/surgindo/
     * tonto/no ar nao e mexido. Chefes nao passam por aqui. */
    for (i = 0; i < MAX_ENEMIES; i++) {
        Enemy *e = &g.enemies[i];
        int near_x, near_y;
        float cx2, cy2, px2, py2, mx, my, md, step, nx, ny;
        if (!e->alive || e->state == ENEMY_STATE_SPAWNING) continue;
        if (e->stun_t > 0) continue;
        if (e->type == EN_FANTASMA && e->state == 2) continue;
        if (e->type == EN_LEEVER && e->state == 0) continue;
        if (e->type == EN_SAPO && e->state == 2) continue;
        if (distf(e->x, e->y, g.px, g.py) < 20.0f) continue;
        near_x = e->x < 30.0f || e->x > LW - 30.0f;
        near_y = e->y < PLAY_Y + 30.0f || e->y > PLAY_Y + PLAY_H - 26.0f;
        if (!near_x && !near_y) continue;
        cx2 = 80.0f - e->x; cy2 = (PLAY_Y + 50.0f) - e->y;
        px2 = g.px - e->x;  py2 = g.py - e->y;
        md = (float)sqrt((double)(cx2 * cx2 + cy2 * cy2));
        if (md > 0.1f) { cx2 /= md; cy2 /= md; }
        md = (float)sqrt((double)(px2 * px2 + py2 * py2));
        if (md > 0.1f) { px2 /= md; py2 /= md; }
        mx = cx2 * 0.65f + px2 * 0.85f;
        my = cy2 * 0.65f + py2 * 0.85f;
        md = (float)sqrt((double)(mx * mx + my * my));
        if (md < 0.1f) continue;
        step = (near_x && near_y ? 52.0f : 34.0f) * DT;
        nx = e->x + mx / md * step;
        ny = e->y + my / md * step;
        if (enemy_can_stand(e, nx, e->y)) e->x = nx;
        if (enemy_can_stand(e, e->x, ny)) e->y = ny;
    }
    /* v15: separacao continua de corpos inimigo x Sofia. Nenhum
     * inimigo fica travado DENTRO dela: quem sobrepoe (wave,
     * invocado, divisao de slime, copia de chefe, tonto, pulando)
     * e empurrado p/ fora ate a distancia do corpo, respeitando
     * parede (enemy_can_stand); se o empurrao direto nao couber,
     * tenta leque de angulos. Rolando ela atravessa (esquiva) e o
     * resolve_roll_overlap cuida do fim do rolamento. Inimigo
     * escondido/enterrado/surgindo nao tem corpo: fica. */
    if (g.roll_t <= 0) {
        for (i = 0; i < MAX_ENEMIES; i++) {
            Enemy *e = &g.enemies[i];
            float dx2, dy2, d2, want;
            if (!e->alive || e->state == ENEMY_STATE_SPAWNING) continue;
            if (e->type == EN_FANTASMA && e->state == 2) continue;
            if (e->type == EN_LEEVER && e->state == 0) continue;
            want = enemy_body_radius(e) + 3.0f;   /* corpo + corpo dela */
            if (want < 10.0f) want = 10.0f;
            dx2 = e->x - g.px; dy2 = e->y - g.py;
            d2 = (float)sqrt((double)(dx2 * dx2 + dy2 * dy2));
            if (d2 >= want) continue;
            if (d2 < 0.5f) {  /* exatamente em cima: sai p/ frente dela */
                dx2 = (float)DIR_X[g.pdir]; dy2 = (float)DIR_Y[g.pdir];
                d2 = 1.0f;
            }
            {
                float nx = g.px + dx2 / d2 * want;
                float ny = g.py + dy2 / d2 * want;
                int placed = 0, a;
                if (enemy_can_stand(e, nx, ny)) {
                    e->x = nx; e->y = ny; placed = 1;
                } else {
                    /* canto/parede: leque ao redor dela, do mais
                     * perto da direcao original p/ os lados */
                    float base = (float)atan2((double)dy2, (double)dx2);
                    for (a = 1; a <= 12 && !placed; a++) {
                        int sgn;
                        for (sgn = -1; sgn <= 1 && !placed; sgn += 2) {
                            float ang = base + sgn * a * 0.261799f;
                            nx = g.px + (float)cos((double)ang) * want;
                            ny = g.py + (float)sin((double)ang) * want;
                            if (enemy_can_stand(e, nx, ny)) {
                                e->x = nx; e->y = ny; placed = 1;
                            }
                        }
                    }
                }
                if (!placed) {
                    /* encurralado entre ela e a parede: empurra ELA
                     * p/ tras, sem dano, so p/ destravar os corpos */
                    float bx = g.px - dx2 / d2 * (want - d2 + 1.0f);
                    float by = g.py - dy2 / d2 * (want - d2 + 1.0f);
                    if (can_stand_player(bx, by)) { g.px = bx; g.py = by; }
                }
            }
        }
        /* chefe menor/corpo do chefe: mesmo destravamento, empurrando
         * a Sofia p/ fora do corpo dele (chefe nao e empurrado) */
        if (g.boss.alive && g.boss.state != 4 &&
            distf(g.px, g.py, g.boss.x, g.boss.y) < 13.0f) {
            float dx2 = g.px - g.boss.x, dy2 = g.py - g.boss.y;
            float d2 = (float)sqrt((double)(dx2 * dx2 + dy2 * dy2));
            int a, placed = 0;
            if (d2 < 0.5f) {
                dx2 = -(float)DIR_X[g.pdir]; dy2 = -(float)DIR_Y[g.pdir];
                d2 = 1.0f;
            }
            {
                float nx = g.boss.x + dx2 / d2 * 13.0f;
                float ny = g.boss.y + dy2 / d2 * 13.0f;
                if (can_stand_player(nx, ny)) {
                    g.px = nx; g.py = ny; placed = 1;
                } else {
                    float base = (float)atan2((double)dy2, (double)dx2);
                    for (a = 1; a <= 12 && !placed; a++) {
                        int sgn;
                        for (sgn = -1; sgn <= 1 && !placed; sgn += 2) {
                            float ang = base + sgn * a * 0.261799f;
                            nx = g.boss.x + (float)cos((double)ang) * 13.0f;
                            ny = g.boss.y + (float)sin((double)ang) * 13.0f;
                            if (can_stand_player(nx, ny)) {
                                g.px = nx; g.py = ny; placed = 1;
                            }
                        }
                    }
                }
            }
            (void)placed;
        }
    }
    /* separacao entre inimigos */
    for (i = 0; i < MAX_ENEMIES; i++) {
        if (!g.enemies[i].alive) continue;
        if (g.enemies[i].state == ENEMY_STATE_SPAWNING) continue;
        for (j = i + 1; j < MAX_ENEMIES; j++) {
            Enemy *a = &g.enemies[i], *b = &g.enemies[j];
            float dx, dy, d;
            if (!b->alive) continue;
            if (b->state == ENEMY_STATE_SPAWNING) continue;
            dx = b->x - a->x; dy = b->y - a->y;
            d = (float)sqrt((double)(dx * dx + dy * dy));
            if (d > 0.1f && d < 10.0f) {
                float push = (10.0f - d) * 0.5f;
                float nx = a->x - dx / d * push, ny = a->y - dy / d * push;
                /* tonto nao e empurrado; o outro se afasta dele */
                if (a->stun_t <= 0 && enemy_can_stand(a, nx, ny)) {
                    a->x = nx; a->y = ny;
                }
                nx = b->x + dx / d * push; ny = b->y + dy / d * push;
                if (b->stun_t <= 0 && enemy_can_stand(b, nx, ny)) {
                    b->x = nx; b->y = ny;
                }
            }
        }
    }
}

/* ------------------------------------------------------- chefes */
static void boss_shoot_angle(int type, float angle, float speed, int dmg) {
    spawn_proj(type, g.boss.x, g.boss.y - 7,
               (float)cos((double)angle) * speed,
               (float)sin((double)angle) * speed, 0, dmg, 220);
}
/* alvo do chefe: com a capa ativa, o ultimo ponto onde ele viu o
 * heroina (alvo errado); senao, o heroina de verdade */
/* alvo do chefe: invisivel = ultimo ponto visto; rolando, as
 * vezes (boss_predict_roll sorteado no inicio do rolamento) mira
 * onde Sofia vai parar, sem perfeicao; senao, Sofia de verdade */
static float boss_target_x(void) {
    if (g.invis_t > 0) return boss_seen_x;
    if (g.roll_t > 0 && boss_predict_roll)
        return clampf(g.px + g.roll_vx * (float)g.roll_t / 60.0f * 0.85f,
                      10, LW - 10);
    return g.px;
}
static float boss_target_y(void) {
    if (g.invis_t > 0) return boss_seen_y;
    if (g.roll_t > 0 && boss_predict_roll)
        return clampf(g.py + g.roll_vy * (float)g.roll_t / 60.0f * 0.85f,
                      PLAY_Y + 10, PLAY_Y + PLAY_H - 8);
    return g.py;
}
static float angle_to_player(float x, float y) {
    return (float)atan2((double)(boss_target_y() - 5 - y),
                        (double)(boss_target_x() - x));
}
static void boss_fan(int n, float spread, int type, float speed, int dmg) {
    float base = angle_to_player(g.boss.x, g.boss.y - 7);
    int i;
    for (i = 0; i < n; i++) {
        float off = n == 1 ? 0 : -spread * 0.5f + spread * i / (n - 1);
        boss_shoot_angle(type, base + off, speed, dmg);
    }
}
static void boss_falling(int type, float tx, float ty, int dmg) {
    int i = spawn_proj(type, tx, ty - 46.0f, 0, 105.0f, 0, dmg, 200);
    if (i >= 0) { proj_aux[i] = 2; proj_target_y[i] = ty; }
}
static void boss_move(float vx, float vy, int fly) {
    Boss *b = &g.boss;
    float nx = b->x + vx * DT, ny = b->y + vy * DT;
    nx = clampf(nx, 12, LW - 12);
    ny = clampf(ny, PLAY_Y + 12, PLAY_Y + PLAY_H - 8);
    if (fly || !box_collides(nx, b->y, 6.0f, 4.0f, 0)) b->x = nx;
    if (fly || !box_collides(b->x, ny, 6.0f, 4.0f, 0)) b->y = ny;
    b->vx = vx; b->vy = vy;
}
static void boss_chase(float speed, int fly) {
    float tx = boss_target_x(), ty = boss_target_y();
    float d = distf(g.boss.x, g.boss.y, tx, ty);
    float weave;
    if (d < 1.0f) d = 1.0f;
    /* reposicionamento: serpenteia de lado enquanto avanca/recua
     * (mais em furia), sem virar perseguicao perfeita */
    weave = (float)sin((double)(g.frame * 0.045f)) *
            (g.boss.phase ? 11.0f : 6.0f);
    if (speed < 0) weave = -weave;
    boss_move((tx - g.boss.x) / d * speed + (-(ty - g.boss.y) / d) * weave,
              (ty - g.boss.y) / d * speed + ((tx - g.boss.x) / d) * weave,
              fly);
}
static int boss_cd_base(int base) {
    /* furia: as vezes encadeia o proximo golpe (combo) com respiro
     * curto; so apos golpes (base longa), nao apos janela vulneravel */
    if (g.boss.phase && base >= 95 && !boss_combo &&
        rng_range(100) < 30) {
        boss_combo = 1;
        return 42;
    }
    boss_combo = 0;
    return g.boss.phase ? (int)(base * 0.62f) : base;
}
/* Escolha do golpe: le a distancia (perto/longe), nunca repete o
 * ultimo golpe em loop e varia com um toque de sorteio. Listas
 * perto/longe por chefe conforme o significado de cada pattern. */
static int boss_choose_pattern(int n, float d) {
    static const int near_aldan[3] = { 1, 3, 2 };
    static const int far_aldan[3] = { 0, 2, 1 };
    static const int near_golem[3] = { 2, 0, 3 };
    static const int far_golem[3] = { 1, 3, 0 };
    static const int near_elio[3] = { 4, 1, 0 };
    static const int far_elio[4] = { 0, 2, 3, 1 };
    static const int near_naiara[3] = { 3, 1, 0 };
    static const int far_naiara[3] = { 0, 2, 1 };
    static const int near_espelho[3] = { 0, 2, 1 };
    static const int far_espelho[3] = { 1, 2, 0 };
    static const int near_ondina[3] = { 3, 1, 2 };
    static const int far_ondina[3] = { 0, 2, 1 };
    static const int near_verme[3] = { 2, 0, 1 };
    static const int far_verme[3] = { 0, 1, 2 };
    static const int near_eclipse[3] = { 2, 1, 0 };
    static const int far_eclipse[3] = { 0, 1, 2 };
    static const int near_coruja[3] = { 0, 3, 1 };
    static const int far_coruja[3] = { 1, 2, 0 };
    static const int near_guardiao[3] = { 3, 1, 2 };
    static const int far_guardiao[3] = { 0, 2, 1 };
    static const int near_prisma[3] = { 0, 3, 1 };
    static const int far_prisma[3] = { 1, 2, 0 };
    static const int near_coracao[3] = { 3, 1, 2 };
    static const int far_coracao[3] = { 0, 2, 1 };
    const int *pref = NULL;
    int np = 0, i, k, best = 0, best_score = -100000;
    int near_side = d < 42.0f, far_side = d > 68.0f;
    switch (g.boss.boss) {
    case BOSS_ALDAN: pref = near_side ? near_aldan : far_aldan; np = 3; break;
    case BOSS_GOLEM: pref = near_side ? near_golem : far_golem; np = 3; break;
    case BOSS_ELIO:
        pref = near_side ? near_elio : far_elio; np = near_side ? 3 : 4; break;
    case BOSS_NAIARA: pref = near_side ? near_naiara : far_naiara; np = 3; break;
    case BOSS_ESPELHO: pref = near_side ? near_espelho : far_espelho; np = 3; break;
    case BOSS_ONDINA: pref = near_side ? near_ondina : far_ondina; np = 3; break;
    case BOSS_VERME: pref = near_side ? near_verme : far_verme; np = 3; break;
    case BOSS_ECLIPSE: pref = near_side ? near_eclipse : far_eclipse; np = 3; break;
    case BOSS_CORUJA: pref = near_side ? near_coruja : far_coruja; np = 3; break;
    case BOSS_GUARDIAO: pref = near_side ? near_guardiao : far_guardiao; np = 3; break;
    case BOSS_PRISMA: pref = near_side ? near_prisma : far_prisma; np = 3; break;
    case BOSS_CORACAO: pref = near_side ? near_coracao : far_coracao; np = 3; break;
    default: break;
    }
    if (!near_side && !far_side) pref = NULL;   /* meio: tudo vale */
    for (i = 0; i < n; i++) {
        int score;
        if (n > 1 && i == boss_last_pattern) continue;  /* sem loop */
        score = rng_range(38);
        if (pref)
            for (k = 0; k < np; k++)
                if (pref[k] == i) score += 58 - k * 12;
        if (g.boss.boss == BOSS_ECLIPSE && i == 3)
            score -= g.boss.phase ? 6 : 26;     /* sino: raro, expoe */
        if (g.boss.boss == BOSS_ELIO && i == 3 && g.boss.summon_cd > 0)
            score -= 30;
        if (score > best_score) { best_score = score; best = i; }
    }
    boss_pattern = best;
    boss_last_pattern = best;
    return best;
}
static void boss_telegraph(int pattern, int frames) {
    g.boss.state = 1;
    g.boss.telegraph = pattern + 1;
    g.boss.telegraph_x = (int)boss_target_x();
    g.boss.telegraph_y = (int)boss_target_y();
    boss_tx = boss_target_x(); boss_ty = boss_target_y();
    boss_aux = 0;
    /* finta telegrafada: as vezes o chefe mostra o golpe, desloca
     * de lado e so entao golpeia (telegrafo total mais longo) */
    boss_feint = 0;
    boss_feint_frames = frames;
    g.boss.t = frames;
    if (frames >= 28 &&
        rng_range(100) < (g.boss.phase ? 32 :
                          g.boss.boss == BOSS_ALDAN ? 10 : 18)) {
        boss_feint = 1;
        g.boss.t = frames + 20;
    }
}
static int boss_fly(void) {
    switch (g.boss.boss) {
    case BOSS_ELIO: case BOSS_NAIARA: case BOSS_VERME:
    case BOSS_ECLIPSE: case BOSS_CORUJA: case BOSS_GUARDIAO:
    case BOSS_PRISMA: case BOSS_CORACAO:
        return 1;
    default: return 0;
    }
}
static void boss_side_shift(float amount) {
    Boss *b = &g.boss;
    float dx = boss_target_x() - b->x, dy = boss_target_y() - b->y;
    float d = (float)sqrt((double)(dx * dx + dy * dy));
    float nx, ny;
    int side = rng_range(2) ? 1 : -1;
    if (d < 1.0f) d = 1.0f;
    nx = clampf(b->x + (-dy / d) * amount * side, 14, LW - 14);
    ny = clampf(b->y + (dx / d) * amount * side,
                PLAY_Y + 14, PLAY_Y + PLAY_H - 10);
    if (boss_fly() || !box_collides(nx, ny, 6.0f, 4.0f, 0)) {
        burst(b->x, b->y - 6, 0xE8F4FF, 8, 26);
        b->x = nx; b->y = ny;
        burst(b->x, b->y - 6, 0xE8F4FF, 8, 26);
    }
}
static void update_boss(void) {
    Boss *b = &g.boss;
    float d;
    if (!b->alive) return;
    if (b->hurt_t > 0) b->hurt_t--;
    if (b->summon_cd > 0) b->summon_cd--;
    if (b->stun_cd > 0) b->stun_cd--;
    if (g.invis_t <= 0) { boss_seen_x = g.px; boss_seen_y = g.py; }
    /* leitura do movimento de Sofia + sorteio da previsao de rolamento */
    player_vx = player_vx * 0.8f + (g.px - prev_px) * 60.0f * 0.2f;
    player_vy = player_vy * 0.8f + (g.py - prev_py) * 60.0f * 0.2f;
    prev_px = g.px; prev_py = g.py;
    if (prev_roll_t == 0 && g.roll_t > 0)
        boss_predict_roll = rng_range(100) <
                            (b->boss == BOSS_ALDAN && !b->phase ? 35 : 55);
    prev_roll_t = g.roll_t;
    d = distf(b->x, b->y, boss_target_x(), boss_target_y());
    if (boss_confuse_t > 0 && b->stun_t <= 0 &&
        (b->state == 0 || b->state == 4 ||
         (b->boss == BOSS_ECLIPSE && b->state == 6))) {
        /* capa: chefe confuso NAO fica parado — procura Sofia no
         * ultimo ponto onde a viu e golpeia la; estados de ataque/
         * vulnerabilidade em curso seguem o fluxo normal mirando
         * nesse ponto (boss_target). */
        boss_confuse_t--;
        if (g.frame % 12 == 0)
            burst(b->x, b->y - 14, 0xBFE8FF, 2, 16);
        if (d > 18.0f) boss_chase(b->phase ? 30.0f : 24.0f, boss_fly());
        else if (boss_confuse_t > 22) boss_confuse_t = 22;
        if (boss_confuse_t == 0 && boss_cd > 14) boss_cd = 14;
        return;
    }
    if (boss_confuse_t > 0) boss_confuse_t--;
    if (b->stun_t > 0) {
        /* Aldan atordoado: parado, sem contato, janela p/ espada;
         * ao acordar respira antes do proximo golpe */
        b->stun_t--;
        b->vx = b->vy = 0;
        if (b->stun_t == 0) {
            b->state = 0;
            boss_cd = boss_cd_base(110);
        }
        return;
    }
    /* contato (Aldan, primeiro chefe, fere meio coracao no encostao;
     * investida/salto continuam ameaca pelo posicionamento) */
    if (g.roll_t <= 0 && b->state != 4 &&
        distf(b->x, b->y, g.px, g.py) < 13.0f &&
        !(b->boss == BOSS_ECLIPSE && b->state == 6) &&
        !(b->boss == BOSS_VERME && b->state == 3) &&
        !(b->boss == BOSS_CORUJA && b->state == 0))
        hurt_player(b->boss == BOSS_ALDAN ? 1 : 2, b->x, b->y);

    /* finta: no meio do telegrafo, desloca de lado, atualiza o
     * ponto marcado e recomeca o telegrafo real do golpe */
    if (b->state == 1 && boss_feint && b->t <= boss_feint_frames) {
        boss_feint = 0;
        boss_side_shift(20.0f);
        b->telegraph_x = (int)boss_target_x();
        b->telegraph_y = (int)boss_target_y();
        boss_tx = boss_target_x(); boss_ty = boss_target_y();
        b->t = boss_feint_frames;
        sfx(SFX_DASH);
        return;
    }
    /* furia: reposicionamento lateral de tempos em tempos */
    if (b->phase && b->state == 0 && --boss_reposition_cd <= 0) {
        boss_reposition_cd = 240 + rng_range(120);
        boss_side_shift(17.0f);
    }

    switch (b->boss) {
    case BOSS_ALDAN:
        /* primeiro chefe suavizado: menos vida (12), dano de meio
         * coracao, intervalos maiores e telegrafo mais longo;
         * golpes variados e furia continuam */
        if (b->state == 0) {
            boss_chase(b->phase ? 30 : 23, 0);
            if (--boss_cd <= 0) {
                boss_choose_pattern(4, d);
                boss_telegraph(boss_pattern, 40);
            }
        } else if (b->state == 1) {
            if (--b->t <= 0) {
                b->telegraph = 0;
                if (boss_pattern == 0) {            /* leque de pedras */
                    boss_fan(b->phase ? 6 : 5, 0.95f, 0, 76, 1);
                    sfx(SFX_ARROW);
                    b->state = 0; boss_cd = boss_cd_base(155);
                } else if (boss_pattern == 1) {     /* investida */
                    b->state = 2; b->t = 30;
                    boss_angle = angle_to_player(b->x, b->y);
                } else if (boss_pattern == 2) {     /* salto + onda */
                    b->state = 5; b->t = 40;
                    boss_tx = boss_target_x(); boss_ty = boss_target_y();
                } else {                            /* combo de cortes */
                    b->state = 2; b->t = 18; boss_aux = 3;
                    boss_angle = angle_to_player(b->x, b->y);
                }
            }
        } else if (b->state == 2) {                 /* investindo */
            float sp = boss_pattern == 3 ? 108.0f : 126.0f;
            boss_move((float)cos((double)boss_angle) * sp,
                      (float)sin((double)boss_angle) * sp, 0);
            if (--b->t <= 0) {
                if (boss_pattern == 3 && --boss_aux > 0) {
                    b->t = 16;
                    boss_angle = angle_to_player(b->x, b->y);
                    sfx(SFX_SWORD);
                } else { b->state = 0; boss_cd = boss_cd_base(140); }
            }
        } else if (b->state == 5) {                 /* no ar, rumo ao alvo */
            boss_move((boss_tx - b->x) * 2.6f, (boss_ty - b->y) * 2.6f, 1);
            if (--b->t <= 0) {
                b->x = boss_tx; b->y = boss_ty;
                shock.active = 1; shock.dmg_done = 0; shock.dmg = 1;
                shock.x = b->x; shock.y = b->y; shock.r = 6;
                sfx(SFX_EXPLOSION);
                burst(b->x, b->y, 0xD8C8A8, 18, 44);
                b->state = 0; boss_cd = boss_cd_base(160);
            }
        }
        break;

    case BOSS_GOLEM:
        if (b->state == 0) {
            boss_chase(b->phase ? 19 : 14, 0);
            if (--boss_cd <= 0) {
                boss_choose_pattern(4, d);
                boss_telegraph(boss_pattern, 42);
            }
        } else if (b->state == 1) {
            if (--b->t <= 0) {
                b->telegraph = 0;
                if (boss_pattern == 0) {            /* investida na parede */
                    b->state = 2; b->t = 95;
                    boss_angle = angle_to_player(b->x, b->y);
                } else if (boss_pattern == 1) {     /* pedras caindo */
                    b->state = 6; b->t = 6; boss_aux = b->phase ? 7 : 5;
                } else if (boss_pattern == 2) {     /* pisao + onda */
                    shock.active = 1; shock.dmg_done = 0; shock.dmg = 2;
                    shock.x = b->x; shock.y = b->y; shock.r = 6;
                    sfx(SFX_EXPLOSION);
                    b->state = 0; boss_cd = boss_cd_base(130);
                } else {                            /* pedregulho */
                    boss_fan(1, 0, 0, 68, 4);
                    sfx(SFX_BOMB);
                    b->state = 0; boss_cd = boss_cd_base(120);
                }
            }
        } else if (b->state == 2) {                 /* investindo */
            float ox = b->x, oy = b->y;
            boss_move((float)cos((double)boss_angle) * 112.0f,
                      (float)sin((double)boss_angle) * 112.0f, 0);
            if ((fabsf(b->x - ox) < 0.05f && fabsf(b->y - oy) < 0.05f) || --b->t <= 0) {
                b->state = 3; b->t = 260;           /* atordoado: vulneravel */
                sfx(SFX_EXPLOSION);
                burst(b->x, b->y - 10, 0xFFE28A, 16, 40);
                shock.active = 1; shock.dmg_done = 0; shock.dmg = 2;
                shock.x = b->x; shock.y = b->y; shock.r = 6;
            }
        } else if (b->state == 6) {                 /* chuva de pedras */
            if (--b->t <= 0) {
                float tx = clampf(boss_target_x() + (rng_float() - 0.5f) * 56.0f, 12, LW - 12);
                float ty = clampf(boss_target_y() + (rng_float() - 0.5f) * 40.0f,
                                  PLAY_Y + 12, PLAY_Y + PLAY_H - 8);
                b->telegraph = 2; b->telegraph_x = (int)tx; b->telegraph_y = (int)ty;
                boss_falling(0, tx, ty, 2);
                b->t = 17;
                if (--boss_aux <= 0) {
                    b->telegraph = 0;
                    b->state = 0; boss_cd = boss_cd_base(125);
                }
            }
        } else if (b->state == 3) {                 /* atordoado */
            if (--b->t <= 0) { b->state = 0; boss_cd = boss_cd_base(80); }
        }
        break;

    case BOSS_ELIO:
        if (b->state == 0) {
            float want = 62.0f;
            if (d < want - 8) boss_chase(-26, 1);
            else if (d > want + 14) boss_chase(24, 1);
            else boss_move(-(boss_target_y() - b->y) / (d + 1) * 18, (boss_target_x() - b->x) / (d + 1) * 18, 1);
            if (--boss_cd <= 0) {
                boss_choose_pattern(5, d);
                boss_telegraph(boss_pattern, 30);
            }
        } else if (b->state == 1) {
            if (--b->t <= 0) {
                b->telegraph = 0;
                if (boss_pattern == 0) {            /* orbes em par */
                    float a = angle_to_player(b->x, b->y - 7);
                    boss_shoot_angle(2, a - 0.16f, 58, 2);
                    boss_shoot_angle(2, a + 0.16f, 58, 2);
                    sfx(SFX_BEAM);
                    b->state = 0; boss_cd = boss_cd_base(110);
                } else if (boss_pattern == 1) {     /* espiral */
                    b->state = 6; b->t = 4; boss_aux = b->phase ? 18 : 13;
                    boss_angle = angle_to_player(b->x, b->y);
                } else if (boss_pattern == 2) {     /* chuva telegrafada */
                    b->state = 7; b->t = 5; boss_aux = b->phase ? 8 : 6;
                } else if (boss_pattern == 3) {     /* invoca maguinhos */
                    int i, mages = 0;
                    for (i = 0; i < MAX_ENEMIES; i++)
                        if (g.enemies[i].alive && g.enemies[i].type == EN_MAGE) mages++;
                    if (mages < 2 && b->summon_cd <= 0) {
                        float sx, sy;
                        find_free_near(3, 3, &sx, &sy);
                        spawn_enemy_far(EN_MAGE, sx, sy);
                        find_free_near(12, 3, &sx, &sy);
                        spawn_enemy_far(EN_MAGE, sx, sy);
                        b->summon_cd = 900;
                        sfx(SFX_TELEPORT);
                    } else {
                        boss_fan(3, 0.5f, 2, 60, 2);
                        sfx(SFX_BEAM);
                    }
                    b->state = 0; boss_cd = boss_cd_base(130);
                } else {                            /* teleporte */
                    float a = rng_float() * 6.28318f;
                    burst(b->x, b->y - 8, 0xC89FE8, 16, 36);
                    b->x = clampf(boss_target_x() + (float)cos((double)a) * 64.0f, 16, LW - 16);
                    b->y = clampf(boss_target_y() + (float)sin((double)a) * 44.0f,
                                  PLAY_Y + 16, PLAY_Y + PLAY_H - 12);
                    burst(b->x, b->y - 8, 0xC89FE8, 16, 36);
                    sfx(SFX_TELEPORT);
                    b->state = 0; boss_cd = boss_cd_base(70);
                }
            }
        } else if (b->state == 6) {                 /* espiral */
            if (--b->t <= 0) {
                boss_shoot_angle(2, boss_angle, 56, 2);
                boss_angle += 0.55f;
                b->t = 6;
                sfx(SFX_BEAM);
                if (--boss_aux <= 0) { b->state = 0; boss_cd = boss_cd_base(120); }
            }
        } else if (b->state == 7) {                 /* chuva de orbes */
            if (--b->t <= 0) {
                float tx = clampf(boss_target_x() + (rng_float() - 0.5f) * 64.0f, 12, LW - 12);
                float ty = clampf(boss_target_y() + (rng_float() - 0.5f) * 44.0f,
                                  PLAY_Y + 12, PLAY_Y + PLAY_H - 8);
                b->telegraph = 2; b->telegraph_x = (int)tx; b->telegraph_y = (int)ty;
                boss_falling(2, tx, ty, 2);
                b->t = 15;
                if (--boss_aux <= 0) {
                    b->telegraph = 0;
                    b->state = 0; boss_cd = boss_cd_base(125);
                }
            }
        }
        break;

    case BOSS_NAIARA:
        if (b->state == 4) {                        /* submersa */
            boss_chase(b->phase ? 30 : 23, 1);
            if (g.roll_t <= 0 && g.invis_t <= 0 && d < 58.0f && d > 6.0f) {
                /* redemoinho puxa o heroina */
                float nx = g.px + (b->x - g.px) / d * 17.0f * DT;
                float ny = g.py + (b->y - g.py) / d * 17.0f * DT;
                if (can_stand_player(nx, g.py)) g.px = nx;
                if (can_stand_player(g.px, ny)) g.py = ny;
                if (g.frame % 9 == 0) burst(b->x, b->y - 2, 0x9FE8FF, 2, 18);
            }
            if (--b->t <= 0) {
                boss_telegraph(0, 36);              /* vai emergir no heroina */
                b->x = clampf(boss_target_x(), 16, LW - 16);
                b->y = clampf(boss_target_y(), PLAY_Y + 16, PLAY_Y + PLAY_H - 10);
            }
        } else if (b->state == 1) {                 /* emergindo (telegrafo) */
            if (g.frame % 6 == 0) burst(b->x, b->y - 2, 0x9FE8FF, 3, 22);
            if (--b->t <= 0) {
                b->telegraph = 0;
                b->state = 2; b->t = b->phase ? 380 : 320;  /* emersa: vulneravel */
                naiara_emerged_t = b->t;
                boss_cd = 55;
                sfx(SFX_SPLASH);
                burst(b->x, b->y - 6, 0x9FE8FF, 22, 44);
                if (g.roll_t <= 0 && distf(b->x, b->y, g.px, g.py) < 18.0f) hurt_player(2, b->x, b->y);
            }
        } else if (b->state == 2) {                 /* emersa, atirando */
            boss_chase(9, 1);
            if (--boss_cd <= 0) {
                boss_choose_pattern(4, d);
                if (boss_pattern == 0) {            /* leque de jatos */
                    boss_fan(b->phase ? 7 : 5, 0.85f, 3, 92, 2);
                    sfx(SFX_SPLASH);
                    boss_cd = boss_cd_base(105);
                } else if (boss_pattern == 1) {     /* varredura */
                    b->state = 6; b->t = 3; boss_aux = 9;
                    boss_angle = angle_to_player(b->x, b->y) - 0.7f;
                } else if (boss_pattern == 2) {     /* bolhas lentificam */
                    boss_fan(3, 0.42f, 3, 54, 1);
                    sfx(SFX_SPLASH);
                    boss_cd = boss_cd_base(100);
                } else {                            /* salto telegrafado */
                    b->state = 5; b->t = 38;
                    boss_tx = boss_target_x(); boss_ty = boss_target_y();
                    b->telegraph = 3;
                    b->telegraph_x = (int)boss_target_x(); b->telegraph_y = (int)boss_target_y();
                }
            }
            if (--naiara_emerged_t <= 0 && b->state == 2) {
                b->state = 4; b->t = b->phase ? 120 : 155;
                sfx(SFX_SPLASH);
                burst(b->x, b->y - 4, 0x9FE8FF, 16, 36);
            }
        } else if (b->state == 6) {                 /* varredura de jatos */
            if (--b->t <= 0) {
                boss_shoot_angle(3, boss_angle, 96, 2);
                boss_angle += 0.175f;
                b->t = 7;
                sfx(SFX_SPLASH);
                if (--boss_aux <= 0) { b->state = 2; boss_cd = boss_cd_base(95); }
            }
            if (--naiara_emerged_t <= 0) { b->state = 4; b->t = 140; }
        } else if (b->state == 5) {                 /* salto */
            boss_move((boss_tx - b->x) * 2.5f, (boss_ty - b->y) * 2.5f, 1);
            if (--b->t <= 0) {
                b->x = boss_tx; b->y = boss_ty;
                b->telegraph = 0;
                shock.active = 1; shock.dmg_done = 0; shock.dmg = 2;
                shock.x = b->x; shock.y = b->y; shock.r = 6;
                sfx(SFX_SPLASH);
                burst(b->x, b->y - 4, 0x9FE8FF, 24, 48);
                b->state = 2; b->t = 200; naiara_emerged_t = 200;
                boss_cd = boss_cd_base(90);
            }
        }
        break;

    case BOSS_ESPELHO:
        if (b->state == 0) {
            float zig = (float)sin((double)(g.frame * 0.14f));
            float dd = d < 1.0f ? 1.0f : d;
            boss_move((g.px - b->x) / dd * 40 + (-(boss_target_y() - b->y) / dd) * zig * 36,
                      (boss_target_y() - b->y) / dd * 40 + ((boss_target_x() - b->x) / dd) * zig * 36, 0);
            if (--boss_cd <= 0) {
                boss_choose_pattern(3, d);
                boss_telegraph(boss_pattern, 28);
            }
        } else if (b->state == 1) {
            if (--b->t <= 0) {
                b->telegraph = 0;
                if (boss_pattern == 0) {            /* investidas em zigue-zague */
                    b->state = 2; b->t = 16; boss_aux = b->phase ? 4 : 3;
                    boss_angle = angle_to_player(b->x, b->y);
                } else if (boss_pattern == 1) {     /* copias que investem */
                    int i, spawned = 0;
                    for (i = 0; i < MAX_ENEMIES && spawned < 2; i++) {
                        if (g.enemies[i].alive) continue;
                        spawn_enemy_far(EN_MAGE,
                                    clampf(b->x + (spawned ? 26 : -26), 14, LW - 14),
                                    clampf(b->y + 10, PLAY_Y + 14, PLAY_Y + PLAY_H - 10));
                        copy_enemy[i] = 1;
                        g.enemies[i].hp = 3;
                        en_aux[i] = 300;    /* vida apos o telegraph */
                        burst(g.enemies[i].x, g.enemies[i].y - 6, 0xBFE8FF, 12, 32);
                        spawned++;
                    }
                    sfx(SFX_TELEPORT);
                    b->state = 0; boss_cd = boss_cd_base(115);
                    boss_aux = 99;                  /* marca p/ cansar depois */
                } else {                            /* fragmentos */
                    boss_fan(b->phase ? 7 : 5, 0.8f, 6, 104, 2);
                    sfx(SFX_ARROW);
                    b->state = 0; boss_cd = boss_cd_base(105);
                    boss_aux = 99;
                }
                if (b->state == 0 && boss_aux == 99) {
                    /* apos atacar, cansa: janela vulneravel */
                    b->state = 3; b->t = 250;
                    boss_aux = 0;
                }
            }
        } else if (b->state == 2) {                 /* investindo */
            boss_move((float)cos((double)boss_angle) * 128.0f,
                      (float)sin((double)boss_angle) * 128.0f, 0);
            if (g.frame % 4 == 0) burst(b->x, b->y - 6, 0xBFE8FF, 1, 8);
            if (--b->t <= 0) {
                if (--boss_aux > 0) {
                    b->t = 15;
                    boss_angle = angle_to_player(b->x, b->y) +
                                 ((boss_aux % 2) ? 0.35f : -0.35f);
                    sfx(SFX_SWORD);
                } else {
                    b->state = 3; b->t = 250;       /* cansado: vulneravel */
                }
            }
        } else if (b->state == 3) {                 /* cansado */
            if (--b->t <= 0) { b->state = 0; boss_cd = boss_cd_base(75); }
        }
        break;

    case BOSS_ONDINA:
        /* Capita Ondina: ancora em corrente, ondas, redemoinho */
        if (b->state == 0) {
            float want = 58.0f;
            if (d < want - 10) boss_chase(-24, 0);
            else if (d > want + 16) boss_chase(26, 0);
            else boss_move(-(boss_target_y() - b->y) / (d + 1) * 20,
                           (boss_target_x() - b->x) / (d + 1) * 20, 0);
            if (--boss_cd <= 0) {
                boss_choose_pattern(4, d);
                boss_telegraph(boss_pattern, b->phase ? 30 : 38);
            }
        } else if (b->state == 1) {
            if (--b->t <= 0) {
                b->telegraph = 0;
                if (boss_pattern == 0) {        /* ancora em corrente */
                    float dd = distf(b->x, b->y - 7, boss_tx, boss_ty - 5);
                    int i;
                    if (dd < 1.0f) dd = 1.0f;
                    anchor_tx = boss_tx; anchor_ty = boss_ty - 5;
                    anchor_phase = 0;
                    i = spawn_proj(12, b->x, b->y - 7,
                                   (boss_tx - b->x) / dd * 150.0f,
                                   (boss_ty - 5 - (b->y - 7)) / dd * 150.0f,
                                   0, 2, 70);
                    if (i >= 0) proj_aux[i] = 0;
                    sfx(SFX_HOOK);
                    if (b->phase) boss_fan(3, 0.5f, 3, 88, 2);
                    b->state = 0; boss_cd = boss_cd_base(125);
                } else if (boss_pattern == 1) { /* ondas */
                    boss_fan(b->phase ? 9 : 7, 1.05f, 3, 92, 2);
                    sfx(SFX_SPLASH);
                    shock.active = 1; shock.dmg_done = 0; shock.dmg = 2;
                    shock.x = b->x; shock.y = b->y; shock.r = 6;
                    b->state = 0; boss_cd = boss_cd_base(130);
                } else if (boss_pattern == 2) { /* redemoinho que puxa */
                    b->state = 6; b->t = b->phase ? 230 : 190;
                    boss_aux = 0;
                    sfx(SFX_SPLASH);
                } else {                        /* ancora girando */
                    b->state = 7; b->t = b->phase ? 210 : 170;
                    boss_angle = angle_to_player(b->x, b->y);
                    sfx(SFX_HOOK);
                }
            }
        } else if (b->state == 6) {             /* redemoinho */
            boss_chase(13, 0);
            if (g.roll_t <= 0 && g.invis_t <= 0 && d < 72.0f && d > 8.0f && !(g.powers & POW_MARES)) {
                float nx = g.px + (b->x - g.px) / d * 24.0f * DT;
                float ny = g.py + (b->y - g.py) / d * 24.0f * DT;
                if (can_stand_player(nx, g.py)) g.px = nx;
                if (can_stand_player(g.px, ny)) g.py = ny;
            }
            if (g.frame % 7 == 0)
                burst(b->x + (rng_float() - 0.5f) * 36.0f,
                      b->y - 2 + (rng_float() - 0.5f) * 20.0f,
                      0x9FE8FF, 2, 20);
            if (--boss_aux <= 0) {
                boss_fan(2, 0.4f, 3, 84, 2);
                boss_aux = b->phase ? 62 : 80;
            }
            if (--b->t <= 0) { b->state = 0; boss_cd = boss_cd_base(95); }
        } else if (b->state == 7) {             /* ancora em orbita */
            float ax2, ay2;
            boss_chase(b->phase ? 27 : 21, 0);
            boss_angle += (b->phase ? 0.16f : 0.125f);
            ax2 = b->x + (float)cos((double)boss_angle) * 24.0f;
            ay2 = b->y - 6 + (float)sin((double)boss_angle) * 17.0f;
            g.hook_x = ax2; g.hook_y = ay2; g.hook_t = 2;
            if (g.frame % 5 == 0) burst(ax2, ay2, 0xC8D4E8, 1, 8);
            if (distf(ax2, ay2, g.px, g.py - 5) < 9.0f)
                hurt_player(2, b->x, b->y);
            if (--b->t <= 0) { b->state = 0; boss_cd = boss_cd_base(105); }
        }
        break;

    case BOSS_VERME:
        /* Verme de Vidro: mergulha, cospe cacos, investe e bate no
         * pilar/parede -> boca aberta vulneravel (telegrafado) */
        if (b->state == 4) {                    /* enterrado na areia */
            boss_chase(b->phase ? 34 : 27, 1);
            if (g.frame % 8 == 0)
                burst(b->x, b->y - 1, 0xE8D8A8, 2, 16);
            if (--b->t <= 0) {
                boss_telegraph(0, 38);          /* vai emergir no heroina */
                b->x = clampf(boss_target_x(), 16, LW - 16);
                b->y = clampf(boss_target_y(), PLAY_Y + 16, PLAY_Y + PLAY_H - 10);
            }
        } else if (b->state == 1 && boss_pattern != 3) {  /* emergindo */
            if (g.frame % 5 == 0) burst(b->x, b->y - 2, 0xE8D8A8, 3, 24);
            if (--b->t <= 0) {
                b->telegraph = 0;
                b->state = 2; b->t = b->phase ? 300 : 260;
                boss_cd = 46;
                sfx(SFX_EXPLOSION);
                burst(b->x, b->y - 6, 0xE8D8A8, 24, 46);
                if (g.roll_t <= 0 && distf(b->x, b->y, g.px, g.py) < 18.0f) hurt_player(2, b->x, b->y);
            }
        } else if (b->state == 2) {             /* emerso: cospe cacos */
            boss_chase(10, 0);
            if (--boss_cd <= 0) {
                boss_choose_pattern(3, d);
                if (boss_pattern == 0) {
                    boss_fan(b->phase ? 7 : 5, 0.8f, 6, 112, 2);
                    sfx(SFX_GLASS);
                    boss_cd = boss_cd_base(100);
                } else if (boss_pattern == 1) {
                    int k;
                    for (k = 0; k < (b->phase ? 5 : 4); k++) {
                        float tx2 = clampf(boss_target_x() + (rng_float() - 0.5f) * 58.0f,
                                           12, LW - 12);
                        float ty2 = clampf(boss_target_y() + (rng_float() - 0.5f) * 42.0f,
                                           PLAY_Y + 12, PLAY_Y + PLAY_H - 8);
                        boss_falling(6, tx2, ty2, 2);
                    }
                    b->telegraph = 2;
                    b->telegraph_x = (int)boss_target_x(); b->telegraph_y = (int)boss_target_y();
                    sfx(SFX_GLASS);
                    boss_cd = boss_cd_base(115);
                } else {
                    /* telegrafa a investida: desvie p/ ele bater */
                    boss_telegraph(3, 42);
                    boss_pattern = 3; boss_last_pattern = 3;
                }
            }
            if (b->state == 2 && --b->t <= 0) {
                b->state = 4; b->t = b->phase ? 120 : 150;
                burst(b->x, b->y - 4, 0xE8D8A8, 18, 38);
            }
        }
        /* telegrafo da investida (state 1 com pattern 3) */
        if (b->state == 1 && boss_pattern == 3) {
            if (--b->t <= 0) {
                b->telegraph = 0;
                b->state = 8; b->t = 110;
                boss_angle = angle_to_player(b->x, b->y);
                sfx(SFX_DASH);
            }
        } else if (b->state == 8) {             /* investindo */
            float ox = b->x, oy = b->y;
            boss_move((float)cos((double)boss_angle) * 118.0f,
                      (float)sin((double)boss_angle) * 118.0f, 0);
            if (g.frame % 4 == 0) burst(b->x, b->y - 2, 0xE8D8A8, 2, 18);
            if ((fabsf(b->x - ox) < 0.05f && fabsf(b->y - oy) < 0.05f) ||
                --b->t <= 0) {
                /* bateu: boca aberta, vulneravel */
                b->state = 3; b->t = 300;
                sfx(SFX_EXPLOSION); sfx(SFX_GLASS);
                burst(b->x, b->y - 10, 0xFFE28A, 20, 44);
                shock.active = 1; shock.dmg_done = 0; shock.dmg = 2;
                shock.x = b->x; shock.y = b->y; shock.r = 6;
            }
        } else if (b->state == 3) {             /* boca aberta */
            if (g.frame % 16 == 0) burst(b->x, b->y - 12, 0xFFE28A, 2, 14);
            if (--b->t <= 0) {
                b->state = 4; b->t = b->phase ? 105 : 135;
                burst(b->x, b->y - 4, 0xE8D8A8, 16, 36);
            }
        }
        break;

    case BOSS_ECLIPSE:
        /* Rainha do Eclipse: luz vulneravel, sombra invulneravel com
         * clones, chuva de estrelas marcada e sino que a expoe */
        eclipse_cycle_t++;
        if (b->state == 0 || b->state == 6) {
            float want = 62.0f;
            if (d < want - 10) boss_chase(-25, 1);
            else if (d > want + 16) boss_chase(23, 1);
            else boss_move(-(boss_target_y() - b->y) / (d + 1) * 19,
                           (boss_target_x() - b->x) / (d + 1) * 19, 1);
            /* ciclo: luz -> sombra -> sino (vulneravel) -> luz */
            if (b->state == 0 && eclipse_cycle_t >= (b->phase ? 330 : 430)) {
                b->state = 6; eclipse_cycle_t = 0;
                sfx(SFX_TELEPORT);
                burst(b->x, b->y - 8, 0x4A3A7A, 22, 42);
                /* clones de sombra */
                {
                    int i, spawned = 0;
                    for (i = 0; i < MAX_ENEMIES && spawned < 2; i++) {
                        if (g.enemies[i].alive) continue;
                        spawn_enemy_far(EN_MAGE,
                                    clampf(b->x + (spawned ? 28 : -28), 14, LW - 14),
                                    clampf(b->y + 12, PLAY_Y + 14,
                                           PLAY_Y + PLAY_H - 10));
                        copy_enemy[i] = 1;
                        g.enemies[i].hp = 3;
                        en_aux[i] = 360;    /* vida apos o telegraph */
                        spawned++;
                    }
                }
            } else if (b->state == 6 &&
                       eclipse_cycle_t >= (b->phase ? 330 : 430)) {
                b->state = 3; b->t = 320; eclipse_cycle_t = 0;
                b->telegraph = 0;
                sfx(SFX_BELL);
                show_banner(TX_DOORS_OPEN, 90);
                burst(b->x, b->y - 12, 0xFFE28A, 26, 46);
            }
            if ((b->state == 0 || b->state == 6) && --boss_cd <= 0) {
                boss_choose_pattern(4, d);
                boss_telegraph(boss_pattern, b->phase ? 28 : 34);
                boss_aux = b->state;            /* lembra luz/sombra */
            }
        } else if (b->state == 1) {
            if (--b->t <= 0) {
                b->telegraph = 0;
                b->state = boss_aux == 6 ? 6 : 0;
                if (boss_pattern == 0) {        /* chuva de estrelas */
                    int k;
                    for (k = 0; k < (b->phase ? 7 : 5); k++) {
                        float tx2 = clampf(boss_target_x() + (rng_float() - 0.5f) * 66.0f,
                                           12, LW - 12);
                        float ty2 = clampf(boss_target_y() + (rng_float() - 0.5f) * 48.0f,
                                           PLAY_Y + 12, PLAY_Y + PLAY_H - 8);
                        boss_falling(6, tx2, ty2, 2);
                    }
                    b->telegraph = 2;
                    b->telegraph_x = (int)boss_target_x(); b->telegraph_y = (int)boss_target_y();
                    sfx(SFX_BEAM);
                    boss_cd = boss_cd_base(125);
                } else if (boss_pattern == 1) { /* orbes em leque */
                    boss_fan(b->phase ? 7 : 5, 0.85f, 2, 66, 2);
                    sfx(SFX_BEAM);
                    boss_cd = boss_cd_base(110);
                } else if (boss_pattern == 2) { /* teleporte + anel */
                    float a = rng_float() * 6.28318f;
                    int k;
                    burst(b->x, b->y - 8, 0xC89FE8, 16, 36);
                    b->x = clampf(boss_target_x() + (float)cos((double)a) * 62.0f, 16, LW - 16);
                    b->y = clampf(boss_target_y() + (float)sin((double)a) * 42.0f,
                                  PLAY_Y + 16, PLAY_Y + PLAY_H - 12);
                    burst(b->x, b->y - 8, 0xC89FE8, 16, 36);
                    sfx(SFX_TELEPORT);
                    for (k = 0; k < (b->phase ? 10 : 8); k++)
                        boss_shoot_angle(2, k * 6.28318f / (b->phase ? 10 : 8),
                                         52, 2);
                    boss_cd = boss_cd_base(130);
                } else {                        /* sino parcial: expoe ja */
                    b->state = 3; b->t = 200; eclipse_cycle_t = 0;
                    sfx(SFX_BELL);
                    burst(b->x, b->y - 12, 0xFFE28A, 20, 42);
                }
            }
        } else if (b->state == 3) {             /* sino tocou: vulneravel */
            boss_chase(8, 1);
            if (g.frame % 18 == 0) burst(b->x, b->y - 14, 0xFFE28A, 2, 14);
            if (--b->t <= 0) {
                b->state = 0; eclipse_cycle_t = 0;
                boss_cd = boss_cd_base(80);
            }
        }
        break;

    case BOSS_CORUJA:
        /* Coruja do Moinho: voando invulneravel; voos rasantes,
         * penas em leque, redemoinho de vento e pouso vulneravel.
         * Furia: segundo voo rasante encadeado e redemoinho que
         * puxa e depois empurra, com anel de penas. */
        if (b->state == 0) {
            float want = 58.0f;
            if (d < want - 10) boss_chase(-27, 1);
            else if (d > want + 16) boss_chase(29, 1);
            else boss_move(-(boss_target_y() - b->y) / (d + 1) * 21,
                           (boss_target_x() - b->x) / (d + 1) * 21, 1);
            if (--boss_cd <= 0) {
                boss_choose_pattern(4, d);
                boss_telegraph(boss_pattern, b->phase ? 32 : 40);
            }
        } else if (b->state == 1) {
            if (--b->t <= 0) {
                b->telegraph = 0;
                if (boss_pattern == 0) {        /* voo rasante */
                    b->state = 2; b->t = 34;
                    boss_angle = angle_to_player(b->x, b->y);
                    /* furia repete uma vez (boss_combo marca a 2a) */
                    boss_aux = (b->phase && !boss_combo) ? 1 : 0;
                    sfx(SFX_DASH);
                } else if (boss_pattern == 1) { /* penas em leque */
                    boss_fan(b->phase ? 7 : 5, 0.85f, 6, 98, 2);
                    sfx(SFX_ARROW);
                    b->state = 0; boss_cd = boss_cd_base(115);
                } else if (boss_pattern == 2) { /* redemoinho */
                    b->state = 6; b->t = b->phase ? 230 : 200;
                    boss_aux = 0;
                    sfx(SFX_DASH);
                } else {                        /* pousa e invoca */
                    int i, ghosts = 0, k;
                    b->state = 3; b->t = 300;
                    sfx(SFX_BELL);
                    burst(b->x, b->y - 8, 0xFFE28A, 16, 36);
                    for (i = 0; i < MAX_ENEMIES; i++)
                        if (g.enemies[i].alive &&
                            g.enemies[i].type == EN_FANTASMA) ghosts++;
                    if (ghosts < 2 && b->summon_cd <= 0) {
                        float sx2, sy2;
                        find_free_near(3, 3, &sx2, &sy2);
                        spawn_enemy_far(EN_FANTASMA, sx2, sy2);
                        b->summon_cd = 900;
                        sfx(SFX_TELEPORT);
                    }
                    for (k = 0; k < 4; k++) {
                        float tx2 = clampf(boss_target_x() +
                            (rng_float() - 0.5f) * 58.0f, 12, LW - 12);
                        float ty2 = clampf(boss_target_y() +
                            (rng_float() - 0.5f) * 42.0f,
                            PLAY_Y + 12, PLAY_Y + PLAY_H - 8);
                        boss_falling(6, tx2, ty2, 2);
                    }
                }
            }
        } else if (b->state == 2) {             /* voo rasante */
            boss_move((float)cos((double)boss_angle) * 138.0f,
                      (float)sin((double)boss_angle) * 138.0f, 1);
            if (g.frame % 3 == 0) burst(b->x, b->y - 6, 0xE8F4FF, 1, 10);
            if (--b->t <= 0) {
                if (boss_aux > 0) {             /* furia: segundo voo */
                    boss_aux = 0; boss_combo = 1;
                    boss_pattern = 0; boss_last_pattern = 0;
                    boss_telegraph(0, 30);
                } else {
                    boss_combo = 0;
                    b->state = 3; b->t = 250;   /* pousa: vulneravel */
                    burst(b->x, b->y - 4, 0xD8C8A8, 14, 34);
                }
            }
        } else if (b->state == 6) {             /* redemoinho de vento */
            boss_chase(14, 1);
            if (g.roll_t <= 0 && g.invis_t <= 0 && d < 78.0f && d > 8.0f) {
                /* furia puxa na 1a metade e empurra na 2a */
                float dir = (b->phase && b->t > 115) ? -1.0f : 1.0f;
                float nx = g.px + (g.px - b->x) / d * 26.0f * dir * DT +
                           (-(g.py - b->y) / d) * 18.0f * DT;
                float ny = g.py + (g.py - b->y) / d * 26.0f * dir * DT +
                           ((g.px - b->x) / d) * 18.0f * DT;
                if (can_stand_player(nx, g.py)) g.px = nx;
                if (can_stand_player(g.px, ny)) g.py = ny;
            }
            if (g.frame % 6 == 0)
                burst(b->x + (rng_float() - 0.5f) * 42.0f,
                      b->y - 4 + (rng_float() - 0.5f) * 24.0f,
                      0xE8F4FF, 2, 22);
            if (--boss_aux <= 0) {
                boss_fan(2, 0.45f, 6, 88, 2);
                boss_aux = b->phase ? 58 : 74;
            }
            if (--b->t <= 0) {
                if (b->phase) {
                    int k;
                    for (k = 0; k < 8; k++)
                        boss_shoot_angle(6, k * 6.28318f / 8.0f, 62, 2);
                }
                b->state = 3; b->t = 180;       /* pousa cansada */
            }
        } else if (b->state == 3) {             /* pousada: vulneravel */
            b->vx = b->vy = 0;
            if (g.frame % 18 == 0) burst(b->x, b->y - 12, 0xFFE28A, 2, 14);
            if (--b->t <= 0) {
                b->state = 0; boss_cd = boss_cd_base(78);
                boss_side_shift(18.0f);
                sfx(SFX_DASH);
            }
        }
        break;

    case BOSS_GUARDIAO:
        /* Guardiao da Alvorada: escudo de luz invulneravel que cai
         * com o sino, com os cristais do altar ou com projetil
         * devolvido; raios telegrafados, ondas de sino e lanca.
         * Furia: raios em cruz, sino duplo e lanca encadeada. */
        if (b->state == 0) {
            float want = 60.0f;
            if (d < want - 10) boss_chase(-24, 1);
            else if (d > want + 16) boss_chase(25, 1);
            else boss_move(-(boss_target_y() - b->y) / (d + 1) * 18,
                           (boss_target_x() - b->x) / (d + 1) * 18, 1);
            if (g.frame % 10 == 0)
                burst(b->x, b->y - 12, 0xFFE28A, 1, 12);
            if (--boss_cd <= 0) {
                boss_choose_pattern(4, d);
                boss_telegraph(boss_pattern, b->phase ? 30 : 38);
            }
        } else if (b->state == 1) {
            if (--b->t <= 0) {
                b->telegraph = 0;
                if (boss_pattern == 0) {        /* raios de luz */
                    b->state = 7; b->t = 6;
                    boss_aux = b->phase ? 7 : 5;
                } else if (boss_pattern == 1) { /* ondas de sino */
                    b->state = 6; b->t = b->phase ? 220 : 185;
                    boss_aux = 0;
                    sfx(SFX_BELL);
                } else if (boss_pattern == 2) { /* fulgor + invocacao */
                    int k;
                    for (k = 0; k < (b->phase ? 10 : 8); k++)
                        boss_shoot_angle(4, k * 6.28318f /
                                         (b->phase ? 10.0f : 8.0f), 58, 2);
                    sfx(SFX_BEAM);
                    if (b->phase && b->summon_cd <= 0) {
                        float sx2, sy2;
                        find_free_near(12, 3, &sx2, &sy2);
                        spawn_enemy_far(EN_FANTASMA, sx2, sy2);
                        b->summon_cd = 900;
                    }
                    boss_side_shift(20.0f);
                    b->state = 0; boss_cd = boss_cd_base(125);
                } else {                        /* lanca de luz */
                    b->state = 2; b->t = 42;
                    boss_angle = angle_to_player(b->x, b->y);
                    boss_aux = (b->phase && !boss_combo) ? 1 : 0;
                    sfx(SFX_DASH);
                }
            }
        } else if (b->state == 7) {             /* raios telegrafados */
            if (--b->t <= 0) {
                static const float off[7][2] = {
                    { 0, 0 }, { -26, 0 }, { 26, 0 }, { 0, -20 },
                    { 0, 20 }, { -26, -20 }, { 26, 20 }
                };
                int k = (b->phase ? 7 : 5) - boss_aux;
                float tx2 = clampf(boss_target_x() + off[k % 7][0],
                                   12, LW - 12);
                float ty2 = clampf(boss_target_y() + off[k % 7][1],
                                   PLAY_Y + 12, PLAY_Y + PLAY_H - 8);
                b->telegraph = 2;
                b->telegraph_x = (int)tx2; b->telegraph_y = (int)ty2;
                boss_falling(4, tx2, ty2, 2);
                sfx(SFX_BEAM);
                b->t = 16;
                if (--boss_aux <= 0) {
                    b->telegraph = 0;
                    b->state = 0; boss_cd = boss_cd_base(118);
                }
            }
        } else if (b->state == 6) {             /* sino: ondas */
            boss_chase(9, 1);
            if (--boss_aux <= 0) {
                shock.active = 1; shock.dmg_done = 0; shock.dmg = 2;
                shock.x = b->x; shock.y = b->y; shock.r = 6;
                boss_fan(b->phase ? 5 : 3, 0.6f, 4, 78, 2);
                sfx(SFX_BELL);
                boss_aux = b->phase ? 52 : 66;
            }
            if (--b->t <= 0) {
                /* o sino derruba o escudo: janela clara */
                b->state = 3; b->t = 290;
                sfx(SFX_BELL); sfx(SFX_GLASS);
                burst(b->x, b->y - 12, 0xFFE28A, 24, 46);
            }
        } else if (b->state == 2) {             /* lanca */
            float ox = b->x, oy = b->y;
            boss_move((float)cos((double)boss_angle) * 128.0f,
                      (float)sin((double)boss_angle) * 128.0f, 1);
            if (g.frame % 3 == 0) burst(b->x, b->y - 8, 0xFFE28A, 1, 12);
            if ((fabsf(b->x - ox) < 0.05f && fabsf(b->y - oy) < 0.05f) ||
                --b->t <= 0) {
                if (boss_aux > 0) {             /* furia: segunda lanca */
                    boss_aux = 0; boss_combo = 1;
                    boss_pattern = 3; boss_last_pattern = 3;
                    boss_telegraph(3, 30);
                } else {
                    boss_combo = 0;
                    b->state = 3; b->t = 215;   /* escudo cai */
                    sfx(SFX_GLASS);
                    burst(b->x, b->y - 10, 0xFFE28A, 20, 42);
                }
            }
        } else if (b->state == 3) {             /* sem escudo */
            boss_chase(7, 1);
            if (g.frame % 16 == 0) burst(b->x, b->y - 14, 0xFFE28A, 2, 14);
            if (--b->t <= 0) {
                b->state = 0; boss_cd = boss_cd_base(72);
                boss_side_shift(20.0f);
                sfx(SFX_BEAM);
                burst(b->x, b->y - 10, 0xFFE28A, 16, 38);
            }
        }
        break;
    case BOSS_PRISMA:
        /* Prisma, a Tecela: voa invulneravel tecendo fios de luz;
         * investida de cristal, leque de fragmentos, teleporte com
         * anel e invocacao de vagalumes; depois pousa no casulo
         * (state 3, vulneravel). Furia: investida dupla e anel maior. */
        if (b->state == 0) {
            float want = 56.0f;
            if (d < want - 10) boss_chase(-26, 1);
            else if (d > want + 16) boss_chase(28, 1);
            else boss_move(-(boss_target_y() - b->y) / (d + 1) * 20,
                           (boss_target_x() - b->x) / (d + 1) * 20, 1);
            if (g.frame % 9 == 0)
                burst(b->x, b->y - 10, 0xBFE8FF, 1, 12);
            if (--boss_cd <= 0) {
                boss_choose_pattern(4, d);
                boss_telegraph(boss_pattern, b->phase ? 30 : 38);
            }
        } else if (b->state == 1) {
            if (--b->t <= 0) {
                b->telegraph = 0;
                if (boss_pattern == 0) {        /* investida de cristal */
                    b->state = 2; b->t = 32;
                    boss_angle = angle_to_player(b->x, b->y);
                    boss_aux = (b->phase && !boss_combo) ? 1 : 0;
                    sfx(SFX_DASH);
                } else if (boss_pattern == 1) { /* leque de fragmentos */
                    boss_fan(b->phase ? 7 : 5, 0.9f, 6, 102, 2);
                    sfx(SFX_ARROW);
                    b->state = 3; b->t = 210;   /* pousa: vulneravel */
                    burst(b->x, b->y - 6, 0xBFE8FF, 14, 32);
                } else if (boss_pattern == 2) { /* teleporte + anel */
                    float a = rng_float() * 6.28318f;
                    int k, n = b->phase ? 12 : 8;
                    burst(b->x, b->y - 8, 0xBFE8FF, 16, 36);
                    b->x = clampf(boss_target_x() + (float)cos((double)a) * 60.0f, 16, LW - 16);
                    b->y = clampf(boss_target_y() + (float)sin((double)a) * 40.0f,
                                  PLAY_Y + 16, PLAY_Y + PLAY_H - 12);
                    burst(b->x, b->y - 8, 0xBFE8FF, 16, 36);
                    sfx(SFX_TELEPORT);
                    for (k = 0; k < n; k++)
                        boss_shoot_angle(6, k * 6.28318f / n, 56, 2);
                    b->state = 3; b->t = 190;
                } else {                        /* tece: invoca + cai cristal */
                    int i, flies = 0, k;
                    b->state = 3; b->t = 280;
                    sfx(SFX_BELL);
                    burst(b->x, b->y - 8, 0xFFE28A, 16, 36);
                    for (i = 0; i < MAX_ENEMIES; i++)
                        if (g.enemies[i].alive &&
                            g.enemies[i].type == EN_VAGALUME) flies++;
                    if (flies < 2 && b->summon_cd <= 0) {
                        float sx2, sy2;
                        find_free_near(3, 3, &sx2, &sy2);
                        spawn_enemy_far(EN_VAGALUME, sx2, sy2);
                        b->summon_cd = 900;
                        sfx(SFX_TELEPORT);
                    }
                    for (k = 0; k < 4; k++) {
                        float tx2 = clampf(boss_target_x() +
                            (rng_float() - 0.5f) * 56.0f, 12, LW - 12);
                        float ty2 = clampf(boss_target_y() +
                            (rng_float() - 0.5f) * 40.0f,
                            PLAY_Y + 12, PLAY_Y + PLAY_H - 8);
                        boss_falling(6, tx2, ty2, 2);
                    }
                }
            }
        } else if (b->state == 2) {             /* investindo */
            boss_move((float)cos((double)boss_angle) * 142.0f,
                      (float)sin((double)boss_angle) * 142.0f, 1);
            if (g.frame % 3 == 0) burst(b->x, b->y - 6, 0xBFE8FF, 1, 10);
            if (--b->t <= 0) {
                if (boss_aux > 0) {
                    boss_aux = 0; boss_combo = 1;
                    boss_pattern = 0; boss_last_pattern = 0;
                    boss_telegraph(0, 28);
                } else {
                    boss_combo = 0;
                    b->state = 3; b->t = 240;
                    burst(b->x, b->y - 4, 0xBFE8FF, 14, 34);
                }
            }
        } else if (b->state == 3) {             /* casulo: vulneravel */
            b->vx = b->vy = 0;
            if (g.frame % 16 == 0) burst(b->x, b->y - 12, 0xFFE28A, 2, 14);
            if (--b->t <= 0) {
                b->state = 0; boss_cd = boss_cd_base(76);
                boss_side_shift(18.0f);
                sfx(SFX_DASH);
            }
        }
        break;

    case BOSS_CORACAO:
        /* Coracao de Cristal: nucleo pulsante vulneravel, guarda
         * periodica (state 6, invulneravel + anel); leque de luz,
         * cristais cadentes telegrafados, investida e invocacao de
         * cristalinos. Furia: tudo mais rapido e anel duplo. */
        if (b->state == 0) {
            float want = 54.0f;
            if (d < want - 12) boss_chase(-20, 1);
            else if (d > want + 18) boss_chase(22, 1);
            else boss_move(-(boss_target_y() - b->y) / (d + 1) * 15,
                           (boss_target_x() - b->x) / (d + 1) * 15, 1);
            if (g.frame % 8 == 0)
                burst(b->x, b->y - 12, 0xFFD9E8, 1, 12);
            if (--boss_cd <= 0) {
                boss_choose_pattern(4, d);
                boss_telegraph(boss_pattern, b->phase ? 28 : 36);
            }
        } else if (b->state == 1) {
            if (--b->t <= 0) {
                b->telegraph = 0;
                if (boss_pattern == 0) {        /* leque de luz */
                    boss_fan(b->phase ? 9 : 7, 1.05f, 4, 96, 2);
                    sfx(SFX_BEAM);
                    b->state = 6; b->t = b->phase ? 130 : 160;
                    boss_aux = 0;
                } else if (boss_pattern == 1) { /* cristais cadentes */
                    b->state = 7; b->t = 6;
                    boss_aux = b->phase ? 8 : 6;
                } else if (boss_pattern == 2) { /* pulso de guarda */
                    int k, n = b->phase ? 14 : 10;
                    for (k = 0; k < n; k++)
                        boss_shoot_angle(6, k * 6.28318f / n, 60, 2);
                    sfx(SFX_GLASS);
                    if (b->phase && b->summon_cd <= 0) {
                        float sx2, sy2;
                        find_free_near(12, 8, &sx2, &sy2);
                        spawn_enemy_far(EN_CRISTALINO, sx2, sy2);
                        b->summon_cd = 1000;
                    }
                    b->state = 6; b->t = 170; boss_aux = 0;
                } else {                        /* investida do nucleo */
                    b->state = 2; b->t = 36;
                    boss_angle = angle_to_player(b->x, b->y);
                    boss_aux = (b->phase && !boss_combo) ? 1 : 0;
                    sfx(SFX_DASH);
                }
            }
        } else if (b->state == 2) {
            boss_move((float)cos((double)boss_angle) * 128.0f,
                      (float)sin((double)boss_angle) * 128.0f, 1);
            if (g.frame % 3 == 0) burst(b->x, b->y - 8, 0xFFD9E8, 1, 10);
            if (--b->t <= 0) {
                if (boss_aux > 0) {
                    boss_aux = 0; boss_combo = 1;
                    boss_pattern = 3; boss_last_pattern = 3;
                    boss_telegraph(3, 28);
                } else {
                    boss_combo = 0;
                    b->state = 3; b->t = 200;   /* cansado, exposto */
                    burst(b->x, b->y - 6, 0xFFE28A, 16, 36);
                }
            }
        } else if (b->state == 7) {             /* cristais telegrafados */
            if (--b->t <= 0) {
                float tx2 = clampf(boss_target_x() +
                    (rng_float() - 0.5f) * 52.0f, 12, LW - 12);
                float ty2 = clampf(boss_target_y() +
                    (rng_float() - 0.5f) * 38.0f,
                    PLAY_Y + 12, PLAY_Y + PLAY_H - 8);
                b->telegraph = 2;
                b->telegraph_x = (int)tx2; b->telegraph_y = (int)ty2;
                boss_falling(6, tx2, ty2, 2);
                sfx(SFX_BEAM);
                b->t = 15;
                if (--boss_aux <= 0) {
                    b->telegraph = 0;
                    b->state = 6; b->t = 140; boss_aux = 0;
                }
            }
        } else if (b->state == 6) {             /* guarda pulsante */
            boss_chase(9, 1);
            if (g.frame % 10 == 0)
                burst(b->x, b->y - 12, 0xBFE8FF, 2, 16);
            if (--b->t <= 0) {
                b->state = 0; boss_cd = boss_cd_base(70);
                sfx(SFX_BELL);
            }
        } else if (b->state == 3) {             /* cansado */
            b->vx = b->vy = 0;
            if (g.frame % 16 == 0) burst(b->x, b->y - 12, 0xFFE28A, 2, 14);
            if (--b->t <= 0) {
                b->state = 0; boss_cd = boss_cd_base(66);
                boss_side_shift(16.0f);
            }
        }
        break;
    default:
        break;
    }
}

/* ------------------------------------------------------- movimento */
static void locked_feedback(int lock) {
    if (g.frame - last_locked_frame < 150) return;
    last_locked_frame = g.frame;
    sfx(SFX_LOCKED);
    if (lock == 2 || lock == 3) show_banner(TX_DOORS_SEALED, 90);
}
/* tenta destravar porta de chave ao encostar empurrando */
static int try_unlock_key_door(int side) {
    const ExitDef *ex = exit_for_side(room_def(), side);
    if (ex->to < 0 || ex->lock != 1) return 0;
    if (flag_get(198 + ex->to) || (ex->flag >= 0 && flag_get(ex->flag)))
        return 1;
    if (g.keys > 0) {
        g.keys--;
        flag_set(198 + ex->to);
        if (ex->flag >= 0) flag_set(ex->flag);
        sfx(SFX_GATE);
        show_banner(TX_DOORS_OPEN, 100);
        burst(g.px, g.py - 8, 0xFFE28A, 10, 28);
        save_if_has();
        return 1;
    }
    locked_feedback(1);
    return 0;
}
static void start_transition(int side) {
    const RoomDef *r = room_def();
    const ExitDef *ex = exit_for_side(r, side);
    const RoomDef *nr;
    if (ex->to < 0 || ex->to >= ROOM_COUNT) return;
    nr = &ROOMS[ex->to];
    g.fade_next_room = ex->to;
    g.fade_entry = side;
    /* entra pelo lado oposto, alinhado a abertura de la */
    if (side == 0) {        /* foi p/ norte: entra pelo sul */
        g.fade_entry_x = door_lane_center(nr, 2);
        g.fade_entry_y = PLAY_Y + PLAY_H - 9;
    } else if (side == 2) {
        g.fade_entry_x = door_lane_center(nr, 0);
        g.fade_entry_y = PLAY_Y + 10;
    } else if (side == 1) { /* foi p/ leste: entra pelo oeste */
        g.fade_entry_x = 11;
        g.fade_entry_y = door_lane_center(nr, 3);
    } else {
        g.fade_entry_x = LW - 11;
        g.fade_entry_y = door_lane_center(nr, 1);
    }
    g.fade_dir = 1;
    g.fade_t = 0;
    sfx(SFX_CURSOR);
}
static void check_transition(void) {
    const RoomDef *r = room_def();
    int side = -1;
    if (g.px < 4.0f) side = 3;
    else if (g.px > LW - 4.0f) side = 1;
    else if (g.py < PLAY_Y + 4.0f) side = 0;
    else if (g.py > PLAY_Y + PLAY_H - 3.0f) side = 2;
    if (side < 0) return;
    {
        const ExitDef *ex = exit_for_side(r, side);
        float lane = door_lane_center(r, side);
        float perp = (side == 0 || side == 2) ? g.px : g.py;
        if (ex->to < 0 || fabsf(perp - lane) >= 14.0f) {
            g.px = clampf(g.px, 5, LW - 5);
            g.py = clampf(g.py, PLAY_Y + 5, PLAY_Y + PLAY_H - 4);
            return;
        }
        if (!lock_open(ex)) {
            if (ex->lock == 1 && try_unlock_key_door(side)) {
                start_transition(side);
                return;
            }
            locked_feedback(ex->lock);
            g.px = clampf(g.px, 6, LW - 6);
            g.py = clampf(g.py, PLAY_Y + 6, PLAY_Y + PLAY_H - 5);
            return;
        }
        start_transition(side);
    }
}
static void update_fade(void) {
    update_particles();
    if (g.fade_dir > 0) {
        g.fade_t++;
        if (g.fade_t >= 16) {
            g.fade_t = 16;
            g.fade_dir = -1;
            enter_room(g.fade_next_room, g.fade_entry_x, g.fade_entry_y,
                       ENTER_INTRO | ENTER_CHECKPOINT | ENTER_SEAL);
            g.mode = MODE_PLAY;
            music_for_context();
        }
    } else if (g.fade_dir < 0) {
        g.fade_t--;
        if (g.fade_t <= 0) {
            g.fade_t = 0;
            g.fade_dir = 0;
            maybe_trigger_intro();
        }
    }
}
/* Retorna 1 se interagiu (NPC/bau), 0 se nao havia alvo. */
static int interact(const Input *in) {
    const RoomDef *r = room_def();
    if (g.room == R_VILA &&
        distf(g.px, g.py, 55.0f, PLAY_Y + 70.0f) < 19.0f) {
        /* Dona Lina: apos o amanhecer, conta do ato 3 uma vez */
        if (flag_get(FL_GAME_BEATEN) && !flag_get(FL_ACT3_STARTED)) {
            flag_set(FL_ACT3_STARTED); flag_set(177); /* intro Trilha vista */
            save_if_has();
            start_dialog(DLG_LINA_ACT3, 0);
        } else {
            start_dialog(DLG_LINA, 0);
        }
        return 1;
    }
    if (r->npc != NPC_NONE && distf(g.px, g.py, npc_x, npc_y) < 19.0f) {
        int dlg = -1, shop = 1;
        switch (r->npc) {
        case NPC_LINA: dlg = DLG_LINA; shop = 0; break;
        case NPC_TOMAS:
            dlg = DLG_TOMAS;
            if (flag_get(FL_GAME_BEATEN) && !flag_get(FL_INT_TOMAS_ACT3)) {
                flag_set(FL_INT_TOMAS_ACT3);
                dlg = DLG_TOMAS_ACT3;
            }
            break;
        case NPC_MARINA:
            dlg = DLG_MARINA;
            if (flag_get(FL_GAME_BEATEN) && !flag_get(FL_INT_MARINA_ACT3)) {
                flag_set(FL_INT_MARINA_ACT3);
                dlg = DLG_MARINA_ACT3;
            }
            break;
        case NPC_BIA:
            dlg = DLG_BIA;
            if (flag_get(FL_BOSS_ECLIPSE) && !flag_get(FL_BOSS_GUARDIAO))
                dlg = DLG_BIA_GIRASSOL;
            break;
        case NPC_RUI:
            dlg = DLG_RUI;
            if (flag_get(FL_BOSS_ECLIPSE) && !flag_get(FL_BOSS_GUARDIAO))
                dlg = DLG_RUI_GIRASSOL;
            break;
        case NPC_OTTO: dlg = DLG_OTTO; break;
        case NPC_SORA:
            dlg = DLG_SORA; shop = 0;       /* so historia */
            if (flag_get(FL_BOSS_ECLIPSE) && !flag_get(FL_BOSS_GUARDIAO))
                dlg = DLG_SORA_GIRASSOL;
            flag_set(FL_SORA_STORY);
            break;
        default: break;
        }
        if (dlg >= 0) {
            const DialogDef *d = dialog_get(dlg);
            if (d && dialog_line_count(d) > 0) {
                if (shop) pending_shop = r->npc;
                start_dialog(dlg, 0);
            } else if (shop) {
                open_shop(r->npc);
            }
        } else if (shop) {
            open_shop(r->npc);
        }
        return 1;
    }
    {
        float d1 = (chest_tx >= 0 && !g.chest_opened_here)
            ? distf(g.px, g.py, chest_tx * TILE + 5.0f,
                    PLAY_Y + chest_ty * TILE + 5.0f) : 1e9f;
        float d2 = (chest2_tx >= 0 && !g.extra_chest_opened_here)
            ? distf(g.px, g.py, chest2_tx * TILE + 5.0f,
                    PLAY_Y + chest2_ty * TILE + 5.0f) : 1e9f;
        if (d2 < 20.0f && d2 <= d1) { open_extra_chest(); return 1; }
        if (d1 < 20.0f) { open_chest(); return 1; }
    }
    /* A = falar/interagir ou item (v11): sem alvo, usa o item */
    (void)in;
    return 0;
}
static void puzzle_timers(void) {
    const RoomDef *r = room_def();
    if (r->puzzle == PZ_TIMED_CRYSTAL && g.puzzle_t > 0) {
        /* nao fecha com o heroina sobre a grade */
        if (tile_at_px(g.px, g.py) != 'D') {
            g.puzzle_t--;
            if (g.puzzle_t == 0) { sfx(SFX_GATE); show_banner(TX_DOORS_SEALED, 70); }
        }
    }
    if (r->puzzle == PZ_TORCHES && !puzzle_done && g.torches_lit != 0) {
        if (--g.puzzle_t <= 0) {
            g.torches_lit = 0;
            sfx(SFX_CANCEL);
        }
    }
    if ((r->puzzle == PZ_COLOR_SEQ || r->puzzle == PZ_BELLS) &&
        !puzzle_done && g.puzzle_step > 0) {
        if (--g.puzzle_t <= 0) { g.puzzle_step = 0; sfx(SFX_CANCEL); }
    }
    if (r->puzzle == PZ_WIND) {
        wind_cycle = (wind_cycle + 1) % 240;
        g.wind_t = (!puzzle_done && wind_cycle >= 60 && wind_cycle < 180)
                       ? 120 : 0;
        if (!puzzle_done && (g.px > LW - 22.0f || g.py < PLAY_Y + 24.0f))
            solve_puzzle(0);
    }
    /* interruptor no escuro: pisar no botao acende */
    if (r->puzzle == PZ_DARK_SWITCH && !g.dark_lit &&
        tile_at_px(g.px, g.py) == 'O') {
        g.dark_lit = 1;
        sfx(SFX_SWITCH);
        solve_puzzle(0);
    }
    /* espelhos/placas: timeout folgado zera a sequencia */
    if ((r->puzzle == PZ_MIRROR_LIGHT || r->puzzle == PZ_WEIGHT_SEQ) &&
        !puzzle_done && g.puzzle_step > 0) {
        if (--g.puzzle_t <= 0) {
            g.puzzle_step = 0; g.puzzle_state = 0; g.torches_lit = 0;
            sfx(SFX_CANCEL);
        }
    }
    /* placas de peso: pisar na ordem do objetivo (norte, leste,
     * sul, oeste; leitura: norte=0, oeste=1, leste=2, sul=3).
     * So conta ao ENTRAR na placa; placa errada zera (sem softlock). */
    if (r->puzzle == PZ_WEIGHT_SEQ && !puzzle_done) {
        static const int seq[4] = { 0, 2, 3, 1 };
        int tx = (int)floor((double)(g.px / TILE));
        int ty = (int)floor((double)((g.py - PLAY_Y) / TILE));
        if (tile_at(tx, ty) == 'O') {
            int idx = index_of_char('O', tx, ty);
            if (g.puzzle_state != idx + 1) {
                g.puzzle_state = idx + 1;
                if (idx == seq[g.puzzle_step % 4]) {
                    g.puzzle_step++;
            show_toast(g.lang ? "Progress: %d of 4" : "Progresso: %d de 4", g.puzzle_step);
                    g.puzzle_t = 900;
                    g.torches_lit = (1 << g.puzzle_step) - 1;
                    sfx(SFX_BELL);
                    burst(g.px, g.py - 4, 0xFFE28A, 10, 28);
                    if (g.puzzle_step >= 4) solve_puzzle(1);
                } else {
                    g.puzzle_step = 0;
                    g.torches_lit = 0;
                    sfx(SFX_CANCEL);
                }
            }
        } else if (g.puzzle_state > 0 &&
                   !(g.n_blocks > 0 && tile_at_px(g.blocks[0].x,
                                                  g.blocks[0].y) == 'O')) {
            g.puzzle_state = 0;         /* saiu da placa: rearma */
        }
    }
    /* ---- puzzles do ato 3 ---- */
    if (!puzzle_done) {
        int pz = r->puzzle;
        if (pz == PZ_TIDE) {
            if (--g.puzzle_t <= 0) {
                g.puzzle_state = g.puzzle_state ? 0 : 1;
                g.puzzle_t = 300;           /* 5s baixa / 5s alta */
                sfx(SFX_SPLASH);
            }
        } else if (pz == PZ_LIGHT_SHADOW) {
            if (--g.puzzle_t <= 0) {
                g.puzzle_state = g.puzzle_state ? 0 : 1;
                g.puzzle_t = 360;           /* 6s luz / 6s sombra */
                sfx(SFX_SWITCH);
            }
        } else if (pz == PZ_BELL_ECLIPSE && g.puzzle_step > 0) {
            if (--g.puzzle_t <= 0) { g.puzzle_step = 0; sfx(SFX_CANCEL); }
        }
        /* botao pisado resolve os puzzles de travessia */
        if (tile_at_px(g.px, g.py) == 'O' &&
            (pz == PZ_HOOK_POST || pz == PZ_DASH_GAP ||
             pz == PZ_HAMMER_STAKE || pz == PZ_LANTERN_DARK ||
             pz == PZ_ICE_SLIDE || pz == PZ_TIDE || pz == PZ_MIRAGE ||
             (pz == PZ_LIGHT_SHADOW && g.puzzle_state == 1))) {
            if (pz == PZ_LANTERN_DARK) g.dark_lit = 1;
            sfx(SFX_SWITCH);
            solve_puzzle(1);
        }
        /* chegar a grade de saida = travessia feita (sem softlock:
         * a grade abre ao alcanca-la tendo atravessado a sala) */
        if (!puzzle_done &&
            (pz == PZ_HOOK_POST || pz == PZ_DASH_GAP ||
             pz == PZ_ICE_SLIDE || pz == PZ_TIDE || pz == PZ_MIRAGE ||
             pz == PZ_LANTERN_DARK || pz == PZ_HAMMER_STAKE)) {
            const ExitDef *ex[4] = { &r->exit_n, &r->exit_e,
                                     &r->exit_s, &r->exit_w };
            int side;
            for (side = 0; side < 4; side++) {
                float lane, perp;
                int near_edge;
                if (ex[side]->to < 0 || ex[side]->lock != 2) continue;
                lane = door_lane_center(r, side);
                perp = (side == 0 || side == 2) ? g.px : g.py;
                near_edge = (side == 3 && g.px < 20.0f) ||
                            (side == 1 && g.px > LW - 20.0f) ||
                            (side == 0 && g.py < PLAY_Y + 20.0f) ||
                            (side == 2 && g.py > PLAY_Y + PLAY_H - 20.0f);
                if (near_edge && fabsf(perp - lane) < 16.0f &&
                    distf(g.px, g.py, entry_x, entry_y) > 34.0f) {
                    if (pz == PZ_LANTERN_DARK) g.dark_lit = 1;
                    solve_puzzle(1);
                    break;
                }
            }
        }
        /* gelo fino do ato 3: sem botas, racha se ficar parado */
        if (pz == PZ_ICE_SLIDE && !g.has_item[ITEM_ICE_BOOTS] &&
            tile_at_px(g.px, g.py) == 'I' && !g.pmoving) {
            if (++ice_crack_t > 110) {
                ice_crack_t = 0;
                sfx(SFX_GLASS);
                burst(g.px, g.py, 0xBFE8FF, 16, 34);
                g.px = entry_x; g.py = entry_y;
                pvx = pvy = 0;
                g.invuln_t = 0;
                hurt_player(1, g.px, g.py + 8);
            }
        } else {
            ice_crack_t = 0;
        }
    }
    if ((g.powers & POW_ECLIPSE) || lantern_on || has_luz_alvorada())
        g.dark_lit = 1;
    /* tocha acende ao encostar tambem */
    {
        int tx = (int)floor((double)(g.px / TILE));
        int ty = (int)floor((double)((g.py - PLAY_Y) / TILE));
        int dx, dy;
        for (dy = -1; dy <= 1; dy++)
            for (dx = -1; dx <= 1; dx++) {
                if (tile_at(tx + dx, ty + dy) != '!') continue;
                if (distf(g.px, g.py, (tx + dx) * TILE + 5.0f,
                          PLAY_Y + (ty + dy) * TILE + 5.0f) < 11.0f)
                    hit_tile(tx + dx, ty + dy, SRC_SWORD);
            }
    }
}
/* corpo de inimigo/chefe sobreposto ao ponto (p/ fim do rolamento) */
static int player_overlaps_body(float x, float y) {
    int i;
    for (i = 0; i < MAX_ENEMIES; i++) {
        Enemy *e = &g.enemies[i];
        if (!e->alive || e->state == ENEMY_STATE_SPAWNING) continue;
        if (e->type == EN_LEEVER && e->state == 0) continue;
        if (distf(x, y, e->x, e->y) < 10.0f) return 1;
    }
    if (g.boss.alive && g.boss.state != 4 &&
        distf(x, y, g.boss.x, g.boss.y) < 14.0f)
        return 1;
    return 0;
}
/* Rolamento atravessa inimigos/chefes sem colidir nem tomar dano
 * (esquiva). Se terminar sobreposto a um corpo, empurra o heroina
 * p/ o ponto livre mais proximo (parede/agua/abismo/bloco/NPC
 * continuam bloqueando via can_stand_player), sem dano e com uma
 * graca curta p/ nao apanhar no frame seguinte. */
static void resolve_roll_overlap(void) {
    float best_x = g.px, best_y = g.py, best_score = 1e18f;
    float r;
    int a, found = 0;
    if (!player_overlaps_body(g.px, g.py)) return;
    for (r = 2.0f; r <= 38.0f; r += 2.0f) {
        for (a = 0; a < 24; a++) {
            float ang = a * 0.261799f;      /* 15 graus */
            float cx = g.px + (float)cos((double)ang) * r;
            float cy = g.py + (float)sin((double)ang) * r;
            float dot, score;
            if (!can_stand_player(cx, cy)) continue;
            if (player_overlaps_body(cx, cy)) continue;
            dot = (cx - g.px) * g.roll_vx + (cy - g.py) * g.roll_vy;
            score = r - (dot > 0 ? 3.0f : 0.0f);  /* prefere p/ frente */
            if (score < best_score) {
                best_score = score; best_x = cx; best_y = cy; found = 1;
            }
        }
        if (found && r > best_score + 4.0f) break;
    }
    if (found) { g.px = best_x; g.py = best_y; }
    if (g.invuln_t < 30) g.invuln_t = 30;
    burst(g.px, g.py + 2, 0xD8C8A8, 6, 20);
}
static void update_play(const Input *in) {
    Input filtered;
    float dx = 0, dy = 0, speed, nx, ny;
    /* v15: botao que fechou o dialogo continua engolido ate soltar */
    if (dialog_swallow) {
        dialog_swallow &= in->held;
        if (dialog_swallow) {
            filtered = *in;
            filtered.held &= ~dialog_swallow;
            filtered.pressed &= ~dialog_swallow;
            filtered.released &= ~dialog_swallow;
            in = &filtered;
        }
    }
    int dir = -1;
    int was_rolling = g.roll_t > 0;
    if (g.invuln_t > 0) g.invuln_t--;
    if (g.hurt_t > 0) g.hurt_t--;
    if (g.item_cd > 0) g.item_cd--;
    if (g.atk_t > 0) g.atk_t--;
    if (g.spin_t > 0) g.spin_t--;
    if (g.atk_buffer > 0) g.atk_buffer--;
    if (g.message_t > 0) g.message_t--;
    if (g.toast_t > 0) g.toast_t--;
    if (g.dash_cd > 0) g.dash_cd--;
    if (g.roll_cd > 0) g.roll_cd--;
    if (g.push_t > 0) g.push_t--;
    if (g.glass_cd > 0) g.glass_cd--;
    if (g.invis_t > 0) {
        g.invis_t--;
        if (g.invis_t == 0) {           /* acabou: entra a recarga */
            g.invis_t = 1;              /* end_invisibility exige > 0 */
            end_invisibility();
        }
    } else if (g.invis_cd > 0) g.invis_cd--;
    if (slow_t > 0) slow_t--;
    g.since_hurt_t++;
    /* v16: brilhinhos no ar da sala com segredo nao descoberto —
     * espalhados pela sala inteira, nunca concentrados na parede */
    if (g.secret_hint_t > 0) {
        g.secret_hint_t--;
        if (!room_secret_undiscovered(room_def())) g.secret_hint_t = 0;
        else if ((g.frame % 7) == 0) {
            int i;
            for (i = 0; i < MAX_PARTICLES; i++) {
                Particle *p = &g.parts[i];
                static const int SC[3] = { 0xFFD94A, 0xFFF6D8, 0x9FE8FF };
                if (p->alive) continue;
                p->alive = 1; p->t = 0; p->life = 46 + rng_range(26);
                p->color = SC[rng_range(3)];
                p->x = 14.0f + rng_float() * (LW - 28);
                p->y = PLAY_Y + 12.0f + rng_float() * (PLAY_H - 24);
                p->vx = (rng_float() - 0.5f) * 7.0f;
                p->vy = -9.0f - rng_float() * 6.0f;
                break;
            }
        }
    }

    if (in->pressed & BTN_START) {
        g.pause_sel = 0;
        g.mode = MODE_PAUSE; g.mode_t = 0;
        sfx(SFX_CURSOR);
        return;
    }
    if (in->pressed & BTN_SELECT) {
        /* v16: Select abre o mapa (Select+Start continua salvando
         * e saindo, tratado no main antes do game_update) */
        open_map(0);
        return;
    }
    if (in->pressed & BTN_L) {
        /* v16: L so troca a flecha; R so defende (sem dupla funcao) */
        arrow_type = (arrow_type + 1) % 3;
        sfx(SFX_CURSOR);
        show_banner(arrow_type == 1 ? TX_FIRE_ARROWS :
                    arrow_type == 2 ? TX_ICE_ARROWS : TX_ARROWS, 80);
    }
    /* ---- controles v11 (confirmados pelo Robson) ----
     * Y espada/giro; A item e falar/interagir/confirmar (contexto:
     * perto de NPC/bau interage, senao usa o item); B rolar/esquivar
     * (e cancelar/voltar nos menus); X trocar item; L troca a
     * flecha, R defende com o escudo (segurar); Start pause,
     * Select abre o mapa, Select+Start salva e sai. */
    g.defending = ((in->held & BTN_R) && g.roll_t <= 0 &&
                   g.dash_t <= 0 && hook_pull_t <= 0) ? 1 : 0;
    if (in->pressed & BTN_X) switch_item(1);
    if (!(in->held & BTN_Y)) charge_blocked = 0;

    if ((in->pressed & BTN_A) && g.roll_t <= 0) {
        if (!interact(in) && !g.defending) use_item(in);
    }
    if (g.mode != MODE_PLAY) return;    /* dialogo/loja/bau/mensagem */

    /* B: rolamento/esquiva na direcao do D-pad (ou a que encara),
     * invencivel durante, cooldown curto anti-spam. Nao atravessa
     * parede/agua/abismo (colisao normal de andar, ver movimento). */
    if ((in->pressed & BTN_B) && g.roll_t <= 0 && g.roll_cd <= 0 &&
        g.dash_t <= 0 && hook_pull_t <= 0 && g.knock_t <= 0 &&
        g.spin_t <= 0) {
        float ax = 0, ay = 0, inv;
        if (in->held & BTN_LEFT) ax -= 1;
        if (in->held & BTN_RIGHT) ax += 1;
        if (in->held & BTN_UP) ay -= 1;
        if (in->held & BTN_DOWN) ay += 1;
        if (ax == 0 && ay == 0) {
            ax = (float)DIR_X[g.pdir]; ay = (float)DIR_Y[g.pdir];
        }
        if (fabsf(ax) > fabsf(ay)) g.pdir = ax > 0 ? 3 : 2;
        else if (fabsf(ay) > fabsf(ax)) g.pdir = ay > 0 ? 0 : 1;
        inv = (ax != 0 && ay != 0) ? 0.7071f : 1.0f;
        g.roll_vx = ax * inv * (g.crystal_boots ? 168.0f : 148.0f);
        g.roll_vy = ay * inv * (g.crystal_boots ? 168.0f : 148.0f);
        g.roll_t = g.crystal_boots ? 20 : 16;   /* Botas: mais longe */
        /* Vento Calmo: recarga do rolamento bem menor */
        g.roll_cd = has_vento_calmo() ? 18 : 34;
        g.atk_t = 0; g.atk_buffer = 0; g.charge_t = 0;
        g.defending = 0;
        sfx(SFX_ROLL);
        burst(g.px, g.py + 2, 0xD8C8A8, 7, 24);   /* poeira */
    }

    /* espada no Y: toque corta (de cima p/ baixo); segurar com
     * Giro carrega; soltar gira. Defendendo/rolando nao ataca. */
    if ((in->pressed & BTN_Y) && !g.defending && g.roll_t <= 0) {
        if (g.atk_t == 0 && g.spin_t == 0) start_swing();
        else g.atk_buffer = 8;
    } else if (g.atk_buffer > 0 && g.atk_t == 0 && g.spin_t == 0 &&
               !g.defending && g.roll_t <= 0) {
        start_swing();
    }
    if ((in->held & BTN_Y) && (g.powers & POW_GIRO) && !charge_blocked &&
        g.spin_t == 0 && !g.defending && g.roll_t <= 0) {
        g.charge_t++;
        if (g.charge_t == 30) sfx(SFX_CHARGE);
        if (g.charge_t > 90) g.charge_t = 90;
    }
    if (in->released & BTN_Y) {
        if ((g.powers & POW_GIRO) && g.charge_t >= 30 && !charge_blocked &&
            !g.defending && g.roll_t <= 0)
            start_spin();
        g.charge_t = 0;
    }
    sword_hit_checks();
    if (g.mode != MODE_PLAY) return;    /* puzzle resolvido -> mensagem */

    /* direcao desejada (8 direcoes) */
    if (in->held & BTN_LEFT) dx -= 1;
    if (in->held & BTN_RIGHT) dx += 1;
    if (in->held & BTN_UP) dy -= 1;
    if (in->held & BTN_DOWN) dy += 1;
    if (dx != 0 && dy != 0) { dx *= 0.7071f; dy *= 0.7071f; }
    if (g.roll_t > 0) {
        dir = g.pdir;                   /* rolando: direcao travada */
        g.pmoving = 1;
        g.panim++;
    } else if (dx != 0 || dy != 0) {
        if (fabsf(dx) > fabsf(dy)) dir = dx > 0 ? 3 : 2;
        else if (fabsf(dy) > fabsf(dx)) dir = dy > 0 ? 0 : 1;
        else dir = g.pdir;
        g.pdir = dir;
        g.pmoving = 1;
        g.panim++;
    } else {
        g.pmoving = 0;
    }
    speed = PLAYER_SPEED * (slow_t > 0 ? 0.55f : 1.0f);
    if (g.charge_t >= 30) speed *= 0.72f;
    if (g.defending) speed *= 0.45f;    /* escudo levantado: devagar */

    /* funil de porta: alinha ao centro da abertura ao se aproximar */
    {
        const RoomDef *r = room_def();
        int side = -1;
        if (dx < 0 && g.px < 26) side = 3;
        else if (dx > 0 && g.px > LW - 26) side = 1;
        else if (dy < 0 && g.py < PLAY_Y + 26) side = 0;
        else if (dy > 0 && g.py > PLAY_Y + PLAY_H - 26) side = 2;
        if (side >= 0 && exit_for_side(r, side)->to >= 0) {
            float lane = door_lane_center(r, side);
            if (side == 0 || side == 2) {
                float ddx = clampf(lane - g.px, -42.0f * DT, 42.0f * DT);
                if (fabsf(lane - g.px) < 15.0f && can_stand_player(g.px + ddx, g.py))
                    g.px += ddx;
            } else {
                float ddy = clampf(lane - g.py, -42.0f * DT, 42.0f * DT);
                if (fabsf(lane - g.py) < 15.0f && can_stand_player(g.px, g.py + ddy))
                    g.py += ddy;
            }
            /* porta trancada: destrava com chave ou avisa */
            if (!lock_open(exit_for_side(r, side)) &&
                ((side == 3 && g.px < 13) || (side == 1 && g.px > LW - 13) ||
                 (side == 0 && g.py < PLAY_Y + 13) ||
                 (side == 2 && g.py > PLAY_Y + PLAY_H - 13))) {
                if (exit_for_side(r, side)->lock == 1)
                    try_unlock_key_door(side);
                else
                    locked_feedback(exit_for_side(r, side)->lock);
            }
        }
    }

    /* velocidade: gelo desliza (botas de gelo nao escorregam) */
    if (tile_at_px(g.px, g.py) == 'I' && !g.has_item[ITEM_ICE_BOOTS]) {
        pvx += (dx * speed - pvx) * 0.06f;
        pvy += (dy * speed - pvy) * 0.06f;
    } else {
        pvx = dx * speed;
        pvy = dy * speed;
    }
    /* vento: rajadas empurram p/ leste; pilar a oeste abriga */
    if (room_def()->puzzle == PZ_WIND && !puzzle_done && g.wind_t != 0 &&
        !(g.powers & POW_MARES)) {
        int sheltered = 0, tx, ty;
        ty = (int)floor((double)((g.py - PLAY_Y) / TILE));
        for (tx = (int)floor((double)(g.px / TILE)) - 1; tx >= 0; tx--) {
            if (tile_at(tx, ty) == 'P' && g.px - (tx * TILE + 5.0f) < 34.0f)
                sheltered = 1;
            if (tile_at(tx, ty) == '#') break;
        }
        if (!sheltered) pvx += 27.0f;
        if (g.frame % 7 == 0)
            burst(g.px - 14, g.py - 8 + (rng_float() - 0.5f) * 16.0f,
                  0xE8F4FF, 1, 6);
    }
    /* correnteza da mare alta empurra (Passo das Mares e imune) */
    if (room_def()->puzzle == PZ_TIDE && !puzzle_done &&
        g.puzzle_state == 1 && !(g.powers & POW_MARES)) {
        pvx += 20.0f;
        if (g.frame % 8 == 0)
            burst(g.px - 12, g.py - 4 + (rng_float() - 0.5f) * 12.0f,
                  0x9FE8FF, 1, 8);
    }
    /* rolamento manda na velocidade (colisao normal: nao voa) */
    if (g.roll_t > 0) {
        g.roll_t--;
        pvx = g.roll_vx; pvy = g.roll_vy;
        if (g.frame % 3 == 0)
            burst(g.px, g.py + 3, 0xD8C8A8, 1, 12);   /* poeira */
        /* Passo de Cristal: fragmentos atras da Sofia ferem */
        if (((g.powers & POW_PASSO_CRISTAL) ||
             flag_get(FL_POWER_PASSO_CRISTAL)) && (g.frame % 6) == 0)
            spawn_proj(6, g.px - g.roll_vx * 0.04f,
                       g.py - 4 - g.roll_vy * 0.04f,
                       -g.roll_vx * 0.35f, -g.roll_vy * 0.35f,
                       1, 2, 26);
        if (g.roll_t == 0) {
            burst(g.px, g.py + 2, 0xD8C8A8, 5, 20);
            /* graca pos-rolamento (v13): esquiva generosa;
             * Vento Calmo aumenta a graca */
            {
                int grace = has_vento_calmo() ? 30 : 16;
                if (g.invuln_t < grace) g.invuln_t = grace;
            }
        }
    } else if (g.dash_t > 0) {
        g.dash_t--;
        pvx = g.dash_vx; pvy = g.dash_vy;
        if (g.frame % 3 == 0) burst(g.px, g.py - 6, 0xE8F4FF, 1, 10);
    } else if (hook_pull_t > 0) {
        float d = distf(g.px, g.py, hook_pull_x, hook_pull_y);
        hook_pull_t--;
        g.hook_t = hook_pull_t;
        g.hook_x = hook_pull_x; g.hook_y = hook_pull_y - 5.0f;
        if (d < 15.0f) {
            hook_pull_t = 0; g.hook_t = 0;
            pvx = pvy = 0;
        } else {
            pvx = (hook_pull_x - g.px) / d * 185.0f;
            pvy = (hook_pull_y - g.py) / d * 185.0f;
            if (g.invuln_t < 8) g.invuln_t = 8;
        }
    } else if (dash_grace > 0) {
        /* dash acabou sobre o vao: segue o embalo ou cai */
        pvx = g.dash_vx * 0.62f; pvy = g.dash_vy * 0.62f;
    }
    /* knockback */
    if (g.knock_t > 0 && g.dash_t <= 0 && hook_pull_t <= 0 &&
        g.roll_t <= 0) {
        g.knock_t--;
        pvx = g.knock_vx; pvy = g.knock_vy;
        g.knock_vx *= 0.86f; g.knock_vy *= 0.86f;
    }

    /* mover eixo a eixo (deslize em parede) + empurrar bloco;
     * dash/gancho atravessam vao e agua */
    {
        int flying = (g.dash_t > 0 || hook_pull_t > 0 || dash_grace > 0);
        nx = g.px + pvx * DT;
        if (nx != g.px) {
            if (flying ? can_stand_dash(nx, g.py)
                       : can_stand_player(nx, g.py)) {
            g.px = nx;
        } else if ((dir == 2 || dir == 3) && g.roll_t <= 0) {
            int i, pushed = 0;
            for (i = 0; i < g.n_blocks; i++) {
                if (fabsf(nx - g.blocks[i].x) < 8.5f &&
                    fabsf(g.py - g.blocks[i].y) < 7.5f) {
                    if (try_push_block(i, dir)) { pushed = 1; g.push_t = 8; }
                    break;
                }
            }
            if (pushed && can_stand_player(nx, g.py)) g.px = nx;
            else if (pushed) g.px += pvx * DT * 0.55f;
            }
        }
        ny = g.py + pvy * DT;
        if (ny != g.py) {
            if (flying ? can_stand_dash(g.px, ny)
                       : can_stand_player(g.px, ny)) {
            g.py = ny;
        } else if ((dir == 0 || dir == 1) && g.roll_t <= 0) {
            int i, pushed = 0;
            for (i = 0; i < g.n_blocks; i++) {
                if (fabsf(g.px - g.blocks[i].x) < 8.5f &&
                    fabsf(ny - g.blocks[i].y) < 7.5f) {
                    if (try_push_block(i, dir)) { pushed = 1; g.push_t = 8; }
                    break;
                }
            }
            if (pushed && can_stand_player(g.px, ny)) g.py = ny;
            else if (pushed) g.py += pvy * DT * 0.55f;
            }
        }
    }
    if (was_rolling && g.roll_t <= 0) resolve_roll_overlap();
    /* fim do dash sobre vao/agua: embalo curto, depois cai e volta */
    {
        char under = tile_at_px(g.px, g.py);
        int over_gap = (under == ' ') ||
                       (under == '~' && !water_walkable() &&
                        !tile_altered((int)(g.px / TILE),
                                      (int)((g.py - PLAY_Y) / TILE)));
        if (g.dash_t <= 0 && hook_pull_t <= 0 && over_gap &&
            (dash_grace > 0 || ((g.dash_vx != 0 || g.dash_vy != 0) &&
             g.dash_cd > 34))) {
            dash_grace++;
            if (dash_grace > 20) {
                dash_grace = 0;
                g.dash_vx = g.dash_vy = 0;
                sfx(SFX_SPLASH);
                burst(g.px, g.py, 0x9FE8FF, 14, 32);
                g.px = dash_start_x; g.py = dash_start_y;
                pvx = pvy = 0;
                g.invuln_t = 0;
                hurt_player(1, g.px, g.py + 8);
            }
        } else if (!over_gap) {
            dash_grace = 0;
        }
    }
    /* encostar no bau empurrando abre (principal ou extra) */
    if (g.roll_t <= 0 && (dx != 0 || dy != 0)) {
        int k;
        for (k = 0; k < 2; k++) {
            int ctx = k ? chest2_tx : chest_tx;
            int cty = k ? chest2_ty : chest_ty;
            float cx, cy, ddx, ddy, d;
            if (ctx < 0) continue;
            if (k ? g.extra_chest_opened_here : g.chest_opened_here)
                continue;
            cx = ctx * TILE + 5.0f; cy = PLAY_Y + cty * TILE + 5.0f;
            ddx = cx - g.px; ddy = cy - g.py;
            d = distf(g.px, g.py, cx, cy);
            if (d < 14.0f && d > 0.1f && (dx * ddx + dy * ddy) / d > 0.55f) {
                if (k) open_extra_chest(); else open_chest();
                return;
            }
        }
    }
    /* grade/parede rachada a frente: aviso */
    if (dir >= 0 && (dx != 0 || dy != 0)) {
        float ax = g.px + DIR_X[dir] * 8.0f, ay = g.py + DIR_Y[dir] * 8.0f;
        char c = tile_at_px(ax, ay);
        if (c == 'D' && !gate_open()) locked_feedback(2);
        else if (c == 'X' && !cracked_open()) locked_feedback(4);
    }

    check_transition();
    if (g.fade_dir != 0) return;
    puzzle_timers();
    if (g.mode != MODE_PLAY) return;
    update_blocks();
    update_enemies();
    if (g.mode != MODE_PLAY) return;
    update_boss();
    if (g.mode != MODE_PLAY) return;
    update_projs();
    update_pickups();
    update_particles();
    mare_update();
}

/* ------------------------------------------------------- menus/estados */
/* acoes: 0 continuar 1 ng+ 2 novo 3 opcoes 4 crepusculo 5 arena
 * 6 creditos. Lista (menu_sel): sem save [novo, opcoes, creditos];
 * com save [continuar, ng+, novo, opcoes, creditos]; zerado
 * [continuar, ng+, novo, crepusculo, arena, opcoes, creditos].
 * Render espelha esta lista. */
static int title_beaten(void) {
    return flag_get(FL_GAME_BEATEN) || flag_get(255) ||
           flag_get(FL_BOSS_ESPELHO);
}
static int title_menu_count(void) {
    if (!g.has_save) return 4;
    return title_beaten() ? 8 : 6;
}
static int title_menu_action(int sel) {
    if (!g.has_save)
        return sel == 0 ? 2 : sel == 1 ? 3 : sel == 2 ? 7 : 6;
    if (!title_beaten())
        return sel < 3 ? sel : sel == 3 ? 3 : sel == 4 ? 7 : 6;
    switch (sel) {
    case 0: return 0;
    case 1: return 1;
    case 2: return 2;
    case 3: return 4;               /* Modo Crepusculo */
    case 4: return 5;               /* Arena dos Chefes */
    case 5: return 3;               /* opcoes */
    case 6: return 7;               /* como jogar */
    default: return 6;              /* creditos */
    }
}
static void leave_to_title(void) {
    if (g.arena && arena_saved_valid) {
        memcpy(&g, &arena_saved, sizeof g);
        arena_saved_valid = 0;
    } else if (g.twilight) {
        /* guarda o crepusculo e volta a campanha normal no titulo */
        slot_from_game(&tw_slot);
        if (flag_get(FL_BOSS_ECLIPSE) || flag_get(FL_BOSS_GUARDIAO)) {
            /* marca o meta tambem no slot normal */
            normal_slot.flags[FL_TWILIGHT_BEATEN >> 3] |=
                (unsigned char)(1 << (FL_TWILIGHT_BEATEN & 7));
        }
        g.twilight = 0;
        if (normal_slot.valid) slot_to_game(&normal_slot);
        g.twilight = 0;
    }
    g.arena = 0;
    g.menu_sel = 0;
    g.mode = MODE_TITLE; g.mode_t = 0;
    g.fade_dir = 0; g.fade_t = 0;
    save_game();
    set_music(MUS_TITLE);
}
static void start_twilight(void) {
    float sx, sy;
    int lang = g.lang, mv = g.music_vol, sv = g.sfx_vol;
    int meta_twilight = flag_get(FL_TWILIGHT_BEATEN);
    int meta_arena = flag_get(FL_ARENA_CLEARED);
    slot_from_game(&normal_slot);   /* normal fica guardada */
    if (tw_slot.valid &&
        !((tw_slot.flags[FL_BOSS_CORACAO >> 3] >>
           (FL_BOSS_CORACAO & 7)) & 1)) {
        /* continua o crepusculo em andamento (inclusive apos a
         * Eclipse, p/ alcancar a ala Girassol no crepusculo) */
        slot_to_game(&tw_slot);
        g.twilight = 1; g.arena = 0;
        g.lang = lang; g.music_vol = mv; g.sfx_vol = sv;
        g.has_save = 1;
        if (g.hp_half <= 0) g.hp_half = g.max_hp_half;
        enter_room(g.resume_valid ? g.resume_room : g.checkpoint_room,
                   g.resume_valid ? g.resume_x : g.checkpoint_x,
                   g.resume_valid ? g.resume_y : g.checkpoint_y,
                   ENTER_INTRO | ENTER_SEAL);
        if (g.resume_valid) g.pdir = g.resume_dir;
        g.mode = MODE_PLAY; g.mode_t = 0;
        music_for_context();
        maybe_trigger_intro();
        maybe_girassol_aviso();
        return;
    }
    /* crepusculo novo: campanha remixada do zero, com cronometro */
    memset(&g, 0, sizeof g);
    g.lang = lang; g.music_vol = mv; g.sfx_vol = sv;
    g.twilight = 1;
    g.max_hp_half = START_MAX_HP_HALF; g.hp_half = START_MAX_HP_HALF;
    g.selected = -1; g.reward_power = -1; g.message_id = -1;
    g.dialog_id = -1;
    g.room = R_VILA; g.checkpoint_room = R_VILA;
    g.rng = 0xC0EC11u;
    g.has_save = 1;
    flag_set(FL_GAME_BEATEN);
    if (meta_twilight) flag_set(FL_TWILIGHT_BEATEN);
    if (meta_arena) flag_set(FL_ARENA_CLEARED);
    lantern_on = 0; arrow_type = 0;
    reset_runtime_statics();
    pending_intro = -1; pending_final = 0; pending_shop = -1;
    room_spawn_pos(&sx, &sy);
    g.checkpoint_x = sx; g.checkpoint_y = sy;
    g.resume_room = R_VILA; g.resume_x = sx; g.resume_y = sy;
    g.resume_dir = 0; g.resume_valid = 1;
    enter_room(R_VILA, sx, sy, ENTER_INTRO);
    pending_intro = -1; pending_seal_msg = 0;   /* remix: sem intro */
    g.mode = MODE_PLAY; g.mode_t = 0;
    save_game();
    music_for_context();
}
static void start_arena(void) {
    float sx, sy;
    memcpy(&arena_saved, &g, sizeof g);
    arena_saved_valid = 1;
    g.arena = 1; g.twilight = 0;
    g.arena_boss_idx = 0;
    g.hp_half = g.max_hp_half;      /* entra curado */
    g.temp_heart_half = 0;
    room_spawn_pos(&sx, &sy);
    /* spawn da arena: centro livre da sala da arena */
    g.room = R_ARENA;
    room_spawn_pos(&sx, &sy);
    enter_room(R_ARENA, sx, sy, ENTER_SEAL);
    pending_intro = -1; pending_final = 0;
    g.mode = MODE_MESSAGE; g.mode_t = 0;
    g.message_id = TX_ARENA; g.message_t = 110;
    music_for_context();
}
static void update_title(const Input *in) {
    int n = title_menu_count();
    g.title_t++;
    if (g.menu_sel >= n) g.menu_sel = n - 1;
    if (g.menu_sel < 0) g.menu_sel = 0;
    if (in->pressed & BTN_UP) { g.menu_sel = (g.menu_sel + n - 1) % n; sfx(SFX_CURSOR); }
    if (in->pressed & BTN_DOWN) { g.menu_sel = (g.menu_sel + 1) % n; sfx(SFX_CURSOR); }
    if (in->pressed & (BTN_A | BTN_START)) {
        int act = title_menu_action(g.menu_sel);
        sfx(SFX_CONFIRM);
        if (act == 0) game_continue();
        else if (act == 1) game_new(1);
        else if (act == 2) game_new(0);
        else if (act == 4) start_twilight();
        else if (act == 5) start_arena();
        else if (act == 6) {
            g.credits_page = 0; g.mode = MODE_CREDITS_MENU; g.mode_t = 0;
        }
        else if (act == 7) {
            g.credits_page = 0; g.mode = MODE_HOWTO; g.mode_t = 0;
        }
        else { g.options_sel = 0; g.mode = MODE_OPTIONS; g.mode_t = 0; }
    }
}
/* Como jogar (v16): 2 paginas de controles, A avanca, B volta */
static void update_howto(const Input *in) {
    update_particles();
    if (in->pressed & BTN_B) {
        sfx(SFX_CANCEL);
        g.mode = MODE_TITLE; g.mode_t = 0;
        set_music(MUS_TITLE);
        return;
    }
    if (in->pressed & (BTN_A | BTN_START | BTN_RIGHT | BTN_DOWN)) {
        sfx(SFX_CURSOR);
        if (g.credits_page >= 1) {
            g.mode = MODE_TITLE; g.mode_t = 0;
            set_music(MUS_TITLE);
        } else g.credits_page++;
    } else if (in->pressed & (BTN_LEFT | BTN_UP)) {
        if (g.credits_page > 0) { g.credits_page--; sfx(SFX_CURSOR); }
    }
}
/* Creditos do menu principal (v12): 5 paginas, A avanca, B volta */
static void update_credits_menu(const Input *in) {
    update_particles();
    if (in->pressed & BTN_B) {
        sfx(SFX_CANCEL);
        g.mode = MODE_TITLE; g.mode_t = 0;
        set_music(MUS_TITLE);
        return;
    }
    if (in->pressed & (BTN_A | BTN_START | BTN_RIGHT | BTN_DOWN)) {
        sfx(SFX_CURSOR);
        if (g.credits_page >= 4) {
            g.mode = MODE_TITLE; g.mode_t = 0;
            set_music(MUS_TITLE);
        } else g.credits_page++;
    } else if (in->pressed & (BTN_LEFT | BTN_UP)) {
        if (g.credits_page > 0) { g.credits_page--; sfx(SFX_CURSOR); }
    }
}
static void update_options(const Input *in) {
    if (in->pressed & BTN_UP) { g.options_sel = (g.options_sel + 3) % 4; sfx(SFX_CURSOR); }
    if (in->pressed & BTN_DOWN) { g.options_sel = (g.options_sel + 1) % 4; sfx(SFX_CURSOR); }
    if (in->pressed & (BTN_LEFT | BTN_RIGHT)) {
        int d = (in->pressed & BTN_RIGHT) ? 1 : -1;
        if (g.options_sel == 0) g.music_vol = clampi(g.music_vol + d, 0, 3);
        else if (g.options_sel == 1) g.sfx_vol = clampi(g.sfx_vol + d, 0, 3);
        else if (g.options_sel == 2) g.lang = g.lang ? 0 : 1;
        if (!quiet) audio_set_volumes(g.music_vol, g.sfx_vol);
        sfx(SFX_CURSOR);
    }
    if ((in->pressed & BTN_A) && g.options_sel == 2) {
        g.lang = g.lang ? 0 : 1;
        sfx(SFX_CONFIRM);
    }
    if (((in->pressed & BTN_A) && g.options_sel == 3) || (in->pressed & BTN_B)) {
        sfx(SFX_CANCEL);
        save_if_has();
        g.mode = MODE_TITLE; g.mode_t = 0;
        set_music(MUS_TITLE);
    }
}
static void update_story(const Input *in) {
    if (in->pressed & BTN_B) {
        sfx(SFX_CANCEL);
        start_after_story();
    } else if (in->pressed & (BTN_A | BTN_START)) {
        sfx(SFX_CONFIRM);
        g.story_page++;
        if (g.story_page >= 4) start_after_story();
    }
}
static void update_dialog(const Input *in) {
    const DialogDef *d;
    int total;
    update_particles();
    dialog_age++;
    d = dialog_get(g.dialog_id);
    total = utf8_count(dialog_line_text(d, g.dialog_line));
    /* efeito digitando: ~2 caracteres por frame (rapido, sem travar) */
    if (g.dialog_chars < total) {
        g.dialog_chars += 2;
        if (g.dialog_chars > total) g.dialog_chars = total;
    }
    /* qualquer botao de acao avanca; os primeiros frames sao guarda
     * contra o aperto que abriu o dialogo / mash entre falas */
    if (dialog_age < 7) return;
    if (in->pressed & DIALOG_ADVANCE_BTNS) {
        int n;
        sfx(SFX_CURSOR);
        if (g.dialog_chars < total) {   /* 1o aperto completa a fala */
            g.dialog_chars = total;
            dialog_age = 0;
            return;
        }
        n = dialog_line_count(d);
        g.dialog_line++;
        g.dialog_chars = 0;
        dialog_age = 0;
        if (g.dialog_line >= n) {
            /* engole o que estiver segurado: nao vaza p/ o jogo */
            dialog_swallow = in->held & DIALOG_ADVANCE_BTNS;
            if (dialog_swallow & BTN_Y) charge_blocked = 1;
            dialog_finish();
        }
    }
}
/* lojas: shop_sel = indice da lista do NPC (ultimo = sair).
 * Tomas:    curar8 flechas10 bombas12 pocao25 escudo-reforcado50 sair
 * Marina:   curar8 flechas10 bombas12 pocao25 pocao-grande40
 *           flechas-fogo30 flechas-gelo30 sair
 * Bia:      espada-longa300 escudo-aco180 curar8 sair
 * Otto:     bolsa150/400 escudo-espelhado250 coracao-temp20 isca10
 *           pocao-grande40 flechas-fogo30 flechas-gelo30 sair
 * Rui:      trocar-isca(->50 rupias) pescar10 sair
 * Render espelha listas/precos. Sem comprar duplicado inutil. */
static int shop_count(int npc) {
    switch (npc) {
    case NPC_MARINA: case NPC_OTTO: return 8;
    case NPC_BIA: return 4;
    case NPC_RUI: return 3;
    default: return 6;              /* Tomas */
    }
}
static int shop_price(int npc, int sel) {
    switch (npc) {
    case NPC_BIA: {
        static const int pr[4] = { 300, 180, 8, 0 };
        return pr[clampi(sel, 0, 3)];
    }
    case NPC_RUI: {
        static const int pr[3] = { 0, 10, 0 };
        return pr[clampi(sel, 0, 2)];
    }
    case NPC_OTTO: {
        static const int pr[8] = { 150, 250, 20, 10, 40, 30, 30, 0 };
        if (sel == 0 && g.rupee_bag == 1) return 400;
        return pr[clampi(sel, 0, 7)];
    }
    case NPC_MARINA: {
        static const int pr[8] = { 8, 10, 12, 25, 40, 30, 30, 0 };
        return pr[clampi(sel, 0, 7)];
    }
    default: {
        static const int pr[6] = { 8, 10, 12, 25, 50, 0 };
        return pr[clampi(sel, 0, 5)];
    }
    }
}
static int shop_full(int npc, int sel) {
    if (npc == NPC_BIA) {
        if (sel == 0) return g.sword_level > 0;
        if (sel == 1) return g.shield_level >= 1;
        if (sel == 2) return g.hp_half >= g.max_hp_half;
        return 0;
    }
    if (npc == NPC_RUI) {
        if (sel == 0) return g.bait <= 0;
        return 0;
    }
    if (npc == NPC_OTTO) {
        switch (sel) {
        case 0: return g.rupee_bag >= 2;
        case 1: return g.shield_level >= 2;
        case 2: return g.temp_heart_half >= 4;
        case 3: return g.bait >= 9;
        case 4: return g.potions_big >= 3;
        case 5: return g.fire_arrows >= 30;
        case 6: return g.ice_arrows >= 30;
        default: return 0;
        }
    }
    if (npc == NPC_MARINA) {
        switch (sel) {
        case 0: return g.hp_half >= g.max_hp_half;
        case 1: return g.arrows >= 99;
        case 2: return g.bombs >= 30;
        case 3: return g.potions >= 3;
        case 4: return g.potions_big >= 3;
        case 5: return g.fire_arrows >= 30;
        case 6: return g.ice_arrows >= 30;
        default: return 0;
        }
    }
    switch (sel) {                  /* Tomas */
    case 0: return g.hp_half >= g.max_hp_half;
    case 1: return g.arrows >= 99;
    case 2: return g.bombs >= 30;
    case 3: return g.potions >= 3;
    case 4: return g.shield_level >= 1;
    default: return 0;
    }
}
static void shop_apply(int npc, int sel) {
    if (npc == NPC_BIA) {
        if (sel == 0) {
            g.sword_level = 1; flag_set(FL_BIA_SWORD);
            show_banner(TX_SWORD_LONG, 110);
        } else if (sel == 1) {
            g.shield_level = 1; g.shield_reinforced = 1;
            flag_set(FL_BIA_SHIELD);
            show_banner(TX_SHIELD_STEEL, 110);
        } else heal_player(g.max_hp_half);
        return;
    }
    if (npc == NPC_RUI) {
        if (sel == 0) {             /* troca isca por rupias */
            g.bait--;
            flag_set(FL_RUI_TRADE);
            add_rupees(50);
            show_banner(TX_GOT_ITEM, 100);
        } else {                    /* pescaria: premio surpresa */
            int roll = rng_range(100);
            flag_set(FL_RUI_TRADE);
            if (roll < 40) { add_rupees(30); show_banner(TX_GOT_ITEM, 100); }
            else if (roll < 60) {
                g.temp_heart_half = clampi(g.temp_heart_half + 2, 0, 4);
                show_banner(TX_TEMP_HEART, 110);
            } else if (roll < 80) {
                g.arrows = clampi(g.arrows + 10, 0, 99);
                if (g.has_item[ITEM_BOW]) show_banner(TX_ARROWS, 100);
                else { add_rupees(15); show_banner(TX_GOT_ITEM, 100); }
            } else {
                heal_player(4);
                show_banner(TX_HEAL, 100);
            }
        }
        return;
    }
    if (npc == NPC_OTTO) {
        switch (sel) {
        case 0: g.rupee_bag++; show_banner(TX_RUPEE_BAG, 110); break;
        case 1:
            g.shield_level = 2; g.shield_reinforced = 1;
            show_banner(TX_SHIELD_MIRROR, 110);
            break;
        case 2:
            g.temp_heart_half = clampi(g.temp_heart_half + 2, 0, 4);
            show_banner(TX_TEMP_HEART, 110);
            break;
        case 3: g.bait++; show_banner(TX_BAIT, 100); break;
        case 4:
            g.potions_big++; g.has_item[ITEM_POTION] = 1;
            show_banner(TX_POTION_BIG, 110);
            break;
        case 5:
            g.fire_arrows = clampi(g.fire_arrows + 5, 0, 30);
            show_banner(TX_FIRE_ARROWS, 100);
            break;
        case 6:
            g.ice_arrows = clampi(g.ice_arrows + 5, 0, 30);
            show_banner(TX_ICE_ARROWS, 100);
            break;
        default: break;
        }
        return;
    }
    /* Tomas / Marina */
    switch (sel) {
    case 0: heal_player(g.max_hp_half); show_banner(TX_HEAL, 90); break;
    case 1: g.arrows = clampi(g.arrows + 10, 0, 99); break;
    case 2:
        give_item(ITEM_BOMB);
        g.bombs = clampi(g.bombs + 5, 0, 30);
        break;
    case 3:
        g.potions++;
        g.has_item[ITEM_POTION] = 1;
        if (g.selected < 0) g.selected = ITEM_POTION;
        break;
    case 4:
        if (npc == NPC_MARINA) {
            g.potions_big++; g.has_item[ITEM_POTION] = 1;
            show_banner(TX_POTION_BIG, 110);
        } else {
            g.shield_level = 1; g.shield_reinforced = 1;
            show_banner(TX_SHIELD_ITEM, 100);
        }
        break;
    case 5:
        g.fire_arrows = clampi(g.fire_arrows + 5, 0, 30);
        show_banner(TX_FIRE_ARROWS, 100);
        break;
    case 6:
        g.ice_arrows = clampi(g.ice_arrows + 5, 0, 30);
        show_banner(TX_ICE_ARROWS, 100);
        break;
    default: break;
    }
}
static void shop_buy(int sel) {
    int npc = g.shop_npc;
    int price = shop_price(npc, sel);
    if (shop_full(npc, sel)) {
        sfx(SFX_LOCKED);
        show_banner(TX_FULL, 110);
        return;
    }
    if (g.rupees < price) {
        sfx(SFX_LOCKED);
        show_banner(TX_NO_RUPEES, 110);
        return;
    }
    g.rupees -= price;
    shop_apply(npc, sel);
    sfx(SFX_PICKUP);
    if (g.message_t <= 0) show_banner(TX_GOT_ITEM, 80);
    save_if_has();
}
static void update_shop(const Input *in) {
    int n = shop_count(g.shop_npc);
    if (g.message_t > 0) g.message_t--;
    if (g.shop_sel >= n) g.shop_sel = n - 1;
    if (in->pressed & BTN_UP) { g.shop_sel = (g.shop_sel + n - 1) % n; sfx(SFX_CURSOR); }
    if (in->pressed & BTN_DOWN) { g.shop_sel = (g.shop_sel + 1) % n; sfx(SFX_CURSOR); }
    if (in->pressed & BTN_B) {
        sfx(SFX_CANCEL);
        g.mode = MODE_PLAY; g.mode_t = 0;
        return;
    }
    if (in->pressed & BTN_A) {
        if (g.shop_sel >= n - 1) {
            sfx(SFX_CANCEL);
            g.mode = MODE_PLAY; g.mode_t = 0;
        } else {
            shop_buy(g.shop_sel);
        }
    }
}
static int map_from_pause = 0;
static void open_map(int from_pause) {
    map_from_pause = from_pause;
    g.map_cx = MAP_X[g.room];
    g.map_cy = MAP_Y[g.room];
    g.mode = MODE_MAP; g.mode_t = 0;
    sfx(SFX_CONFIRM);
}
static int map_repeat_t = 0;
static void update_map(const Input *in) {
    int dx = 0, dy = 0;
    if (in->pressed & (BTN_B | BTN_START | BTN_SELECT)) {
        sfx(SFX_CANCEL);
        g.mode = map_from_pause ? MODE_PAUSE : MODE_PLAY;
        g.mode_t = 0;
        return;
    }
    if (in->pressed & BTN_A) {      /* centraliza na Sofia */
        g.map_cx = MAP_X[g.room];
        g.map_cy = MAP_Y[g.room];
        sfx(SFX_CURSOR);
        return;
    }
    if (in->pressed & BTN_LEFT) dx = -1;
    else if (in->pressed & BTN_RIGHT) dx = 1;
    else if (in->pressed & BTN_UP) dy = -1;
    else if (in->pressed & BTN_DOWN) dy = 1;
    else if (in->held & (BTN_LEFT | BTN_RIGHT | BTN_UP | BTN_DOWN)) {
        if (++map_repeat_t >= 10) {
            map_repeat_t = 0;
            if (in->held & BTN_LEFT) dx = -1;
            else if (in->held & BTN_RIGHT) dx = 1;
            else if (in->held & BTN_UP) dy = -1;
            else dy = 1;
        }
    } else map_repeat_t = 0;
    if (dx || dy) {
        int nx = clampi(g.map_cx + dx, 0, 29);
        int ny = clampi(g.map_cy + dy, 0, 7);
        if (nx != g.map_cx || ny != g.map_cy) {
            g.map_cx = nx; g.map_cy = ny;
            sfx(SFX_CURSOR);
        }
    }
}
static void update_pause(const Input *in) {
    if (in->pressed & BTN_SELECT) { open_map(1); return; }
    if (in->pressed & BTN_UP) { g.pause_sel = (g.pause_sel + 3) % 4; sfx(SFX_CURSOR); }
    if (in->pressed & BTN_DOWN) { g.pause_sel = (g.pause_sel + 1) % 4; sfx(SFX_CURSOR); }
    if (in->pressed & (BTN_START | BTN_B)) {
        sfx(SFX_CANCEL);
        g.mode = MODE_PLAY; g.mode_t = 0;
        return;
    }
    if (in->pressed & BTN_A) {
        if (g.pause_sel == 0) {
            sfx(SFX_CONFIRM);
            g.mode = MODE_PLAY; g.mode_t = 0;
        } else if (g.pause_sel == 1) {
            open_map(1);
        } else if (g.pause_sel == 2) {
            if (g.music_vol > 0) { prev_music_vol = g.music_vol; g.music_vol = 0; }
            else g.music_vol = prev_music_vol > 0 ? prev_music_vol : 2;
            if (!quiet) audio_set_volumes(g.music_vol, g.sfx_vol);
            sfx(SFX_CONFIRM);
            save_if_has();
        } else {
            /* menu principal: o Continuar volta de onde parou
             * (v14, ponto exato capturado no save); o checkpoint de
             * morte tambem acompanha, exceto em chefe selado/arena.
             * O objetivo da sala atual fica disponivel p/ o pause
             * do render; nada de objetivo fixo no rodape. */
            if (!g.arena && !(g.boss.alive && g.boss.sealed)) {
                g.checkpoint_room = g.room;
                g.checkpoint_x = g.px; g.checkpoint_y = g.py;
            }
            sfx(SFX_CONFIRM);
            leave_to_title();
        }
    }
}
static void update_reward(const Input *in) {
    update_particles();
    if (g.message_t > 0) g.message_t--;
    if ((g.reward_power >= REWARD_CHEST_BASE &&
         (g.mode_t > 210 ||
          (g.mode_t > 20 && (in->pressed & (BTN_A | BTN_B))))) ||
        (g.reward_power < REWARD_CHEST_BASE &&
         g.mode_t > 45 && (in->pressed & (BTN_A | BTN_B)))) {
        sfx(SFX_CONFIRM);
        save_game();
        if (g.reward_power >= REWARD_CHEST_BASE) {
            /* apresentacao de bau: fecha e volta ao jogo */
            g.reward_power = -1;
            g.mode = MODE_PLAY; g.mode_t = 0;
            music_for_context();
        } else if (g.reward_power == 7) {
            /* Eclipse vencida: final estendido -> creditos */
            g.reward_power = -1;
            g.boss.sealed = 0;
            g.credits_t = 0;
            g.mode = MODE_CREDITS; g.mode_t = 0;
            save_game();
            set_music(MUS_ENDING);
        } else {
            g.reward_power = -1;
            show_message(TX_DOORS_OPEN);
        }
    }
}
static void update_credits(const Input *in) {
    update_particles();
    g.credits_t++;
    if (g.frame % 14 == 0)
        burst(20 + rng_float() * 120, PLAY_Y + 14 + rng_float() * 40,
              0xFFD94A, 6, 30);
    if (g.credits_t > 90 &&
        (in->pressed & (BTN_A | BTN_B | BTN_START))) {
        sfx(SFX_CONFIRM);
        /* estatisticas (tempo/kills/mortes/timer) ficam em g p/ o
         * render; sair volta ao titulo sem apagar campanha/slot */
        if (g.twilight) {
            leave_to_title();
        } else {
            g.has_save = 1;
            save_game();
            g.menu_sel = 0;
            g.mode = MODE_TITLE; g.mode_t = 0;
            set_music(MUS_TITLE);
        }
    }
}
static void update_gameover(const Input *in) {
    update_particles();
    if (g.mode_t < 30) return;
    if (in->pressed & (BTN_UP | BTN_DOWN)) {
        g.menu_sel = g.menu_sel ? 0 : 1;
        sfx(SFX_CURSOR);
    }
    if (in->pressed & (BTN_A | BTN_B | BTN_START)) {
        sfx(SFX_CONFIRM);
        if (g.menu_sel == 0) {
            g.hp_half = g.max_hp_half;
            if (g.arena) {
                float sx, sy;
                g.arena_boss_idx = 0;   /* arena recomeca do primeiro */
                g.room = R_ARENA;
                room_spawn_pos(&sx, &sy);
                enter_room(R_ARENA, sx, sy, ENTER_SEAL);
                pending_intro = -1;
                g.mode = MODE_PLAY; g.mode_t = 0;
                music_for_context();
            } else {
                enter_room(g.checkpoint_room, g.checkpoint_x,
                           g.checkpoint_y, ENTER_INTRO | ENTER_SEAL);
                g.mode = MODE_PLAY; g.mode_t = 0;
                music_for_context();
                maybe_trigger_intro();
            }
        } else {
            leave_to_title();
        }
    }
}
static void update_ending(const Input *in) {
    update_particles();
    if (g.frame % 12 == 0)
        burst(20 + rng_float() * 120, PLAY_Y + 14 + rng_float() * 40,
              0xFFD94A, 6, 30);
    if (g.mode_t > 60 && (in->pressed & (BTN_A | BTN_B | BTN_START))) {
        sfx(SFX_CONFIRM);
        g.has_save = 1;                 /* NG+/ato 3/Crepusculo/Arena */
        if (!g.twilight) flag_set(FL_GAME_BEATEN);
        save_game();
        g.menu_sel = 0;
        g.mode = MODE_TITLE; g.mode_t = 0;
        set_music(MUS_TITLE);
    }
}
static void update_message(const Input *in) {
    update_particles();
    if (g.message_t > 0) g.message_t--;
    if (g.message_t <= 0 || (g.mode_t > 12 && (in->pressed & (BTN_A | BTN_B)))) {
        g.mode = MODE_PLAY; g.mode_t = 0;
        music_for_context();
    }
}
void game_update(const Input *in) {
    Input empty;
    if (!in) { empty.held = empty.pressed = empty.released = 0; in = &empty; }
    g.frame++;
    g.mode_t++;
    if (g.mode == MODE_PLAY || g.mode == MODE_DIALOG || g.mode == MODE_SHOP)
        g.play_frames++;
    if (g.twilight && g.mode == MODE_PLAY)
        g.timer_frames++;               /* cronometro do crepusculo */
    if (g.fade_dir != 0 && g.mode == MODE_PLAY) { update_fade(); return; }
    switch (g.mode) {
    case MODE_TITLE: update_title(in); break;
    case MODE_OPTIONS: update_options(in); break;
    case MODE_CREDITS_MENU: update_credits_menu(in); break;
    case MODE_HOWTO: update_howto(in); break;
    case MODE_STORY: update_story(in); break;
    case MODE_PLAY: update_play(in); break;
    case MODE_DIALOG: update_dialog(in); break;
    case MODE_SHOP: update_shop(in); break;
    case MODE_PAUSE: update_pause(in); break;
    case MODE_MAP: update_map(in); break;
    case MODE_REWARD: update_reward(in); break;
    case MODE_GAMEOVER: update_gameover(in); break;
    case MODE_ENDING: update_ending(in); break;
    case MODE_MESSAGE: update_message(in); break;
    case MODE_CREDITS: update_credits(in); break;
    default: g.mode = MODE_TITLE; break;
    }
}

/* ------------------------------------------------------- debug */
void game_debug_goto(int room) {
    float sx, sy;
    int old_suppress = suppress_save;
    suppress_save = 1;
    g.room = clampi(room, 0, ROOM_COUNT - 1);
    room_spawn_pos(&sx, &sy);
    if (g.max_hp_half < START_MAX_HP_HALF) g.max_hp_half = START_MAX_HP_HALF;
    if (g.hp_half <= 0) g.hp_half = g.max_hp_half;
    enter_room(g.room, sx, sy, ENTER_SEAL);
    pending_intro = -1; pending_final = 0; pending_seal_msg = 0;
    g.mode = MODE_PLAY; g.mode_t = 0;
    g.fade_dir = 0; g.fade_t = 0;
    music_for_context();
    suppress_save = old_suppress;
}
void game_debug_give_all(void) {
    int i;
    static const int pow_flags[12] = {
        FL_POWER_GIRO, FL_POWER_PEDRA, FL_POWER_LUZ, FL_POWER_MARE,
        FL_POWER_REFLEXO, FL_POWER_MARES, FL_POWER_VIDRO, FL_POWER_ECLIPSE,
        FL_POWER_VENTO_CALMO, FL_POWER_LUZ_ALVORADA,
        FL_POWER_PASSO_CRISTAL, FL_POWER_AURORA_ETERNA
    };
    for (i = 0; i < ITEM_COUNT; i++) g.has_item[i] = 1;
    g.arrows = 99; g.bombs = 30; g.potions = 3; g.keys = 9;
    g.rupees = 500;
    g.powers = POW_ALL;
    for (i = 0; i < 12; i++) flag_set(pow_flags[i]);
    g.shield_reinforced = 1;
    g.shield_level = 3;
    g.crystal_boots = 1;
    g.sword_level = 1;
    g.rupee_bag = 2;
    g.potions_big = 3; g.fire_arrows = 30; g.ice_arrows = 30;
    g.bait = 9; g.temp_heart_half = 4;
    g.secret_blade = 1;
    if (g.max_hp_half < 20) g.max_hp_half = 20;
    g.hp_half = g.max_hp_half;
    g.selected = ITEM_BOOMERANG;
}
void game_debug_set_mode(int mode) {
    g.mode = clampi(mode, MODE_TITLE, MODE_CREDITS_MENU);
    g.mode_t = 0;
    if (g.mode == MODE_TITLE) g.menu_sel = 0;
    if (g.mode == MODE_OPTIONS) g.options_sel = 0;
    if (g.mode == MODE_CREDITS_MENU) g.credits_page = 0;
    if (g.mode == MODE_PAUSE) g.pause_sel = 0;
    if (g.mode == MODE_SHOP) g.shop_sel = 0;
    if (g.mode == MODE_STORY) g.story_page = 0;
    music_for_context();
}

/* ------------------------------------------------------- selftest */
static void test_step(int held, int pressed, int released) {
    Input in;
    in.held = held; in.pressed = pressed; in.released = released;
    game_update(&in);
}
static void test_check(int cond, const char *name, char *buf, int cap,
                       int *len, int *fails) {
    *len = appendf(buf, cap, *len, "%s %s\n", cond ? "OK  " : "FALHA", name);
    if (!cond) (*fails)++;
}
static void test_boss_setup(int boss) {
    game_new(0);
    enter_room(R_VILA, 55, PLAY_Y + 60, 0);
    g.mode = MODE_PLAY;
    memset(g.enemies, 0, sizeof g.enemies);
    memset(g.projs, 0, sizeof g.projs);
    reset_runtime_statics();
    memset(&g.boss, 0, sizeof g.boss);
    g.boss.boss = boss;
    g.boss.alive = 1;
    g.boss.max_hp = BOSS_HP[boss] * 2;
    g.boss.hp = g.boss.max_hp;
    g.boss.x = 112; g.boss.y = PLAY_Y + 42;
    g.boss.sealed = 1;
    g.boss.state = 0;
    boss_cd = 1; boss_pattern = 3; boss_aux = 0;
    eclipse_cycle_t = 0;
    g.hp_half = g.max_hp_half;
    g.invuln_t = 0;
}
int game_selftest(char *buf, int cap) {
    static Game saved;
    static CampaignSlot saved_tw, saved_normal;
    static char ser[4096];
    int saved_arena_valid, saved_lantern, saved_arrow;
    int len = 0, fails = 0, i, n;
    float sx, sy;
    if (!buf || cap < 256) return 1;
    buf[0] = 0;
    memcpy(&saved, &g, sizeof g);
    saved_tw = tw_slot; saved_normal = normal_slot;
    saved_arena_valid = arena_saved_valid;
    saved_lantern = lantern_on; saved_arrow = arrow_type;
    quiet = 1;
    suppress_save = 1;

    /* novo jogo limpo */
    game_new(0);
    test_check(g.mode == MODE_STORY && !g.has_item[0] && !g.has_item[1] &&
               !g.has_item[2] && !g.has_item[3] && g.powers == 0 &&
               g.rupees == 0 && g.fragments == 0 && g.max_hp_half == 8 &&
               g.hp_half == 8 && g.selected == -1,
               "novo jogo limpo, 4 coracoes cheios", buf, cap, &len, &fails);
    /* NG+ mantem */
    game_debug_give_all();
    g.rupees = 123;
    game_new(1);
    test_check(g.has_item[ITEM_BOOMERANG] && g.has_item[ITEM_BOW] &&
               g.has_item[ITEM_HOOK] && g.has_item[ITEM_CAPE] &&
               g.has_item[ITEM_HAMMER] && g.has_item[ITEM_LANTERN] &&
               g.has_item[ITEM_ICE_BOOTS] && g.has_item[ITEM_INVIS_CAPE] &&
               g.powers == POW_ALL && g.rupees == 123 && g.max_hp_half == 20 &&
               g.shield_reinforced && g.shield_level == 3 && g.crystal_boots &&
               g.sword_level == 1 && g.rupee_bag == 2 &&
               g.secret_blade && g.fragments == 0 &&
               !flag_get(FL_BOSS_ALDAN),
               "NG+ mantem itens/poderes/rupias/coracoes", buf, cap, &len, &fails);

    /* coracao extra soma a partir dos 4; save antigo sobe p/ 4 */
    {
        int tx;
        game_new(0);
        apply_reward(RW_HEART_CONTAINER, &tx);
        test_check(g.max_hp_half == 10 && g.hp_half == 10,
                   "coracao extra: de 4 para 5 coracoes",
                   buf, cap, &len, &fails);
        game_new(0);
        g.max_hp_half = 6; g.hp_half = 4;   /* save antigo, ferido */
        n = game_serialize(ser, (int)sizeof ser);
        test_check(n > 0 && game_deserialize(ser) &&
                   g.max_hp_half == 8 && g.hp_half == 6,
                   "save antigo com 3 coracoes carrega com 4 (novo cheio)",
                   buf, cap, &len, &fails);
        g.max_hp_half = 6; g.hp_half = 6;   /* save antigo, cheio */
        n = game_serialize(ser, (int)sizeof ser);
        test_check(n > 0 && game_deserialize(ser) &&
                   g.max_hp_half == 8 && g.hp_half == 8,
                   "save antigo cheio carrega com 4 cheios",
                   buf, cap, &len, &fails);
        g.max_hp_half = 6; g.hp_half = 0;   /* save antigo apos morte */
        n = game_serialize(ser, (int)sizeof ser);
        test_check(n > 0 && game_deserialize(ser) &&
                   g.max_hp_half == 8 && g.hp_half == 0,
                   "save antigo com hp 0 revive cheio no Continuar",
                   buf, cap, &len, &fails);
    }

    /* sala controlada */
    game_new(0);
    room_spawn_pos(&sx, &sy);
    enter_room(R_VILA, sx, sy, 0);
    g.mode = MODE_PLAY;
    memset(g.enemies, 0, sizeof g.enemies);
    memset(g.projs, 0, sizeof g.projs);
    g.pdir = 3;

    /* trocar item nao ataca */
    g.has_item[ITEM_BOOMERANG] = 1;
    g.has_item[ITEM_BOW] = 1;
    g.selected = ITEM_BOOMERANG;
    g.atk_t = 0; g.atk_buffer = 5; g.charge_t = 40;
    test_step(BTN_X, BTN_X, 0);
    test_check(g.selected == ITEM_BOW && g.atk_t == 0 && g.atk_buffer == 0 &&
               g.charge_t == 0 && g.spin_t == 0,
               "trocar item (X) nao ataca nem carrega giro", buf, cap, &len, &fails);

    /* espada: acerta colado/diagonal, nao atras longe */
    memset(g.enemies, 0, sizeof g.enemies);
    spawn_enemy(EN_OCTOROK, g.px + 40, g.py);
    g.enemies[0].x = g.px + 6; g.enemies[0].y = g.py;  /* andou ate colar */
    g.enemies[0].spawn_grace = 999;
    g.atk_t = 0;
    test_step(BTN_Y, BTN_Y, 0);
    for (i = 0; i < 8; i++) test_step(0, 0, 0);
    test_check(g.enemies[0].hp < ENEMY_HP[EN_OCTOROK],
               "espada acerta inimigo colado", buf, cap, &len, &fails);
    memset(g.enemies, 0, sizeof g.enemies);
    spawn_enemy(EN_OCTOROK, g.px + 40, g.py);
    g.enemies[0].x = g.px + 6; g.enemies[0].y = g.py - 7;
    g.enemies[0].spawn_grace = 999;
    g.atk_t = 0;
    test_step(BTN_Y, BTN_Y, 0);
    for (i = 0; i < 8; i++) test_step(0, 0, 0);
    test_check(g.enemies[0].hp < ENEMY_HP[EN_OCTOROK],
               "espada acerta na diagonal", buf, cap, &len, &fails);
    memset(g.enemies, 0, sizeof g.enemies);
    spawn_enemy(EN_OCTOROK, g.px - 40, g.py);
    g.enemies[0].x = g.px - 21; g.enemies[0].y = g.py;
    g.enemies[0].spawn_grace = 999;
    g.atk_t = 0;
    test_step(BTN_Y, BTN_Y, 0);
    for (i = 0; i < 8; i++) test_step(0, 0, 0);
    test_check(g.enemies[0].hp == ENEMY_HP[EN_OCTOROK],
               "espada nao acerta atras longe", buf, cap, &len, &fails);
    memset(g.enemies, 0, sizeof g.enemies);

    /* giro so com poder */
    g.powers = 0; g.atk_t = 0; g.spin_t = 0;
    test_step(BTN_Y, BTN_Y, 0);
    for (i = 0; i < 50; i++) test_step(BTN_Y, 0, 0);
    test_step(0, 0, BTN_Y);
    test_check(g.spin_t == 0, "sem Giro, segurar Y nao gira",
               buf, cap, &len, &fails);
    g.powers = POW_GIRO; g.atk_t = 0; g.spin_t = 0;
    test_step(BTN_Y, BTN_Y, 0);
    for (i = 0; i < 50; i++) test_step(BTN_Y, 0, 0);
    test_step(0, 0, BTN_Y);
    test_check(g.spin_t > 0, "com Giro, segurar e soltar gira 360",
               buf, cap, &len, &fails);
    g.spin_t = 0; g.atk_t = 0;

    /* lamina de luz so com coracao cheio */
    g.powers = POW_LUZ;
    g.hp_half = g.max_hp_half;
    memset(g.projs, 0, sizeof g.projs);
    test_step(BTN_Y, BTN_Y, 0);
    n = 0;
    for (i = 0; i < MAX_PROJ; i++)
        if (g.projs[i].alive && g.projs[i].type == 4) n++;
    test_check(n == 1, "feixe de luz com coracao cheio", buf, cap, &len, &fails);
    g.hp_half = g.max_hp_half - 2;
    g.atk_t = 0;
    memset(g.projs, 0, sizeof g.projs);
    test_step(BTN_Y, BTN_Y, 0);
    n = 0;
    for (i = 0; i < MAX_PROJ; i++)
        if (g.projs[i].alive && g.projs[i].type == 4) n++;
    test_check(n == 0, "sem feixe com coracao incompleto", buf, cap, &len, &fails);
    g.atk_t = 0;

    /* pele de pedra: meio coracao, sem knockback */
    g.powers = POW_PEDRA;
    g.hp_half = g.max_hp_half; g.invuln_t = 0; g.knock_t = 0;
    hurt_player(2, g.px - 10, g.py);
    test_check(g.hp_half == g.max_hp_half - 1 && g.knock_t == 0,
               "Pele de Pedra: meio coracao e sem knockback",
               buf, cap, &len, &fails);
    g.powers = 0;
    g.hp_half = g.max_hp_half; g.invuln_t = 0;
    hurt_player(2, g.px - 10, g.py);
    test_check(g.hp_half == g.max_hp_half - 2 && g.knock_t > 0,
               "sem Pele: 1 coracao e knockback", buf, cap, &len, &fails);
    g.knock_t = 0; g.invuln_t = 0;

    /* mare serena regenera e pausa em chefe */
    g.powers = POW_MARE;
    g.boss.alive = 0; g.boss.sealed = 0;
    g.hp_half = g.max_hp_half - 4;
    g.since_hurt_t = 1000; mare_t = 0;
    for (i = 0; i < 320; i++) mare_update();
    test_check(g.hp_half == g.max_hp_half - 3,
               "Mare Serena regenera meio coracao", buf, cap, &len, &fails);
    g.boss.alive = 1; g.boss.sealed = 1;
    g.hp_half = g.max_hp_half - 4;
    g.since_hurt_t = 1000; mare_t = 0;
    for (i = 0; i < 320; i++) mare_update();
    test_check(g.hp_half == g.max_hp_half - 4,
               "Mare Serena pausa em chefe", buf, cap, &len, &fails);
    g.boss.alive = 0; g.boss.sealed = 0;

    /* reflexo rebate projetil */
    g.powers = POW_REFLEXO;
    memset(g.projs, 0, sizeof g.projs);
    spawn_proj(0, g.px + 12, g.py - 5, -70, 0, 0, 2, 100);
    g.atk_t = 8; g.spin_t = 0;
    sword_hit_checks();
    test_check(g.projs[0].friendly && g.projs[0].reflected,
               "Reflexo Perfeito rebate projetil", buf, cap, &len, &fails);
    g.atk_t = 0;

    /* escudo: frente bloqueia, costas fere */
    g.powers = 0; g.shield_reinforced = 0;
    g.hp_half = g.max_hp_half; g.invuln_t = 0;
    memset(g.projs, 0, sizeof g.projs);
    spawn_proj(0, g.px + 7, g.py - 5, -70, 0, 0, 2, 100);
    update_projs();
    test_check(g.hp_half == g.max_hp_half, "escudo bloqueia pela frente",
               buf, cap, &len, &fails);
    g.invuln_t = 0;
    memset(g.projs, 0, sizeof g.projs);
    spawn_proj(0, g.px - 7, g.py - 5, 70, 0, 0, 2, 100);
    update_projs();
    test_check(g.hp_half == g.max_hp_half - 2, "projetil nas costas fere",
               buf, cap, &len, &fails);
    g.hp_half = g.max_hp_half; g.invuln_t = 0; g.knock_t = 0;

    /* ---- bumerangue: tontura, diagonal, cristal, item; spawn; espada ---- */
    {
        float ex0, ey0;
        int hp0, seen_stun;
        game_new(0);
        enter_room(R_VILA, 80, PLAY_Y + 60, 0);
        g.mode = MODE_PLAY;
        memset(g.enemies, 0, sizeof g.enemies);
        memset(g.projs, 0, sizeof g.projs);
        memset(g.pickups, 0, sizeof g.pickups);
        reset_runtime_statics();
        g.hp_half = g.max_hp_half; g.invuln_t = 0; g.pdir = 3;
        g.has_item[ITEM_BOOMERANG] = 1; g.selected = ITEM_BOOMERANG;
        g.item_cd = 0; g.atk_t = 0; g.spin_t = 0; g.powers = 0;

        /* tontura: parado, sem atirar, sem dano; depois retoma */
        spawn_enemy(EN_OCTOROK, g.px + 30, g.py);
        g.enemies[0].spawn_grace = 0;
        en_cd[0] = 1;                       /* atiraria ja */
        hp0 = g.enemies[0].hp;
        damage_enemy(0, 1, 40, 0, SRC_BOOMERANG);
        ex0 = g.enemies[0].x; ey0 = g.enemies[0].y;
        for (i = 0; i < 60; i++) test_step(0, 0, 0);
        n = 0;
        for (i = 0; i < MAX_PROJ; i++) if (g.projs[i].alive) n++;
        test_check(g.enemies[0].stun_t > 0 && g.enemies[0].hp == hp0 &&
                   g.enemies[0].x == ex0 && g.enemies[0].y == ey0 && n == 0,
                   "bumerangue atordoa sem dano: parado e sem atirar",
                   buf, cap, &len, &fails);
        for (i = 0; i < 200 && g.enemies[0].stun_t > 0; i++)
            test_step(0, 0, 0);
        ex0 = g.enemies[0].x; ey0 = g.enemies[0].y;
        for (i = 0; i < 40; i++) test_step(0, 0, 0);
        test_check(g.enemies[0].stun_t == 0 &&
                   (g.enemies[0].x != ex0 || g.enemies[0].y != ey0),
                   "inimigo retoma apos a tontura", buf, cap, &len, &fails);

        /* tonto continua vulneravel: espada fere e mata na tontura */
        memset(g.enemies, 0, sizeof g.enemies);
        memset(g.projs, 0, sizeof g.projs);
        reset_runtime_statics();
        g.px = 70; g.py = PLAY_Y + 55; g.pdir = 3;
        g.hp_half = g.max_hp_half; g.invuln_t = 0; g.atk_t = 0;
        spawn_enemy(EN_OCTOROK, g.px + 30, g.py);
        g.enemies[0].x = g.px + 14; g.enemies[0].y = g.py;
        g.enemies[0].hp = 2; g.enemies[0].spawn_grace = 0;
        damage_enemy(0, 1, 0, 0, SRC_BOOMERANG);
        test_step(BTN_Y, BTN_Y, 0);
        for (i = 0; i < 16; i++) test_step(0, 0, 0);
        test_check(g.enemies[0].alive && g.enemies[0].hp == 1 &&
                   g.enemies[0].stun_t > 0,
                   "espada fere inimigo tonto (janela p/ bater)",
                   buf, cap, &len, &fails);
        test_step(BTN_Y, BTN_Y, 0);
        for (i = 0; i < 16; i++) test_step(0, 0, 0);
        test_check(!g.enemies[0].alive,
                   "espada mata inimigo ainda tonto",
                   buf, cap, &len, &fails);
        /* flecha e giro tambem ferem durante a tontura */
        memset(g.enemies, 0, sizeof g.enemies);
        memset(g.projs, 0, sizeof g.projs);
        reset_runtime_statics();
        spawn_enemy(EN_OCTOROK, g.px + 30, g.py);
        g.enemies[0].x = g.px + 24; g.enemies[0].y = g.py;
        g.enemies[0].hp = 3; g.enemies[0].spawn_grace = 0;
        damage_enemy(0, 1, 0, 0, SRC_BOOMERANG);
        spawn_proj(1, g.px + 6, g.py - 3, 150.0f, 0, 1, 1, 60);
        for (i = 0; i < 30 && g.enemies[0].hp == 3; i++)
            test_step(0, 0, 0);
        test_check(g.enemies[0].hp == 2 && g.enemies[0].stun_t > 0,
                   "flecha fere inimigo tonto", buf, cap, &len, &fails);
        g.enemies[0].x = g.px + 12; g.enemies[0].y = g.py;
        g.powers |= POW_GIRO; g.charge_t = 0;
        test_step(BTN_Y, BTN_Y, 0);
        for (i = 0; i < 34; i++) test_step(BTN_Y, 0, 0);
        test_step(0, 0, BTN_Y);
        for (i = 0; i < 20; i++) test_step(0, 0, 0);
        test_check(!g.enemies[0].alive,
                   "giro mata inimigo ainda tonto",
                   buf, cap, &len, &fails);
        g.powers = 0;

        /* diagonal: voa, atordoa o morcego e volta p/ a mao */
        memset(g.enemies, 0, sizeof g.enemies);
        memset(g.projs, 0, sizeof g.projs);
        reset_runtime_statics();
        g.px = 60; g.py = PLAY_Y + 45; g.pdir = 3; g.item_cd = 0;
        g.hp_half = g.max_hp_half; g.invuln_t = 0;
        spawn_enemy(EN_BAT, g.px + 26, g.py - 26);
        g.enemies[0].spawn_grace = 0;
        hp0 = g.enemies[0].hp;
        test_step(BTN_UP | BTN_RIGHT | BTN_A, BTN_A, 0);
        seen_stun = 0;
        for (i = 0; i < 90; i++) {
            test_step(0, 0, 0);
            if (g.enemies[0].stun_t > 0) seen_stun = 1;
        }
        n = 0;
        for (i = 0; i < MAX_PROJ; i++)
            if (g.projs[i].alive && g.projs[i].type == 5) n++;
        test_check(seen_stun && g.enemies[0].hp == hp0 && n == 0 &&
                   g.hp_half == g.max_hp_half,
                   "bumerangue diagonal atordoa morcego e volta",
                   buf, cap, &len, &fails);

        /* diagonal pega item e traz p/ o heroina */
        memset(g.enemies, 0, sizeof g.enemies);
        memset(g.projs, 0, sizeof g.projs);
        memset(g.pickups, 0, sizeof g.pickups);
        reset_runtime_statics();
        g.px = 60; g.py = PLAY_Y + 45; g.item_cd = 0; g.rupees = 0;
        spawn_pickup(1, g.px + 21, g.py - 21);
        test_step(BTN_UP | BTN_RIGHT | BTN_A, BTN_A, 0);
        for (i = 0; i < 140; i++) test_step(0, 0, 0);
        test_check(g.rupees == 1,
                   "bumerangue diagonal pega rupia e traz",
                   buf, cap, &len, &fails);

        /* diagonal aciona cristal (Rio) */
        game_new(0);
        enter_room(R_RIO, 80, PLAY_Y + 55, 0);
        g.mode = MODE_PLAY;
        memset(g.enemies, 0, sizeof g.enemies);
        memset(g.projs, 0, sizeof g.projs);
        reset_runtime_statics();
        g.has_item[ITEM_BOOMERANG] = 1; g.selected = ITEM_BOOMERANG;
        g.item_cd = 0;
        g.px = 117; g.py = PLAY_Y + 53;      /* sudoeste do cristal */
        test_step(BTN_UP | BTN_RIGHT | BTN_A, BTN_A, 0);
        for (i = 0; i < 80 && !flag_get(FL_GATE_BASE + 0); i++)
            test_step(0, 0, 0);
        test_check(flag_get(FL_GATE_BASE + 0) != 0,
                   "bumerangue diagonal aciona o cristal",
                   buf, cap, &len, &fails);
        g.mode = MODE_PLAY;

        /* leever: so atordoa fora da terra */
        game_new(0);
        enter_room(R_VILA, 80, PLAY_Y + 60, 0);
        g.mode = MODE_PLAY;
        memset(g.enemies, 0, sizeof g.enemies);
        memset(g.projs, 0, sizeof g.projs);
        reset_runtime_statics();
        g.has_item[ITEM_BOOMERANG] = 1; g.selected = ITEM_BOOMERANG;
        g.item_cd = 0; g.pdir = 3; g.hp_half = g.max_hp_half;
        spawn_enemy(EN_LEEVER, g.px + 22, g.py);
        g.enemies[0].x = g.px + 22; g.enemies[0].y = g.py;
        g.enemies[0].state = 1; g.enemies[0].t = 999;   /* emergindo */
        g.enemies[0].spawn_grace = 0;
        test_step(BTN_RIGHT | BTN_A, BTN_A, 0);
        for (i = 0; i < 90; i++) test_step(0, 0, 0);
        test_check(g.enemies[0].stun_t == 0,
                   "leever emergindo nao atordoa", buf, cap, &len, &fails);
        g.enemies[0].x = g.px + 22; g.enemies[0].y = g.py;
        g.enemies[0].state = 2; g.enemies[0].t = 999;   /* superficie */
        g.item_cd = 0;
        test_step(BTN_RIGHT | BTN_A, BTN_A, 0);
        seen_stun = 0;
        for (i = 0; i < 90; i++) {
            test_step(0, 0, 0);
            if (g.enemies[0].stun_t > 0) seen_stun = 1;
        }
        test_check(seen_stun, "leever na superficie atordoa",
                   buf, cap, &len, &fails);

        /* slime morto tonto so divide ao acordar, longe do heroina */
        memset(g.enemies, 0, sizeof g.enemies);
        memset(g.projs, 0, sizeof g.projs);
        reset_runtime_statics();
        g.px = 80; g.py = PLAY_Y + 60;
        g.hp_half = g.max_hp_half; g.invuln_t = 0;
        spawn_enemy(EN_SLIME, g.px + 40, g.py);
        g.enemies[0].x = g.px + 16; g.enemies[0].y = g.py;
        g.enemies[0].hp = 1; g.enemies[0].spawn_grace = 0;
        damage_enemy(0, 1, 0, 0, SRC_BOOMERANG);
        damage_enemy(0, 5, 0, 0, SRC_SWORD);
        n = 0;
        for (i = 0; i < MAX_ENEMIES; i++)
            if (g.enemies[i].alive && g.enemies[i].type == EN_MINI_SLIME) n++;
        { int slimes = 0, j3;
          for (j3 = 0; j3 < MAX_ENEMIES; j3++)
              if (g.enemies[j3].alive && g.enemies[j3].type == EN_SLIME)
                  slimes++;
          test_check(slimes == 0 && n == 2,
                   "slime tonto morre e divide durante a tontura",
                   buf, cap, &len, &fails); }
        n = 0; seen_stun = 1;
        for (i = 0; i < MAX_ENEMIES; i++) {
            if (!g.enemies[i].alive || g.enemies[i].type != EN_MINI_SLIME)
                continue;
            n++;
            if (distf(g.enemies[i].x, g.enemies[i].y, g.px, g.py) < 26.0f ||
                g.enemies[i].spawn_grace < 40 ||
                !spawn_point_valid(g.enemies[i].x, g.enemies[i].y))
                seen_stun = 0;
        }
        test_check(n == 2 && seen_stun && g.hp_half == g.max_hp_half,
                   "minis do slime tonto nascem longe, com graca",
                   buf, cap, &len, &fails);

        /* spawn de sala: aranha/morcego nunca dentro do heroina */
        game_new(0);
        enter_room(R_GALERIA, 125, PLAY_Y + 76, 0);  /* tile da aranha */
        g.mode = MODE_PLAY;
        g.hp_half = g.max_hp_half; g.invuln_t = 0;
        seen_stun = 1; n = 0;
        for (i = 0; i < MAX_ENEMIES; i++) {
            if (!g.enemies[i].alive) continue;
            n++;
            if (distf(g.enemies[i].x, g.enemies[i].y, g.px, g.py) <
                    SPAWN_MIN_DIST - 0.1f ||
                !spawn_point_valid(g.enemies[i].x, g.enemies[i].y))
                seen_stun = 0;
        }
        for (i = 0; i < 30; i++) test_step(0, 0, 0);
        test_check(n >= 2 && seen_stun && g.hp_half == g.max_hp_half,
                   "entrar na sala: aranha/morcego longe, sem dano imediato",
                   buf, cap, &len, &fails);
        enter_room(R_GALERIA, 55, PLAY_Y + 26, 0);   /* tile do morcego */
        g.mode = MODE_PLAY;
        g.hp_half = g.max_hp_half; g.invuln_t = 0;
        seen_stun = 1;
        for (i = 0; i < MAX_ENEMIES; i++) {
            if (!g.enemies[i].alive) continue;
            if (distf(g.enemies[i].x, g.enemies[i].y, g.px, g.py) <
                    SPAWN_MIN_DIST - 0.1f)
                seen_stun = 0;
        }
        for (i = 0; i < 30; i++) test_step(0, 0, 0);
        test_check(seen_stun && g.hp_half == g.max_hp_half,
                   "entrar sobre o spawn do morcego: reposiciona longe",
                   buf, cap, &len, &fails);

        /* invocado (maguinho de chefe) tambem nasce longe */
        game_new(0);
        enter_room(R_VILA, 80, PLAY_Y + 60, 0);
        g.mode = MODE_PLAY;
        memset(g.enemies, 0, sizeof g.enemies);
        reset_runtime_statics();
        g.hp_half = g.max_hp_half; g.invuln_t = 0;
        spawn_enemy(EN_MAGE, g.px, g.py);            /* bem em cima */
        seen_stun = g.enemies[0].alive &&
            distf(g.enemies[0].x, g.enemies[0].y, g.px, g.py) >=
                SPAWN_MIN_DIST - 0.1f &&
            spawn_point_valid(g.enemies[0].x, g.enemies[0].y) &&
            g.enemies[0].spawn_grace >= 45;
        for (i = 0; i < 20; i++) test_step(0, 0, 0);
        test_check(seen_stun && g.hp_half == g.max_hp_half,
                   "invocado nasce longe do heroina, com graca",
                   buf, cap, &len, &fails);

        /* espada: sobreposto acerta, atras a 1 tile nao, giro x parede */
        memset(g.enemies, 0, sizeof g.enemies);
        memset(g.projs, 0, sizeof g.projs);
        reset_runtime_statics();
        g.px = 80; g.py = PLAY_Y + 60; g.pdir = 3;
        g.hp_half = g.max_hp_half; g.invuln_t = 999;
        spawn_enemy(EN_OCTOROK, g.px + 40, g.py);
        g.enemies[0].x = g.px; g.enemies[0].y = g.py;   /* sobreposto */
        g.enemies[0].spawn_grace = 999; g.atk_t = 0;
        test_step(BTN_Y, BTN_Y, 0);
        for (i = 0; i < 8; i++) test_step(0, 0, 0);
    test_check(g.enemies[0].hp < ENEMY_HP[EN_OCTOROK],
                   "espada acerta inimigo sobreposto ao heroina",
                   buf, cap, &len, &fails);
        memset(g.enemies, 0, sizeof g.enemies);
        spawn_enemy(EN_OCTOROK, g.px + 40, g.py);
        g.enemies[0].x = g.px - 12; g.enemies[0].y = g.py;
        g.enemies[0].spawn_grace = 999; g.atk_t = 0;
        test_step(BTN_Y, BTN_Y, 0);
        for (i = 0; i < 8; i++) test_step(0, 0, 0);
    test_check(g.enemies[0].hp == ENEMY_HP[EN_OCTOROK],
                   "espada nao acerta atras (1 tile)", buf, cap, &len, &fails);
        /* v15: giro atravessa obstaculo (pilar); atras livre acerta */
        enter_room(R_CAMARA, 35, PLAY_Y + 36, 0);
        g.mode = MODE_PLAY;
        memset(g.enemies, 0, sizeof g.enemies);
        reset_runtime_statics();
        g.px = 35; g.py = PLAY_Y + 36; g.invuln_t = 999;
        spawn_enemy(EN_OCTOROK, 95, PLAY_Y + 36);
        g.enemies[0].x = 55; g.enemies[0].y = PLAY_Y + 36; /* tras do pilar */
        g.enemies[0].hp = 30;
        g.enemies[0].spawn_grace = 999;
        enemy_hit_mark[0] = -1; g.spin_t = 18; g.atk_t = 0;
        sword_hit_checks();
        test_check(g.enemies[0].hp < 30,
                   "v15: giro atravessa pilar/obstaculo", buf, cap, &len, &fails);
        g.enemies[0].x = g.px - 16; g.enemies[0].y = g.py;
        g.enemies[0].hp = 30;
        enemy_hit_mark[0] = -1; g.spin_t = 18;
        sword_hit_checks();
        test_check(g.enemies[0].hp < 30,
                   "giro acerta atras do heroina (360)", buf, cap, &len, &fails);
        g.spin_t = 0; g.invuln_t = 0;
    }

    /* loja: compra e sem rupias */
    g.mode = MODE_SHOP; g.shop_npc = NPC_TOMAS; g.shop_sel = 0;
    g.rupees = 20; g.hp_half = g.max_hp_half - 4;
    test_step(BTN_A, BTN_A, 0);
    test_check(g.rupees == 12 && g.hp_half == g.max_hp_half,
               "loja: curar por 8 rupias", buf, cap, &len, &fails);
    g.rupees = 0; g.shop_sel = 1; g.arrows = 7;
    test_step(BTN_A, BTN_A, 0);
    test_check(g.rupees == 0 && g.arrows == 7 &&
               g.message_id == TX_NO_RUPEES,
               "loja: sem rupias nao compra e avisa", buf, cap, &len, &fails);
    g.mode = MODE_PLAY;

    /* portas de chefe selam e abrem apos vitoria */
    game_new(0);
    game_debug_goto(R_ALDAN);
    test_check(g.boss.alive && g.boss.sealed &&
               !lock_open(&room_def()->exit_n) &&
               !lock_open(&room_def()->exit_e) &&
               !lock_open(&room_def()->exit_s) &&
               !lock_open(&room_def()->exit_w),
               "portas do chefe selam ao entrar", buf, cap, &len, &fails);
    g.boss.hp = 1;
    damage_boss(5, SRC_SWORD);
    test_check(!g.boss.alive && g.fragments == 1 &&
               (g.powers & POW_GIRO) && flag_get(FL_BOSS_ALDAN),
               "derrotar chefe da fragmento e poder", buf, cap, &len, &fails);
    for (i = 0; i < 320 && g.mode != MODE_PLAY; i++)
        test_step(BTN_A, BTN_A, 0);
    test_check(g.mode == MODE_PLAY && !g.boss.sealed,
               "portas abrem apos dialogo pos-chefe e recompensa",
               buf, cap, &len, &fails);

    /* ---- Aldan: bumerangue fere/atordoa, cooldown, bot vence ---- */
    {
        int hp_before, drops, f, last_stun_f, min_gap, stuns;
        game_new(0);
        g.has_item[ITEM_BOOMERANG] = 1; g.selected = ITEM_BOOMERANG;
        game_debug_goto(R_ALDAN);
        test_check(g.boss.alive && g.boss.max_hp == 24 &&
                   g.hp_half == 8 && g.max_hp_half == 8,
                   "Aldan com 12 golpes de vida; heroina com 4 coracoes",
                   buf, cap, &len, &fails);
        hp_before = g.boss.hp;
        damage_boss(1, SRC_BOOMERANG);
        test_check(g.boss.hp == hp_before - 1 && g.boss.stun_t > 0 &&
                   g.boss.state == 3 && g.boss.telegraph == 0,
                   "bumerangue fere (meio golpe) e atordoa o Aldan",
                   buf, cap, &len, &fails);
        hp_before = g.boss.hp;
        damage_boss(1, SRC_SWORD);
        test_check(g.boss.hp == hp_before - 2,
                   "dano do bumerangue no Aldan < dano da espada",
                   buf, cap, &len, &fails);
        /* espada de verdade fere o Aldan atordoado */
        g.mode = MODE_PLAY; g.pdir = 3; g.atk_t = 0; g.spin_t = 0;
        g.boss.x = g.px + 16; g.boss.y = g.py;
        hp_before = g.boss.hp;
        test_step(BTN_Y, BTN_Y, 0);
        for (i = 0; i < 16; i++) test_step(0, 0, 0);
        test_check(g.boss.hp == hp_before - 2 && g.boss.stun_t > 0,
                   "espada fere o Aldan atordoado normalmente",
                   buf, cap, &len, &fails);
        /* sem loop: martelar bumerangue por 12s so atordoa 2 vezes */
        game_new(0);
        g.has_item[ITEM_BOOMERANG] = 1; g.selected = ITEM_BOOMERANG;
        game_debug_goto(R_ALDAN);
        g.px = 130; g.py = PLAY_Y + 88;
        g.boss.x = 25; g.boss.y = PLAY_Y + 25;
        drops = 0; stuns = 0; last_stun_f = -9999; min_gap = 9999;
        for (f = 0; f < 720 && g.boss.alive; f++) {
            hp_before = g.boss.hp;
            damage_boss(1, SRC_BOOMERANG);
            if (g.boss.hp < hp_before) {
                drops++;
                if (f - last_stun_f < min_gap) min_gap = f - last_stun_f;
                last_stun_f = f; stuns++;
            }
            update_boss();
        }
        test_check(drops == 2 && stuns == 2 && min_gap >= 350,
                   "cooldown anti-loop: 2 atordoamentos em 12s de spam",
                   buf, cap, &len, &fails);
        /* outros chefes: bumerangue nao fere nem atordoa */
        {
            static const int others[4] = { R_GOLEM, R_ELIO, R_NAIARA, R_ESPELHO };
            int ok = 1;
            for (i = 0; i < 4; i++) {
                game_new(0);
                game_debug_goto(others[i]);
                if (!g.boss.alive) { ok = 0; break; }
                hp_before = g.boss.hp;
                damage_boss(1, SRC_BOOMERANG);
                if (g.boss.hp != hp_before || g.boss.stun_t != 0) ok = 0;
            }
            test_check(ok, "outros chefes: bumerangue nao fere nem atordoa",
                       buf, cap, &len, &fails);
        }
        /* bot razoavel: espada + bumerangue, sem atributos, 4 coracoes */
        game_new(0);
        g.has_item[ITEM_BOOMERANG] = 1; g.selected = ITEM_BOOMERANG;
        game_debug_goto(R_ALDAN);
        g.mode = MODE_PLAY;
        stuns = 0; last_stun_f = -9999; min_gap = 9999;
        for (f = 0; f < 60 * 150 && g.boss.alive && g.hp_half > 0; f++) {
            int held = 0, pressed = 0;
            float dx = g.boss.x - g.px, dy = g.boss.y - g.py;
            float d = distf(g.px, g.py, g.boss.x, g.boss.y);
            int boom_out = 0, j;
            if (g.mode != MODE_PLAY) { test_step(BTN_A, BTN_A, 0); continue; }
            for (j = 0; j < MAX_PROJ; j++)
                if (g.projs[j].alive && g.projs[j].type == 5 &&
                    g.projs[j].friendly)
                    boom_out = 1;
            if (g.boss.stun_t > 0 && f - last_stun_f > 200) {
                if (stuns > 0 && f - last_stun_f < min_gap)
                    min_gap = f - last_stun_f;
                last_stun_f = f; stuns++;
            }
            if (g.boss.stun_t > 0) {
                /* janela: aproxima e bate de espada */
                if (d > 15.0f) {
                    if (fabsf(dx) > fabsf(dy)) held = dx > 0 ? BTN_RIGHT : BTN_LEFT;
                    else held = dy > 0 ? BTN_DOWN : BTN_UP;
                } else if (g.atk_t == 0) {
                    pressed = BTN_Y;
                    if (fabsf(dx) > fabsf(dy)) held = dx > 0 ? BTN_RIGHT : BTN_LEFT;
                    else held = dy > 0 ? BTN_DOWN : BTN_UP;
                }
            } else if (!boom_out && g.item_cd == 0 && g.boss.stun_cd == 0 &&
                       d >= 17.0f && d <= 44.0f) {
                /* mira nas 8 direcoes e arremessa */
                if (dx > 6) held |= BTN_RIGHT;
                else if (dx < -6) held |= BTN_LEFT;
                if (dy > 6) held |= BTN_DOWN;
                else if (dy < -6) held |= BTN_UP;
                pressed = BTN_A;
            } else {
                /* mantem distancia, foge de telegrafo/investida */
                float want = (g.boss.state == 1 || g.boss.state == 2 ||
                              g.boss.state == 5) ? 46.0f : 34.0f;
                if (d < want) {
                    if (fabsf(dx) > fabsf(dy)) held = dx > 0 ? BTN_LEFT : BTN_RIGHT;
                    else held = dy > 0 ? BTN_UP : BTN_DOWN;
                } else if (d > 48.0f) {
                    if (fabsf(dx) > fabsf(dy)) held = dx > 0 ? BTN_RIGHT : BTN_LEFT;
                    else held = dy > 0 ? BTN_DOWN : BTN_UP;
                } else {
                    held = (f / 45) % 2 ? BTN_UP : BTN_DOWN;
                    if (g.py < PLAY_Y + 24) held = BTN_DOWN;
                    if (g.py > PLAY_Y + 82) held = BTN_UP;
                }
            }
            test_step(held, pressed, 0);
        }
        len = appendf(buf, cap, len,
                      "     (bot Aldan: %d frames, hp heroina %d/8, "
                      "atordoamentos %d, menor intervalo %d)\n",
                      f, g.hp_half, stuns, min_gap == 9999 ? -1 : min_gap);
        test_check(!g.boss.alive && g.hp_half > 0 && stuns >= 2 &&
                   min_gap >= 300,
                   "bot vence o Aldan com espada+bumerangue, sem loop",
                   buf, cap, &len, &fails);
        for (i = 0; i < 400 && g.mode != MODE_PLAY; i++)
            test_step(BTN_A, BTN_A, 0);
    }

    /* serialize -> deserialize roundtrip */
    g.lang = 1; g.music_vol = 2; g.sfx_vol = 1;
    g.checkpoint_room = R_FLORESTA; g.checkpoint_x = 45; g.checkpoint_y = 66;
    g.max_hp_half = 12; g.hp_half = 9;
    g.rupees = 321; g.keys = 3; g.arrows = 44; g.bombs = 17; g.potions = 2;
    g.has_item[ITEM_BOOMERANG] = 1; g.has_item[ITEM_BOW] = 1;
    g.has_item[ITEM_BOMB] = 0; g.has_item[ITEM_POTION] = 1;
    g.selected = ITEM_BOW; g.shield_reinforced = 1; g.secret_blade = 1;
    g.powers = POW_GIRO | POW_LUZ; g.fragments = 3;
    g.kills = 55; g.deaths = 4; g.play_frames = 123456;
    flag_set(FL_GATE_BASE + 7);
    flag_set(FL_SECRET_BASE + 2);
    n = game_serialize(ser, (int)sizeof ser);
    g.lang = 0; g.rupees = 0; g.powers = 0; g.fragments = 0;
    memset(g.flags, 0, sizeof g.flags);
    test_check(n > 0 && game_deserialize(ser) &&
               g.lang == 1 && g.music_vol == 2 && g.sfx_vol == 1 &&
               g.checkpoint_room == R_FLORESTA && g.max_hp_half == 12 &&
               g.hp_half == 9 && g.rupees == 321 && g.keys == 3 &&
               g.arrows == 44 && g.bombs == 17 && g.potions == 2 &&
               g.selected == ITEM_BOW && g.shield_reinforced &&
               g.secret_blade && g.powers == (POW_GIRO | POW_LUZ) &&
               g.fragments == 3 && g.kills == 55 && g.deaths == 4 &&
               g.play_frames == 123456 &&
               flag_get(FL_GATE_BASE + 7) && flag_get(FL_SECRET_BASE + 2),
               "serialize->deserialize roundtrip", buf, cap, &len, &fails);


    /* ---- bau: apresentacao do conteudo, fecha com A, nao repete ---- */
    {
        game_new(0);
        enter_room(R_CLAREIRA, 80, PLAY_Y + 60, 0);
        g.mode = MODE_PLAY;
        open_chest();
        test_check(g.mode == MODE_REWARD &&
                   g.reward_power == REWARD_CHEST_BASE + RW_BOOMERANG &&
                   g.has_item[ITEM_BOOMERANG],
                   "bau apresenta o conteudo (faixinha, codigo RW)",
                   buf, cap, &len, &fails);
        for (i = 0; i < 50; i++) test_step(0, 0, 0);
        test_check(g.mode == MODE_REWARD,
                   "faixinha do bau espera confirmacao no comeco",
                   buf, cap, &len, &fails);
        test_step(BTN_A, BTN_A, 0);
        test_check(g.mode == MODE_PLAY && g.reward_power == -1,
                   "A fecha a apresentacao do bau", buf, cap, &len, &fails);
        open_chest();
        test_check(g.mode == MODE_PLAY,
                   "bau ja aberto nao repete nem duplica",
                   buf, cap, &len, &fails);
        present_chest_reward(RW_KEY);
        test_check(g.reward_power == REWARD_CHEST_BASE + RW_KEY,
                   "chave/coracao/rupias usam o mesmo codigo de bau",
                   buf, cap, &len, &fails);
        for (i = 0; i < 50; i++) test_step(0, 0, 0);
        test_step(BTN_B, BTN_B, 0);
        test_check(g.mode == MODE_PLAY, "B tambem fecha a apresentacao",
                   buf, cap, &len, &fails);
        present_chest_reward(RW_RUPEES30);
        for (i = 0; i < 240; i++) test_step(0, 0, 0);
        test_check(g.mode == MODE_PLAY && g.reward_power == -1,
                   "faixinha do bau fecha sozinha apos ~3,5s",
                   buf, cap, &len, &fails);
    }

    /* ---- atributos novos ---- */
    {
        game_new(0);
        enter_room(R_VILA, 80, PLAY_Y + 60, 0);
        g.mode = MODE_PLAY;
        g.powers = POW_VIDRO;
        g.hp_half = g.max_hp_half; g.invuln_t = 0; g.glass_cd = 0;
        hurt_player(2, g.px - 10, g.py);
        test_check(g.hp_half == g.max_hp_half && g.glass_cd > 0,
                   "Pele de Vidro anula um golpe e entra em recarga",
                   buf, cap, &len, &fails);
        g.invuln_t = 0;
        hurt_player(2, g.px - 10, g.py);
        test_check(g.hp_half == g.max_hp_half - 2,
                   "Pele de Vidro em recarga nao anula o segundo",
                   buf, cap, &len, &fails);
        g.powers = POW_MARES;
        enter_room(R_CAIS, 80, PLAY_Y + 60, 0);
        test_check(water_walkable(),
                   "Passo das Mares: agua rasa pisavel no ato 3",
                   buf, cap, &len, &fails);
        g.powers = 0;
        g.puzzle_state = 1;             /* mare alta */
        test_check(!water_walkable(),
                   "sem Passo das Mares a agua continua solida",
                   buf, cap, &len, &fails);
        g.powers = POW_ECLIPSE;
        enter_room(R_TORRE_BASE, 80, PLAY_Y + 60, 0);
        test_check(g.dark_lit == 1,
                   "Olho do Eclipse enxerga no escuro",
                   buf, cap, &len, &fails);
        g.powers = 0;
    }

    /* ---- itens novos ---- */
    {
        Input in;
        float x0;
        int found;
        game_new(0);
        enter_room(R_VILA, 45, PLAY_Y + 60, 0);
        g.mode = MODE_PLAY;
        memset(g.enemies, 0, sizeof g.enemies);
        memset(g.projs, 0, sizeof g.projs);
        g.has_item[ITEM_HOOK] = 1; g.selected = ITEM_HOOK;
        g.pdir = 3; g.item_cd = 0; x0 = g.px;
        in.held = BTN_RIGHT; in.pressed = BTN_A; in.released = 0;
        use_item(&in);
        for (i = 0; i < 70; i++) test_step(0, 0, 0);
        test_check(g.px > x0 + 18.0f,
                   "gancho puxa o heroina ate o alvo/parede",
                   buf, cap, &len, &fails);
        /* capa: dash longo e invencivel */
        enter_room(R_VILA, 35, PLAY_Y + 60, 0);
        g.mode = MODE_PLAY;
        memset(g.enemies, 0, sizeof g.enemies);
        g.has_item[ITEM_CAPE] = 1; g.selected = ITEM_CAPE;
        g.pdir = 3; g.item_cd = 0; g.dash_cd = 0;
        g.hp_half = g.max_hp_half; g.invuln_t = 0; x0 = g.px;
        in.held = BTN_RIGHT;
        use_item(&in);
        hurt_player(2, g.px - 10, g.py);
        for (i = 0; i < 30; i++) test_step(0, 0, 0);
        test_check(g.px > x0 + 30.0f && g.hp_half == g.max_hp_half,
                   "capa: dash atravessa e nao toma dano",
                   buf, cap, &len, &fails);
        /* martelo quebra pedra */
        found = 0;
        {
            int rm, tx, ty;
            for (rm = 0; rm < R_SEGREDO1 && !found; rm++) {
                enter_room(rm, 80, PLAY_Y + 60, 0);
                for (ty = 1; ty < GRID_H - 1 && !found; ty++)
                    for (tx = 2; tx < GRID_W - 1 && !found; tx++) {
                        if (tile_at(tx, ty) != 'R') continue;
                        if (!walkable_tile(tx - 1, ty)) continue;
                        g.mode = MODE_PLAY;
                        g.px = (tx - 1) * TILE + 5.0f;
                        g.py = PLAY_Y + ty * TILE + 6.0f;
                        g.pdir = 3;
                        g.has_item[ITEM_HAMMER] = 1;
                        g.selected = ITEM_HAMMER; g.item_cd = 0;
                        in.held = 0;
                        use_item(&in);
                        if (tile_altered(tx, ty)) found = 1;
                    }
            }
        }
        test_check(found, "martelo quebra pedra/estaca",
                   buf, cap, &len, &fails);
        /* lanterna acende o escuro */
        game_new(0);
        enter_room(R_CAVERNA, 80, PLAY_Y + 60, 0);
        g.mode = MODE_PLAY;
        lantern_on = 0; g.dark_lit = 0;
        g.has_item[ITEM_LANTERN] = 1; g.selected = ITEM_LANTERN;
        g.item_cd = 0;
        in.held = 0;
        use_item(&in);
        test_check(lantern_on && g.dark_lit == 1,
                   "lanterna revela a sala escura", buf, cap, &len, &fails);
        lantern_on = 0;
        /* botas de gelo: sem escorregar */
        {
            float with_boots, without;
            enter_room(R_GELO, 80, PLAY_Y + 60, 0);
            g.mode = MODE_PLAY;
            memset(g.enemies, 0, sizeof g.enemies);
            g.px = 45; g.py = PLAY_Y + 55;
            if (tile_at_px(g.px, g.py) != 'I') {
                int tx, ty;
                for (ty = 1; ty < GRID_H - 1; ty++)
                    for (tx = 1; tx < GRID_W - 1; tx++)
                        if (tile_at(tx, ty) == 'I') {
                            g.px = tx * TILE + 5.0f;
                            g.py = PLAY_Y + ty * TILE + 6.0f;
                            ty = GRID_H; break;
                        }
            }
            g.has_item[ITEM_ICE_BOOTS] = 1;
            pvx = pvy = 0; x0 = g.px;
            for (i = 0; i < 12; i++) test_step(BTN_RIGHT, 0, 0);
            with_boots = g.px - x0;
            g.px = x0; pvx = pvy = 0;
            g.has_item[ITEM_ICE_BOOTS] = 0;
            for (i = 0; i < 12; i++) test_step(BTN_RIGHT, 0, 0);
            without = g.px - x0;
            test_check(tile_at_px(x0, g.py) == 'I' &&
                       with_boots > without + 2.0f,
                       "botas de gelo nao escorregam",
                       buf, cap, &len, &fails);
        }
        /* flechas de fogo/gelo */
        game_new(0);
        enter_room(R_VILA, 60, PLAY_Y + 60, 0);
        g.mode = MODE_PLAY;
        memset(g.enemies, 0, sizeof g.enemies);
        memset(g.projs, 0, sizeof g.projs);
        g.has_item[ITEM_BOW] = 1; g.selected = ITEM_BOW;
        g.fire_arrows = 5; g.ice_arrows = 5; g.arrows = 5;
        g.pdir = 3; g.item_cd = 0;
        arrow_type = 1;
        in.held = 0;
        use_item(&in);
        found = 0;
        for (i = 0; i < MAX_PROJ; i++)
            if (g.projs[i].alive && g.projs[i].type == 10) found = 1;
        test_check(found && g.fire_arrows == 4,
                   "flecha de fogo sai e consome municao",
                   buf, cap, &len, &fails);
        memset(g.projs, 0, sizeof g.projs);
        spawn_enemy(EN_OCTOROK, g.px + 40, g.py);
        g.enemies[0].x = g.px + 22; g.enemies[0].y = g.py;
        g.enemies[0].spawn_grace = 999;
        spawn_proj(11, g.px + 18, g.py - 5, 120, 0, 1, 1, 40);
        for (i = 0; i < 12; i++) update_projs();
        test_check(g.enemies[0].stun_t > 0,
                   "flecha de gelo congela o inimigo",
                   buf, cap, &len, &fails);
        arrow_type = 0;
    }

    /* ---- lojas novas ---- */
    {
        game_new(0);
        enter_room(R_VILA, 80, PLAY_Y + 60, 0);
        g.rupees = 900; g.rupee_bag = 2;
        g.mode = MODE_SHOP; g.shop_npc = NPC_BIA; g.shop_sel = 0;
        test_step(BTN_A, BTN_A, 0);
        test_check(g.sword_level == 1 && g.rupees == 600 &&
                   flag_get(FL_BIA_SWORD),
                   "Bia vende a Espada Longa", buf, cap, &len, &fails);
        test_step(BTN_A, BTN_A, 0);
        test_check(g.rupees == 600, "Bia nao vende duplicado",
                   buf, cap, &len, &fails);
        g.shop_sel = 1;
        test_step(BTN_A, BTN_A, 0);
        test_check(g.shield_level == 1 && g.shield_reinforced &&
                   flag_get(FL_BIA_SHIELD),
                   "Bia vende o Escudo de Aco", buf, cap, &len, &fails);
        g.mode = MODE_SHOP; g.shop_npc = NPC_OTTO; g.shop_sel = 0;
        g.rupee_bag = 0; g.rupees = 900;
        test_step(BTN_A, BTN_A, 0);
        test_check(g.rupee_bag == 1 && g.rupees == 750,
                   "Otto vende bolsa de rupias (99->300)",
                   buf, cap, &len, &fails);
        g.shop_sel = 1;
        test_step(BTN_A, BTN_A, 0);
        test_check(g.shield_level == 2,
                   "Otto vende o escudo espelhado",
                   buf, cap, &len, &fails);
        g.shop_sel = 2; test_step(BTN_A, BTN_A, 0);
        g.shop_sel = 3; test_step(BTN_A, BTN_A, 0);
        test_check(g.temp_heart_half == 2 && g.bait == 1,
                   "Otto vende coracao temporario e isca",
                   buf, cap, &len, &fails);
        g.mode = MODE_SHOP; g.shop_npc = NPC_MARINA; g.shop_sel = 4;
        test_step(BTN_A, BTN_A, 0);
        g.shop_sel = 5; test_step(BTN_A, BTN_A, 0);
        g.shop_sel = 6; test_step(BTN_A, BTN_A, 0);
        test_check(g.potions_big == 1 && g.fire_arrows == 5 &&
                   g.ice_arrows == 5,
                   "Marina vende pocao grande e flechas especiais",
                   buf, cap, &len, &fails);
        g.mode = MODE_SHOP; g.shop_npc = NPC_RUI; g.shop_sel = 0;
        g.rupees = 0; g.rupee_bag = 1;
        test_step(BTN_A, BTN_A, 0);
        test_check(g.bait == 0 && g.rupees == 50 && flag_get(FL_RUI_TRADE),
                   "Rui troca isca por rupias", buf, cap, &len, &fails);
        g.shop_sel = 1;
        test_step(BTN_A, BTN_A, 0);
        test_check(g.rupees == 40 || g.temp_heart_half > 2 ||
                   g.arrows > 0 || g.hp_half > 0,
                   "Rui: pescaria paga e da premio",
                   buf, cap, &len, &fails);
        /* bolsa limita o ganho sem reduzir o que ja tem */
        g.rupee_bag = 0; g.rupees = 95;
        add_rupees(30);
        test_check(g.rupees == 99, "bolsa pequena limita em 99",
                   buf, cap, &len, &fails);
        g.mode = MODE_PLAY;
    }

    /* ---- chefes novos ---- */
    {
        int hp0, seen;
        test_boss_setup(BOSS_ONDINA);
        hp0 = g.boss.hp;
        damage_boss(1, SRC_BOOMERANG);
        test_check(g.boss.hp == hp0 && g.boss.stun_t == 0,
                   "Ondina: bumerangue nao fere nem atordoa",
                   buf, cap, &len, &fails);
        seen = 0;
        g.invuln_t = 9999; g.hp_half = g.max_hp_half;
        for (i = 0; i < 1200 && !seen; i++) {
            int j;
            update_boss();
            update_projs();
            for (j = 0; j < MAX_PROJ; j++)
                if (g.projs[j].alive && g.projs[j].type == 12) seen = 1;
        }
        test_check(seen, "Ondina joga a ancora em corrente",
                   buf, cap, &len, &fails);
        g.boss.hp = 2; g.boss.state = 0;
        damage_boss(1, SRC_SWORD);
        test_check(!g.boss.alive && (g.powers & POW_MARES) &&
                   flag_get(FL_BOSS_ONDINA),
                   "derrotar Ondina da Passo das Mares",
                   buf, cap, &len, &fails);
        for (i = 0; i < 500 && g.mode != MODE_PLAY; i++)
            test_step(BTN_A, BTN_A, 0);
        test_check(g.mode == MODE_PLAY && !g.boss.sealed,
                   "portas abrem apos Ondina", buf, cap, &len, &fails);

        test_boss_setup(BOSS_VERME);
        g.boss.state = 4; g.boss.t = 5;
        hp0 = g.boss.hp;
        damage_boss(3, SRC_SWORD);
        test_check(g.boss.hp == hp0,
                   "Verme enterrado e invulneravel",
                   buf, cap, &len, &fails);
        g.boss.state = 8; g.boss.t = 110;
        g.boss.x = 132; g.boss.y = PLAY_Y + 55;
        boss_angle = 0;                 /* investe p/ leste, bate */
        for (i = 0; i < 160 && g.boss.state == 8; i++) update_boss();
        test_check(g.boss.state == 3,
                   "Verme bate na parede e abre a boca",
                   buf, cap, &len, &fails);
        hp0 = g.boss.hp;
        damage_boss(1, SRC_SWORD);
        test_check(g.boss.hp == hp0 - 2,
                   "Verme de boca aberta toma dano",
                   buf, cap, &len, &fails);
        g.boss.hp = 2;
        damage_boss(1, SRC_SWORD);
        test_check(!g.boss.alive && (g.powers & POW_VIDRO) &&
                   flag_get(FL_BOSS_VERME),
                   "derrotar Verme da Pele de Vidro",
                   buf, cap, &len, &fails);
        for (i = 0; i < 500 && g.mode != MODE_PLAY; i++)
            test_step(BTN_A, BTN_A, 0);

        test_boss_setup(BOSS_ECLIPSE);
        g.boss.state = 6;
        hp0 = g.boss.hp;
        damage_boss(2, SRC_SWORD);
        test_check(g.boss.hp == hp0,
                   "Eclipse na sombra e invulneravel",
                   buf, cap, &len, &fails);
        eclipse_cycle_t = 10000; boss_cd = 999;
        update_boss();
        test_check(g.boss.state == 3,
                   "sino toca e expoe a Rainha do Eclipse",
                   buf, cap, &len, &fails);
        g.boss.hp = 2;
        damage_boss(1, SRC_SWORD);
        test_check(!g.boss.alive && (g.powers & POW_ECLIPSE) &&
                   flag_get(FL_BOSS_ECLIPSE),
                   "derrotar Eclipse da Olho do Eclipse",
                   buf, cap, &len, &fails);
        for (i = 0; i < 700 && g.mode != MODE_CREDITS; i++)
            test_step(BTN_A, BTN_A, 0);
        test_check(g.mode == MODE_CREDITS,
                   "final estendido vai p/ os creditos",
                   buf, cap, &len, &fails);
        for (i = 0; i < 200 && g.mode != MODE_TITLE; i++)
            test_step(BTN_A, BTN_A, 0);
        test_check(g.mode == MODE_TITLE && flag_get(FL_GAME_BEATEN),
                   "creditos voltam ao titulo com o jogo zerado",
                   buf, cap, &len, &fails);
    }

    /* ---- save antigo zerado, crepusculo e arena ---- */
    {
        static const char old_save[] =
            "version=1\nlang=0\nmusic_vol=3\nsfx_vol=2\n"
            "checkpoint_room=34\ncheckpoint_x=80.0\ncheckpoint_y=76.0\n"
            "room=34\nhp_half=16\nmax_hp_half=16\nrupees=120\nkeys=1\n"
            "arrows=20\nbombs=5\npotions=1\nitems=15\nselected=0\n"
            "shield=1\nsecret_blade=0\npowers=31\nfragments=5\n"
            "kills=90\ndeaths=3\nplay_frames=200000\n"
            "flags=20"
            "000000000000000000000000000000000000000000000000000000000000"
            "80\n";
        memset(&tw_slot, 0, sizeof tw_slot);
        test_check(game_deserialize(old_save) &&
                   flag_get(FL_GAME_BEATEN) && g.checkpoint_room == 34 &&
                   title_menu_count() == 8,
                   "save antigo zerado libera ato 3/Crepusculo/Arena",
                   buf, cap, &len, &fails);
        /* crepusculo novo: timer, sem mare, chefe em furia, inimigo forte */
        start_twilight();
        test_check(g.twilight && g.mode == MODE_PLAY &&
                   g.max_hp_half == 8 && g.powers == 0,
                   "crepusculo comeca do zero", buf, cap, &len, &fails);
        for (i = 0; i < 30; i++) test_step(0, 0, 0);
        test_check(g.timer_frames >= 25,
                   "cronometro do crepusculo anda",
                   buf, cap, &len, &fails);
        g.powers = POW_MARE;
        g.hp_half = g.max_hp_half - 4;
        g.since_hurt_t = 1000; mare_t = 0;
        g.boss.alive = 0; g.boss.sealed = 0;
        for (i = 0; i < 320; i++) mare_update();
        test_check(g.hp_half == g.max_hp_half - 4,
                   "crepusculo desativa a Mare Serena",
                   buf, cap, &len, &fails);
        g.powers = 0;
        memset(g.enemies, 0, sizeof g.enemies);
        spawn_enemy(EN_OCTOROK, g.px + 40, g.py);
        test_check(g.enemies[0].hp == ENEMY_HP[EN_OCTOROK] + 1,
                   "crepusculo: inimigo mais resistente",
                   buf, cap, &len, &fails);
        enter_room(R_ALDAN, 80, PLAY_Y + 88, ENTER_SEAL);
        test_check(g.boss.alive && g.boss.phase == 1,
                   "crepusculo: chefe em furia desde o inicio",
                   buf, cap, &len, &fails);
        /* slot separado: grava, carrega, normal intacta, continua */
        g.checkpoint_room = R_FLORESTA;
        g.checkpoint_x = 45; g.checkpoint_y = 66;
        g.rupees = 77;
        n = game_serialize(ser, (int)sizeof ser);
        test_check(n > 0 && game_deserialize(ser) && !g.twilight &&
                   g.rupees == 120 && tw_slot.valid,
                   "save grava os dois slots sem misturar",
                   buf, cap, &len, &fails);
        start_twilight();
        test_check(g.twilight && g.rupees == 77 &&
                   g.checkpoint_room == R_FLORESTA,
                   "crepusculo continua do slot dele",
                   buf, cap, &len, &fails);
        leave_to_title();
        test_check(!g.twilight && g.mode == MODE_TITLE &&
                   g.rupees == 120,
                   "voltar ao titulo restaura a campanha normal",
                   buf, cap, &len, &fails);
        /* arena: 12 chefes, cura entre lutas, campanha intacta */
        g.checkpoint_room = R_VILA;
        g.rupees = 123;
        flag_set(FL_GAME_BEATEN);
        start_arena();
        test_check(g.arena && g.boss.alive &&
                   g.boss.boss == BOSS_ALDAN && g.boss.sealed,
                   "arena comeca selada contra o Aldan",
                   buf, cap, &len, &fails);
        for (i = 0; i < 12; i++) {
            int guard;
            if (g.boss.boss != ARENA_BOSSES[i]) break;
            g.hp_half = 2;
            g.boss.hp = 2;
            g.boss.state = (g.boss.boss == BOSS_GOLEM ||
                            g.boss.boss == BOSS_ESPELHO ||
                            g.boss.boss == BOSS_VERME ||
                            g.boss.boss == BOSS_CORUJA ||
                            g.boss.boss == BOSS_PRISMA ||
                            g.boss.boss == BOSS_GUARDIAO) ? 3 :
                           (g.boss.boss == BOSS_NAIARA) ? 2 : 0;
            damage_boss(1, SRC_SWORD);
            for (guard = 0; guard < 220 && g.mode == MODE_MESSAGE;
                 guard++)
                test_step(BTN_A, BTN_A, 0);
            if (i < 11 && (!g.boss.alive ||
                          g.hp_half != g.max_hp_half))
                break;
        }
        test_check(i == 12 && flag_get(FL_ARENA_CLEARED) &&
                   g.mode == MODE_TITLE && !g.arena &&
                   g.rupees == 123 && g.checkpoint_room == R_VILA,
                   "arena de 12 chefes vencida sem apagar a campanha",
                   buf, cap, &len, &fails);
    }

    /* grafo: alcance + chefes na ordem com itens antes */
    {
        int reach[ROOM_COUNT], queue[ROOM_COUNT], qh = 0, qt = 0, ok = 1;
        int have_boom = 0, have_bow = 0, have_bombs = 0, bosses = 0, order_ok = 1;
        for (i = 0; i < ROOM_COUNT; i++) reach[i] = 0;
        reach[R_VILA] = 1; queue[qt++] = R_VILA;
        while (qh < qt) {
            const RoomDef *r = &ROOMS[queue[qh++]];
            const ExitDef *ex[4] = { &r->exit_n, &r->exit_e, &r->exit_s, &r->exit_w };
            int k;
            for (k = 0; k < 4; k++)
                if (ex[k]->to >= 0 && ex[k]->to < ROOM_COUNT && !reach[ex[k]->to]) {
                    reach[ex[k]->to] = 1;
                    queue[qt++] = ex[k]->to;
                }
        }
        for (i = 0; i < ROOM_COUNT; i++)
            if (i != R_ARENA && ROOMS[i].grid[0] && !reach[i]) ok = 0;
        test_check(ok, "grafo: toda sala alcancavel da vila (arena a parte)",
                   buf, cap, &len, &fails);
        for (i = 0; i < ROOM_COUNT; i++) {
            const RoomDef *r = &ROOMS[i];
            if (r->boss != BOSS_NONE) {
                bosses++;
                if (r->boss == BOSS_ALDAN && !have_boom) order_ok = 0;
                if (r->boss == BOSS_GOLEM && !have_bombs) order_ok = 0;
                if (r->boss == BOSS_ELIO && !have_bow) order_ok = 0;
                if (r->boss == BOSS_NAIARA && !have_boom && !have_bow) order_ok = 0;
                if (r->boss == BOSS_ESPELHO &&
                    !(have_boom && have_bow && have_bombs)) order_ok = 0;
            }
            if (r->chest_reward == RW_BOOMERANG) have_boom = 1;
            if (r->chest_reward == RW_BOW) have_bow = 1;
            if (r->chest_reward == RW_BOMBS) have_bombs = 1;
        }
        {
            /* itens novos (se em baus) antes do chefe que os pede */
            int rw_room[32], k;
            for (k = 0; k < 32; k++) rw_room[k] = 999;
            for (i = 0; i < ROOM_COUNT; i++)
                if (ROOMS[i].chest_reward > RW_NONE &&
                    ROOMS[i].chest_reward < 32 &&
                    i < rw_room[ROOMS[i].chest_reward])
                    rw_room[ROOMS[i].chest_reward] = i;
            if (ROOMS[R_ONDINA].boss == BOSS_ONDINA &&
                rw_room[RW_HOOK] != 999 && rw_room[RW_HOOK] > R_ONDINA)
                order_ok = 0;
            if (ROOMS[R_VERME].boss == BOSS_VERME &&
                rw_room[RW_CAPE] != 999 && rw_room[RW_CAPE] > R_VERME &&
                rw_room[RW_HAMMER] != 999 && rw_room[RW_HAMMER] > R_VERME)
                order_ok = 0;
            if (ROOMS[R_ECLIPSE].boss == BOSS_ECLIPSE) {
                static const int need[4] = { RW_HOOK, RW_CAPE, RW_HAMMER,
                                             RW_LANTERN };
                for (k = 0; k < 4; k++)
                    if (rw_room[need[k]] != 999 &&
                        rw_room[need[k]] > R_ECLIPSE)
                        order_ok = 0;
            }
            if (ROOMS[R_ONDINA].boss == BOSS_ONDINA && bosses != 12)
                order_ok = 0;
        }
        test_check(bosses >= 5 && order_ok,
                   "chefes na ordem com itens necessarios antes",
                   buf, cap, &len, &fails);
    }


    /* ---- v11: botoes (A fala/item, B rola/volta, R+L defendem) ---- */
    {
        float x0, y0;
        game_new(0);
        enter_room(R_VILA, 80, PLAY_Y + 60, 0);
        g.mode = MODE_PLAY;
        memset(g.enemies, 0, sizeof g.enemies);
        memset(g.projs, 0, sizeof g.projs);
        reset_runtime_statics();
        g.px = 80; g.py = PLAY_Y + 60; g.pdir = 3;
        g.hp_half = g.max_hp_half; g.invuln_t = 0; g.powers = 0;
        g.has_item[ITEM_BOOMERANG] = 1; g.has_item[ITEM_BOW] = 1;
        g.selected = ITEM_BOOMERANG; g.item_cd = 0; g.atk_t = 0;

        /* Y = espada; A sem alvo usa item; B rola (nao usa item); X troca */
        test_step(BTN_Y, BTN_Y, 0);
        test_check(g.atk_t > 0, "v11: Y ataca de espada",
                   buf, cap, &len, &fails);
        for (i = 0; i < 16; i++) test_step(0, 0, 0);
        test_step(BTN_A, BTN_A, 0);
        n = 0;
        for (i = 0; i < MAX_PROJ; i++)
            if (g.projs[i].alive && g.projs[i].type == 5) n++;
        test_check(n == 1, "v11: A usa o item equipado",
                   buf, cap, &len, &fails);
        memset(g.projs, 0, sizeof g.projs);
        g.item_cd = 0; g.px = 80; g.py = PLAY_Y + 60; g.pdir = 3;
        g.roll_t = 0; g.roll_cd = 0;
        test_step(BTN_B, BTN_B, 0);
        n = 0;
        for (i = 0; i < MAX_PROJ; i++) if (g.projs[i].alive) n++;
        test_check(n == 0 && g.mode == MODE_PLAY && g.roll_t > 0,
                   "v11: B rola e nao usa item",
                   buf, cap, &len, &fails);
        for (i = 0; i < 24; i++) test_step(0, 0, 0);
        test_step(BTN_X, BTN_X, 0);
        test_check(g.selected == ITEM_BOW, "v11: X troca de item",
                   buf, cap, &len, &fails);
        /* A perto da Lina abre dialogo (sem usar item); A avanca */
        memset(g.projs, 0, sizeof g.projs);
        g.item_cd = 0; g.roll_t = 0; g.roll_cd = 0;
        g.px = 55; g.py = PLAY_Y + 78;
        test_step(BTN_A, BTN_A, 0);
        n = 0;
        for (i = 0; i < MAX_PROJ; i++) if (g.projs[i].alive) n++;
        test_check(g.mode == MODE_DIALOG && n == 0,
                   "v11: A fala com NPC sem usar item",
                   buf, cap, &len, &fails);
        for (i = 0; i < 300 && g.mode == MODE_DIALOG; i++)
            test_step(BTN_A, BTN_A, 0);
        test_check(g.mode == MODE_PLAY, "v11: A avanca e fecha o dialogo",
                   buf, cap, &len, &fails);

        /* corte descendente: levanta sem acertar, desce acertando */
        memset(g.enemies, 0, sizeof g.enemies);
        g.px = 80; g.py = PLAY_Y + 60; g.pdir = 3; g.atk_t = 0;
        g.invuln_t = 999;
        spawn_enemy(EN_OCTOROK, g.px + 40, g.py);
        g.enemies[0].x = g.px + 12; g.enemies[0].y = g.py;
        g.enemies[0].spawn_grace = 999;
        test_step(BTN_Y, BTN_Y, 0);
        test_step(0, 0, 0);
        test_check(g.enemies[0].hp == ENEMY_HP[EN_OCTOROK],
                   "v11: levantando a espada ainda nao acerta",
                   buf, cap, &len, &fails);
        for (i = 0; i < 8; i++) test_step(0, 0, 0);
        test_check(g.enemies[0].hp < ENEMY_HP[EN_OCTOROK],
                   "v11: descida do golpe acerta",
                   buf, cap, &len, &fails);
        memset(g.enemies, 0, sizeof g.enemies);
        g.invuln_t = 0;

        /* B: rola na direcao, invencivel, com cooldown anti-spam */
        g.px = 45; g.py = PLAY_Y + 60; g.pdir = 3;
        g.hp_half = g.max_hp_half; g.invuln_t = 0;
        g.roll_t = 0; g.roll_cd = 0; x0 = g.px;
        test_step(BTN_RIGHT | BTN_B, BTN_B, 0);
        test_check(g.roll_t > 0, "v11: B comeca o rolamento",
                   buf, cap, &len, &fails);
        hurt_player(2, g.px + 10, g.py);
        for (i = 0; i < 20; i++) test_step(BTN_RIGHT, 0, 0);
        test_check(g.px > x0 + 24.0f && g.hp_half == g.max_hp_half,
                   "v11: rolamento anda e esquiva do dano",
                   buf, cap, &len, &fails);
        test_step(BTN_RIGHT | BTN_B, BTN_B, 0);
        test_check(g.roll_t == 0, "v11: cooldown impede spam de rolamento",
                   buf, cap, &len, &fails);
        for (i = 0; i < 30; i++) test_step(0, 0, 0);
        /* rolamento nao atravessa parede */
        g.px = 80; g.py = PLAY_Y + 34; g.pdir = 1; y0 = g.py;
        test_step(BTN_UP | BTN_B, BTN_B, 0);
        for (i = 0; i < 20; i++) test_step(BTN_UP, 0, 0);
        test_check(g.py > PLAY_Y + 8.0f && g.py < y0,
                   "v11: rolamento para na parede",
                   buf, cap, &len, &fails);
        for (i = 0; i < 30; i++) test_step(0, 0, 0);

        /* R: defender reduz frontal, nao protege costas, anda devagar */
        g.px = 80; g.py = PLAY_Y + 60; g.pdir = 3;
        g.shield_reinforced = 0; g.shield_level = 0; g.powers = 0;
        g.hp_half = g.max_hp_half; g.invuln_t = 0; g.knock_t = 0;
        test_step(BTN_R, 0, 0);
        test_check(g.defending == 1, "v16: segurar R levanta o escudo",
                   buf, cap, &len, &fails);
        hurt_player(2, g.px + 12, g.py);
        test_check(g.hp_half == g.max_hp_half - 1 && g.knock_t == 0,
                   "v11: defesa reduz dano frontal sem knockback",
                   buf, cap, &len, &fails);
        g.invuln_t = 0;
        hurt_player(2, g.px - 12, g.py);
        test_check(g.hp_half == g.max_hp_half - 3,
                   "v11: defesa nao protege pelas costas",
                   buf, cap, &len, &fails);
        g.hp_half = g.max_hp_half; g.invuln_t = 0; g.knock_t = 0;
        g.shield_reinforced = 1; g.shield_level = 1;
        hurt_player(1, g.px + 12, g.py);
        test_check(g.hp_half == g.max_hp_half,
                   "v11: escudo reforcado anulando golpe leve defendendo",
                   buf, cap, &len, &fails);
        /* projetil lateral bloqueado defendendo; espelhado reflete */
        g.invuln_t = 0; g.shield_level = 2;
        memset(g.projs, 0, sizeof g.projs);
        spawn_proj(0, g.px, g.py - 13, 0, 70, 0, 2, 100);
        update_projs();
        test_check(g.projs[0].friendly && g.projs[0].reflected &&
                   g.hp_half == g.max_hp_half,
                   "v11: espelhado reflete defendendo (lateral)",
                   buf, cap, &len, &fails);
        /* defendendo anda devagar e nao ataca */
        g.px = 45; g.py = PLAY_Y + 60; x0 = g.px; g.atk_t = 0;
        test_step(BTN_R | BTN_RIGHT | BTN_Y, BTN_Y, 0);
        for (i = 0; i < 20; i++) test_step(BTN_R | BTN_RIGHT, 0, 0);
        test_check(g.atk_t == 0 && g.px - x0 < 14.0f && g.px > x0 + 3.0f,
                   "v11: defendendo anda devagar e nao ataca",
                   buf, cap, &len, &fails);
        test_step(0, 0, 0);
        test_check(g.defending == 0, "v16: soltar R abaixa o escudo",
                   buf, cap, &len, &fails);
        /* R defende; L nao defende (so troca flecha) */
        test_step(BTN_R, 0, 0);
        test_check(g.defending == 1, "v11: segurar R levanta o escudo",
                   buf, cap, &len, &fails);
        test_step(0, 0, 0);
        test_check(g.defending == 0, "v11: soltar R abaixa o escudo",
                   buf, cap, &len, &fails);

        /* ---- v12: escudo passivo x defesa ativa (L/R) ---- */
        g.px = 80; g.py = PLAY_Y + 60; g.pdir = 3;
        g.powers = 0; g.shield_reinforced = 0; g.shield_level = 0;
        g.hp_half = g.max_hp_half; g.invuln_t = 0; g.knock_t = 0;
        /* passivo: projetil frontal bloqueado sem apertar nada */
        memset(g.projs, 0, sizeof g.projs);
        spawn_proj(0, g.px + 7, g.py - 5, -70, 0, 0, 2, 100);
        update_projs();
        test_check(g.defending == 0 && !g.projs[0].alive &&
                   g.hp_half == g.max_hp_half,
                   "v12: passivo bloqueia projetil frontal",
                   buf, cap, &len, &fails);
        /* passivo: lateral acerta (mesmo com escudo reforcado) */
        g.shield_reinforced = 1; g.shield_level = 1; g.invuln_t = 0;
        memset(g.projs, 0, sizeof g.projs);
        spawn_proj(0, g.px, g.py - 13, 0, 70, 0, 2, 100);
        update_projs();
        test_check(g.hp_half == g.max_hp_half - 2,
                   "v12: passivo nao protege lateral",
                   buf, cap, &len, &fails);
        /* passivo: espelhado bloqueia de frente, mas nao reflete */
        g.hp_half = g.max_hp_half; g.invuln_t = 0; g.shield_level = 2;
        memset(g.projs, 0, sizeof g.projs);
        spawn_proj(0, g.px + 7, g.py - 5, -70, 0, 0, 2, 100);
        update_projs();
        test_check(!g.projs[0].alive && g.hp_half == g.max_hp_half,
                   "v12: espelhado passivo bloqueia sem refletir",
                   buf, cap, &len, &fails);
        /* passivo nao reduz melee/contato frontal */
        g.shield_reinforced = 0; g.shield_level = 0; g.invuln_t = 0;
        hurt_player(2, g.px + 12, g.py);
        test_check(g.hp_half == g.max_hp_half - 2,
                   "v12: passivo nao reduz melee frontal",
                   buf, cap, &len, &fails);
        /* defesa ativa: projetil lateral bloqueado (escudo normal) */
        g.hp_half = g.max_hp_half; g.invuln_t = 0; g.knock_t = 0;
        test_step(BTN_R, 0, 0);
        memset(g.projs, 0, sizeof g.projs);
        spawn_proj(0, g.px, g.py - 13, 0, 70, 0, 2, 100);
        update_projs();
        test_check(g.defending == 1 && !g.projs[0].alive &&
                   g.hp_half == g.max_hp_half,
                   "v12: defesa ativa bloqueia projetil lateral",
                   buf, cap, &len, &fails);
        /* defesa ativa: melee lateral reduzido, sem knockback */
        g.invuln_t = 0; g.knock_t = 0;
        hurt_player(2, g.px, g.py - 12);
        test_check(g.hp_half == g.max_hp_half - 1 && g.knock_t == 0,
                   "v12: defesa ativa reduz melee lateral",
                   buf, cap, &len, &fails);
        /* defesa ativa: costas continuam desprotegidas */
        g.invuln_t = 0;
        hurt_player(2, g.px - 12, g.py);
        test_check(g.hp_half == g.max_hp_half - 3,
                   "v12: defesa ativa nao protege costas",
                   buf, cap, &len, &fails);
        /* reforcado defendendo anula golpe leve lateral */
        g.hp_half = g.max_hp_half; g.invuln_t = 0;
        g.shield_reinforced = 1; g.shield_level = 1;
        hurt_player(1, g.px, g.py - 12);
        test_check(g.hp_half == g.max_hp_half,
                   "v12: reforcado anula golpe leve lateral defendendo",
                   buf, cap, &len, &fails);
        /* espelhado defendendo reflete lateral (R tambem) */
        g.invuln_t = 0; g.shield_level = 2;
        test_step(BTN_R, 0, 0);
        memset(g.projs, 0, sizeof g.projs);
        spawn_proj(0, g.px, g.py - 13, 0, 70, 0, 2, 100);
        update_projs();
        test_check(g.defending == 1 && g.projs[0].friendly &&
                   g.projs[0].reflected &&
                   g.hp_half == g.max_hp_half,
                   "v12: espelhado reflete lateral defendendo",
                   buf, cap, &len, &fails);
        test_step(0, 0, 0);
        g.shield_reinforced = 0; g.shield_level = 0;
        g.hp_half = g.max_hp_half; g.invuln_t = 0; g.knock_t = 0;

        /* B cancela/volta nos menus: pause, opcoes e loja */
        g.mode = MODE_PAUSE; g.pause_sel = 0;
        test_step(BTN_B, BTN_B, 0);
        test_check(g.mode == MODE_PLAY, "v11: B volta do pause",
                   buf, cap, &len, &fails);
        g.mode = MODE_OPTIONS; g.options_sel = 0;
        test_step(BTN_B, BTN_B, 0);
        test_check(g.mode == MODE_TITLE, "v11: B volta das opcoes",
                   buf, cap, &len, &fails);
        g.mode = MODE_SHOP; g.shop_npc = NPC_TOMAS; g.shop_sel = 0;
        test_step(BTN_B, BTN_B, 0);
        test_check(g.mode == MODE_PLAY, "v11: B sai da loja",
                   buf, cap, &len, &fails);

        /* v12: creditos no menu principal, paginado, B volta */
        g.mode = MODE_TITLE; g.has_save = 1; g.menu_sel = 5;
        g.flags[FL_GAME_BEATEN >> 3] &=
            (unsigned char)~(1 << (FL_GAME_BEATEN & 7));
        g.flags[FL_BOSS_ESPELHO >> 3] &=
            (unsigned char)~(1 << (FL_BOSS_ESPELHO & 7));
        g.flags[255 >> 3] &= (unsigned char)~(1 << (255 & 7));
        test_step(BTN_A, BTN_A, 0);
        test_check(g.mode == MODE_CREDITS_MENU && g.credits_page == 0,
                   "v12: menu principal abre os creditos",
                   buf, cap, &len, &fails);
        test_step(BTN_A, BTN_A, 0);
        test_check(g.mode == MODE_CREDITS_MENU && g.credits_page == 1,
                   "v12: A avanca a pagina dos creditos",
                   buf, cap, &len, &fails);
        test_step(BTN_LEFT, BTN_LEFT, 0);
        test_check(g.credits_page == 0,
                   "v12: esquerda volta a pagina dos creditos",
                   buf, cap, &len, &fails);
        test_step(BTN_B, BTN_B, 0);
        test_check(g.mode == MODE_TITLE,
                   "v12: B volta dos creditos ao titulo",
                   buf, cap, &len, &fails);
    }


    /* ---- v13: espada igual, waves, aranha, capa, rolamento ---- */
    {
        int dir, ok, hp0;
        float ex0, ey0;
        game_new(0);
        enter_room(R_VILA, 80, PLAY_Y + 60, 0);
        g.mode = MODE_PLAY;
        memset(g.enemies, 0, sizeof g.enemies);
        memset(g.projs, 0, sizeof g.projs);
        reset_runtime_statics();
        g.hp_half = g.max_hp_half; g.invuln_t = 999; g.powers = 0;
        g.sword_level = 0;

        /* espada: mesmo alcance/largura nas 4 direcoes */
        ok = 1;
        g.atk_t = 8; g.spin_t = 0;
        for (dir = 0; dir < 4; dir++) {
            float fx = (float)DIR_X[dir], fy = (float)DIR_Y[dir];
            float qx = fy, qy = -fx;        /* perpendicular */
            g.pdir = dir;
            if (!point_in_sword(g.px + fx * 24, g.py + fy * 24)) ok = 0;
            if (point_in_sword(g.px + fx * 28, g.py + fy * 28)) ok = 0;
            if (!point_in_sword(g.px + fx * 24 + qx * 14,
                                g.py + fy * 24 + qy * 14)) ok = 0;
            if (!point_in_sword(g.px + fx * 10 + qx * 16,
                                g.py + fy * 10 + qy * 16)) ok = 0;
            if (point_in_sword(g.px + fx * 10 + qx * 18,
                               g.py + fy * 10 + qy * 18)) ok = 0;
            if (!point_in_sword(g.px + fx * 6, g.py + fy * 6)) ok = 0;
            if (point_in_sword(g.px - fx * 12, g.py - fy * 12)) ok = 0;
        }
        g.sword_level = 1;
        for (dir = 0; dir < 4; dir++) {
            g.pdir = dir;
            if (!point_in_sword(g.px + DIR_X[dir] * 31,
                                g.py + DIR_Y[dir] * 31)) ok = 0;
            if (point_in_sword(g.px + DIR_X[dir] * 34,
                               g.py + DIR_Y[dir] * 34)) ok = 0;
        }
        g.sword_level = 0;
        g.hp_half = g.max_hp_half - 2;  /* raio normal do giro */
        g.atk_t = 0; g.spin_t = 10;
        for (dir = 0; dir < 4; dir++) {
            if (!point_in_sword(g.px + DIR_X[dir] * 21,
                                g.py + DIR_Y[dir] * 21)) ok = 0;
            if (point_in_sword(g.px + DIR_X[dir] * 24,
                               g.py + DIR_Y[dir] * 24)) ok = 0;
        }
        g.spin_t = 0;
        g.hp_half = g.max_hp_half;
        test_check(ok, "v13: espada/giro iguais nas 4 direcoes",
                   buf, cap, &len, &fails);

        /* wave/invocado: nasce longe, telegraph inofensivo, depois graca */
        memset(g.enemies, 0, sizeof g.enemies);
        g.invuln_t = 0; g.hp_half = g.max_hp_half;
        spawn_enemy_far(EN_SPIDER, g.px + 5, g.py);
        ok = g.enemies[0].alive &&
             distf(g.enemies[0].x, g.enemies[0].y, g.px, g.py) >=
                 WAVE_SPAWN_MIN_DIST - 0.1f &&
             g.enemies[0].state == ENEMY_STATE_SPAWNING &&
             g.enemies[0].t == ENEMY_SPAWN_TELEGRAPH_FRAMES;
        hp0 = g.enemies[0].hp;
        damage_enemy(0, 5, 0, 0, SRC_SWORD);
        ex0 = g.enemies[0].x; ey0 = g.enemies[0].y;
        g.enemies[0].x = g.px; g.enemies[0].y = g.py;   /* sobreposto */
        g.enemies[0].spawn_grace = 0;
        update_enemies();
        ok = ok && g.enemies[0].hp == hp0 &&
             g.hp_half == g.max_hp_half &&
             g.enemies[0].state == ENEMY_STATE_SPAWNING;
        g.enemies[0].x = ex0; g.enemies[0].y = ey0;
        for (i = 0; i < ENEMY_SPAWN_TELEGRAPH_FRAMES; i++) update_enemies();
        ok = ok && g.enemies[0].state == 0 && g.enemies[0].spawn_grace > 0;
        test_check(ok, "v13: wave nasce longe com telegraph e graca",
                   buf, cap, &len, &fails);

        /* sala de waves: 1a leva longe/telegraph; limpar chama a proxima */
        enter_room(R_CAMARA, 80, PLAY_Y + 88, 0);
        g.mode = MODE_PLAY; g.hp_half = g.max_hp_half; g.invuln_t = 0;
        ok = 1; n = 0;
        for (i = 0; i < MAX_ENEMIES; i++) {
            if (!g.enemies[i].alive) continue;
            n++;
            if (g.enemies[i].state != ENEMY_STATE_SPAWNING ||
                distf(g.enemies[i].x, g.enemies[i].y, g.px, g.py) <
                    WAVE_SPAWN_MIN_DIST - 0.1f)
                ok = 0;
            g.enemies[i].state = g.enemies[i].type == EN_LEEVER ? 2 : 0;
            g.enemies[i].hp = 1; g.enemies[i].spawn_grace = 0;
        }
        for (i = 0; i < MAX_ENEMIES; i++)
            if (g.enemies[i].alive) damage_enemy(i, 5, 0, 0, SRC_SWORD);
        hp0 = 0;
        for (i = 0; i < MAX_ENEMIES; i++) {
            if (!g.enemies[i].alive) continue;
            hp0++;
            if (g.enemies[i].state != ENEMY_STATE_SPAWNING ||
                distf(g.enemies[i].x, g.enemies[i].y, g.px, g.py) <
                    WAVE_SPAWN_MIN_DIST - 0.1f)
                ok = 0;
        }
        test_check(ok && n >= 3 && hp0 >= 3,
                   "v13: waves da sala longe, com aviso, sem nascer em cima",
                   buf, cap, &len, &fails);

        /* aranha justa: devagar, reacao atrasada, telegrafo antes do bote */
        game_new(0);
        enter_room(R_VILA, 80, PLAY_Y + 60, 0);
        g.mode = MODE_PLAY;
        memset(g.enemies, 0, sizeof g.enemies);
        memset(g.projs, 0, sizeof g.projs);
        reset_runtime_statics();
        g.hp_half = g.max_hp_half; g.invuln_t = 999;
        spawn_enemy(EN_SPIDER, g.px + 42, g.py);
        g.enemies[0].x = g.px + 42; g.enemies[0].y = g.py;
        g.enemies[0].home_x = g.enemies[0].x; g.enemies[0].home_y = g.py;
        g.enemies[0].state = 0; en_cd[0] = 999; en_seen_t[0] = 0;
        ex0 = g.enemies[0].x;
        for (i = 0; i < 60; i++) update_enemies();
        ok = ex0 - g.enemies[0].x > 6.0f && ex0 - g.enemies[0].x < 27.0f &&
             distf(g.enemies[0].x, g.enemies[0].y, g.px, g.py) > 12.0f;
        /* reacao com atraso: heroi some p/ o outro lado, ela nao vira ja */
        g.enemies[0].x = g.px - 42; g.enemies[0].y = g.py;
        en_seen_x[0] = g.enemies[0].x; en_seen_y[0] = g.py; en_seen_t[0] = 20;
        ex0 = g.enemies[0].x; ey0 = g.enemies[0].y;
        for (i = 0; i < 10; i++) update_enemies();
        ok = ok && distf(g.enemies[0].x, g.enemies[0].y, ex0, ey0) < 6.0f;
        /* telegrafo: para antes de botar; bote em linha reta */
        g.enemies[0].x = g.px + 30; g.enemies[0].y = g.py;
        g.enemies[0].state = 0; en_cd[0] = 0; en_seen_t[0] = 0;
        update_enemies();
        ok = ok && g.enemies[0].state == 1;
        ex0 = g.enemies[0].x;
        for (i = 0; i < 20; i++) update_enemies();
        ok = ok && g.enemies[0].state == 1 &&
             fabsf(g.enemies[0].x - ex0) < 2.0f;
        for (i = 0; i < 15 && g.enemies[0].state != 2; i++) update_enemies();
        ok = ok && g.enemies[0].state == 2 && g.enemies[0].vx < -60.0f;
        test_check(ok, "v13: aranha devagar, com atraso e telegrafo do bote",
                   buf, cap, &len, &fails);

        /* capa: ativa, inimigo perde o alvo, atacar desfaz, recarga */
        memset(g.enemies, 0, sizeof g.enemies);
        memset(g.projs, 0, sizeof g.projs);
        reset_runtime_statics();
        g.px = 80; g.py = PLAY_Y + 60; g.pdir = 3;
        g.hp_half = g.max_hp_half; g.invuln_t = 0;
        spawn_enemy(EN_OCTOROK, g.px + 35, g.py);
        g.enemies[0].x = g.px + 35; g.enemies[0].y = g.py;
        g.enemies[0].home_x = 140; g.enemies[0].home_y = g.py;
        g.enemies[0].spawn_grace = 0; en_cd[0] = 1;   /* atiraria ja */
        g.has_item[ITEM_INVIS_CAPE] = 1; g.selected = ITEM_INVIS_CAPE;
        g.item_cd = 0; g.invis_t = 0; g.invis_cd = 0;
        test_step(BTN_A, BTN_A, 0);
        ok = g.invis_t > 290;
        ex0 = g.enemies[0].x;
        for (i = 0; i < 60; i++) test_step(0, 0, 0);
        n = 0;
        for (i = 0; i < MAX_PROJ; i++) if (g.projs[i].alive) n++;
        ok = ok && n == 0 && g.enemies[0].x > ex0 + 4.0f &&
             g.hp_half == g.max_hp_half;
        test_step(BTN_Y, BTN_Y, 0);         /* atacar desfaz */
        ok = ok && g.invis_t == 0 && g.invis_cd > 400;
        for (i = 0; i < 16; i++) test_step(0, 0, 0);
        g.item_cd = 0;
        test_step(BTN_A, BTN_A, 0);         /* recarga: nao reativa */
        ok = ok && g.invis_t == 0;
        memset(g.enemies, 0, sizeof g.enemies);
        for (i = 0; i < 520 && g.invis_cd > 0; i++) test_step(0, 0, 0);
        g.item_cd = 0;
        test_step(BTN_A, BTN_A, 0);         /* recarga acabou: ativa */
        ok = ok && g.invis_t > 290;
        /* outro item desfaz */
        g.has_item[ITEM_BOOMERANG] = 1; g.selected = ITEM_BOOMERANG;
        g.item_cd = 0;
        test_step(BTN_A, BTN_A, 0);
        ok = ok && g.invis_t == 0 && g.invis_cd > 400;
        test_check(ok, "v13: capa some, perde alvo, atacar desfaz, recarga",
                   buf, cap, &len, &fails);

        /* capa x chefe: confuso procura e golpeia o ponto antigo */
        test_boss_setup(BOSS_ALDAN);
        g.px = 30; g.py = PLAY_Y + 60; g.pdir = 3;   /* longe da Lina */
        g.boss.x = 112; g.boss.y = PLAY_Y + 60; g.boss.state = 0;
        boss_cd = 5;
        g.has_item[ITEM_INVIS_CAPE] = 1; g.selected = ITEM_INVIS_CAPE;
        g.item_cd = 0; g.invis_t = 0; g.invis_cd = 0;
        test_step(BTN_A, BTN_A, 0);
        ok = g.invis_t > 290 && boss_confuse_t > 0;
        ex0 = g.boss.x;
        for (i = 0; i < 30; i++) test_step(0, 0, 0);
        ok = ok && g.boss.x < ex0 - 4.0f;   /* procura, nao fica parado */
        g.px = 130;                          /* Sofia mudou de lugar */
        for (i = 0; i < 220 && g.boss.state != 1; i++) test_step(0, 0, 0);
        ok = ok && g.boss.state == 1 &&
             g.boss.telegraph_x == 30;       /* golpeia onde viu, nao nela */
        test_check(ok, "v13: chefe confuso procura e golpeia o ponto antigo",
                   buf, cap, &len, &fails);

        /* bau extra unico em sala secreta; save antigo/novo da capa */
        {
            int rooms2 = 0, theme_ok = 0, rw_rooms = 0, r2, tx2, ty2;
            static const char old_save2[] =
                "version=1\nlang=0\nmusic_vol=3\nsfx_vol=2\n"
                "checkpoint_room=0\ncheckpoint_x=80.0\ncheckpoint_y=76.0\n"
                "hp_half=8\nmax_hp_half=8\nrupees=10\nkeys=0\n"
                "arrows=0\nbombs=0\npotions=0\nitems=511\nselected=8\n"
                "shield=0\nsecret_blade=0\npowers=0\nfragments=0\n"
                "kills=0\ndeaths=0\nplay_frames=100\n"
                "flags=0000000000000000000000000000000000000000000000000000000000000000\n";
            for (r2 = 0; r2 < ROOM_COUNT; r2++) {
                int ccount = 0;
                for (ty2 = 0; ty2 < GRID_H; ty2++)
                    for (tx2 = 0; tx2 < GRID_W; tx2++)
                        if (ROOMS[r2].grid[ty2] &&
                            ROOMS[r2].grid[ty2][tx2] == 'C')
                            ccount++;
                if (ccount == 2) {
                    rooms2++;
                    if (ROOMS[r2].theme == TH_SEGREDO) theme_ok = 1;
                }
                if (ROOMS[r2].chest_reward == RW_INVIS_CAPE) rw_rooms++;
            }
            game_new(0);
            enter_room(R_VILA, 80, PLAY_Y + 60, 0);
            g.mode = MODE_PLAY;
            chest2_tx = 8; chest2_ty = 4; g.extra_chest_opened_here = 0;
            open_extra_chest();
            ok = rooms2 == 1 && theme_ok && rw_rooms == 0 &&
                 g.has_item[ITEM_INVIS_CAPE] &&
                 g.selected == ITEM_INVIS_CAPE &&
                 flag_get(FL_INVIS_CAPE_CHEST) &&
                 tr(TX_INVIS_CAPE)[0] != 0;
            g.lang = 1;
            ok = ok && tr(TX_INVIS_CAPE)[0] != 0;
            g.lang = 0;
            g.mode = MODE_PLAY;
            n = game_serialize(ser, (int)sizeof ser);
            ok = ok && n > 0 && game_deserialize(ser) &&
                 g.has_item[ITEM_INVIS_CAPE] &&
                 g.selected == ITEM_INVIS_CAPE && g.invis_t == 0;
            ok = ok && game_deserialize(old_save2) &&
                 !g.has_item[ITEM_INVIS_CAPE] &&
                 g.has_item[ITEM_ICE_BOOTS] && g.rupees == 10;
            test_check(ok, "v13: capa em bau extra secreto; save antigo carrega",
                       buf, cap, &len, &fails);
        }

        /* rolamento atravessa inimigo e chefe sem dano/travar */
        game_new(0);
        enter_room(R_VILA, 45, PLAY_Y + 60, 0);
        g.mode = MODE_PLAY;
        memset(g.enemies, 0, sizeof g.enemies);
        memset(g.projs, 0, sizeof g.projs);
        reset_runtime_statics();
        g.px = 45; g.py = PLAY_Y + 60; g.pdir = 3;
        g.hp_half = g.max_hp_half; g.invuln_t = 0; g.roll_cd = 0;
        spawn_enemy(EN_SPIDER, 70, g.py);
        g.enemies[0].x = 70; g.enemies[0].y = g.py;
        g.enemies[0].home_x = 70; g.enemies[0].home_y = g.py;
        g.enemies[0].state = 3; g.enemies[0].t = 999;   /* parada */
        g.enemies[0].spawn_grace = 0;
        test_step(BTN_RIGHT | BTN_B, BTN_B, 0);
        for (i = 0; i < 24; i++) test_step(BTN_RIGHT, 0, 0);
        ok = g.px > g.enemies[0].x + 8.0f && g.hp_half == g.max_hp_half;
        /* fim sobreposto: resolve p/ ponto livre, sem dano */
        g.px = g.enemies[0].x; g.py = g.enemies[0].y;
        g.roll_t = 1; g.roll_vx = 148.0f; g.roll_vy = 0; g.invuln_t = 0;
        test_step(0, 0, 0);
        ok = ok && g.hp_half == g.max_hp_half &&
             distf(g.px, g.py, g.enemies[0].x, g.enemies[0].y) >= 9.9f &&
             can_stand_player(g.px, g.py);
        test_check(ok, "v13: rolamento atravessa inimigo; fim sobreposto resolve",
                   buf, cap, &len, &fails);
        test_boss_setup(BOSS_ALDAN);
        g.px = 60; g.py = PLAY_Y + 60; g.pdir = 3;
        g.boss.x = 85; g.boss.y = PLAY_Y + 60; g.boss.state = 0;
        boss_cd = 9999; g.roll_cd = 0; g.invuln_t = 0;
        g.hp_half = g.max_hp_half;
        test_step(BTN_RIGHT | BTN_B, BTN_B, 0);
        for (i = 0; i < 24; i++) test_step(BTN_RIGHT, 0, 0);
        test_check(g.px > g.boss.x + 8.0f && g.hp_half == g.max_hp_half,
                   "v13: rolamento atravessa chefe sem dano",
                   buf, cap, &len, &fails);

        /* ---- v13: ala Campos de Girassol (estrutura) ---- */
        {
            int r2, c_count, ok2 = 1;
            ok = ROOMS[R_TRILHA_PORTO].exit_s.to == R_GIRASSOL &&
                 ROOMS[R_TRILHA_PORTO].exit_s.flag == FL_BOSS_ECLIPSE &&
                 ROOMS[R_GIRASSOL].exit_n.to == R_TRILHA_PORTO &&
                 ROOMS[R_GIRASSOL].exit_e.to == R_MOINHO &&
                 ROOMS[R_MOINHO].exit_e.to == R_LAGOA &&
                 ROOMS[R_LAGOA].exit_e.to == R_ESPELHOS &&
                 ROOMS[R_ESPELHOS].exit_e.to == R_CELEIRO &&
                 ROOMS[R_CELEIRO].exit_e.to == R_COLINA &&
                 ROOMS[R_COLINA].exit_e.to == R_ALVORADA &&
                 ROOMS[R_ALVORADA].exit_w.to == R_COLINA &&
                 ROOMS[R_ALVORADA].exit_e.to == R_GIRASSOL &&
                 ROOMS[R_GIRASSOL].checkpoint &&
                 ROOMS[R_ESPELHOS].checkpoint && ROOMS[R_COLINA].checkpoint &&
                 ROOMS[R_CELEIRO].boss == BOSS_CORUJA &&
                 ROOMS[R_ALVORADA].boss == BOSS_GUARDIAO &&
                 ROOMS[R_ESPELHOS].puzzle == PZ_MIRROR_LIGHT &&
                 ROOMS[R_COLINA].puzzle == PZ_WEIGHT_SEQ &&
                 FL_BOSS_CORUJA == 193 && FL_BOSS_GUARDIAO == 194 &&
                 FL_POWER_VENTO_CALMO == 195 &&
                 FL_POWER_LUZ_ALVORADA == 196;
            for (r2 = R_GIRASSOL; r2 < ROOM_COUNT; r2++) {
                int tx2, ty2;
                c_count = 0;
                if (r2 <= R_ALVORADA && ROOMS[r2].theme != TH_GIRASSOL) ok2 = 0;
                if (ROOMS[r2].chest_reward == RW_INVIS_CAPE) ok2 = 0;
                for (ty2 = 0; ty2 < GRID_H; ty2++)
                    for (tx2 = 0; tx2 < GRID_W; tx2++)
                        if (ROOMS[r2].grid[ty2][tx2] == 'C') c_count++;
                if (c_count > 1) ok2 = 0;
            }
            ok = ok && ok2 &&
                 ROOMS[R_SEGREDO4].chest_reward > RW_NONE &&
                 ROOMS[R_SEGREDO5].chest_reward > RW_NONE &&
                 ROOMS[R_COLINA].chest_reward == RW_HEART_CONTAINER &&
                 ROOMS[R_LAGOA].chest_reward == RW_POTION_BIG;
            game_new(0);
            ok = ok && !flag_get(ROOMS[R_TRILHA_PORTO].exit_s.flag);
            flag_set(FL_BOSS_ECLIPSE);
            ok = ok && flag_get(ROOMS[R_TRILHA_PORTO].exit_s.flag);
            for (i = 0; i < 2; i++) {
                g.lang = i;
                ok = ok && tr(TX_POWER_VENTO_CALMO)[0] &&
                     tr(TX_POWER_VENTO_CALMO_D)[0] &&
                     tr(TX_POWER_LUZ_ALVORADA)[0] &&
                     tr(TX_POWER_LUZ_ALVORADA_D)[0] &&
                     (i ? dialog_get(DLG_CORUJA_PRE)->lines_en[0]
                        : dialog_get(DLG_CORUJA_PRE)->lines_pt[0]) &&
                     (i ? dialog_get(DLG_CORUJA_POS)->lines_en[0]
                        : dialog_get(DLG_CORUJA_POS)->lines_pt[0]) &&
                     (i ? dialog_get(DLG_GUARDIAO_PRE)->lines_en[0]
                        : dialog_get(DLG_GUARDIAO_PRE)->lines_pt[0]) &&
                     (i ? dialog_get(DLG_GUARDIAO_POS)->lines_en[0]
                        : dialog_get(DLG_GUARDIAO_POS)->lines_pt[0]) &&
                     (i ? ROOMS[R_GIRASSOL].objective_en[0]
                        : ROOMS[R_GIRASSOL].objective_pt[0]) &&
                     (i ? ROOMS[R_ESPELHOS].objective_en[0]
                        : ROOMS[R_ESPELHOS].objective_pt[0]) &&
                     (i ? ROOMS[R_COLINA].objective_en[0]
                        : ROOMS[R_COLINA].objective_pt[0]);
            }
            g.lang = 0;
            test_check(ok, "v13: ala Girassol ligada, gate pos-Eclipse, 2 chefes",
                       buf, cap, &len, &fails);
        }

        /* puzzles novos: espelhos e placas, com reset ao reentrar */
        game_new(0);
        enter_room(R_ESPELHOS, 80, PLAY_Y + 60, 0);
        g.mode = MODE_PLAY;
        ok = g.puzzle_step == 0;
        hit_tile(4, 4, SRC_SWORD);              /* espada nao acende */
        ok = ok && g.puzzle_step == 0;
        hit_tile(7, 2, SRC_ARROW);              /* ordem errada: zera */
        ok = ok && g.puzzle_step == 0;
        g.frame += 30;                          /* anti-duplo-acerto */
        hit_tile(4, 4, SRC_ARROW);
        ok = ok && g.puzzle_step == 1 && g.torches_lit == 1;
        enter_room(R_LAGOA, 80, PLAY_Y + 60, 0);
        enter_room(R_ESPELHOS, 80, PLAY_Y + 60, 0);
        ok = ok && g.puzzle_step == 0;      /* reset ao sair/entrar */
        hit_tile(4, 4, SRC_ARROW);
        hit_tile(7, 2, SRC_BOOMERANG);
        hit_tile(11, 4, SRC_ARROW);
        hit_tile(7, 7, SRC_BEAM);
        ok = ok && g.puzzle_step == 4 &&
             flag_get(FL_GATE_BASE + 33) && g.torches_lit == 15;
        test_check(ok, "v13: puzzle dos espelhos resolve e reseta",
                   buf, cap, &len, &fails);

        game_new(0);
        enter_room(R_COLINA, 80, PLAY_Y + 60, 0);
        g.mode = MODE_PLAY;
        g.px = 11 * TILE + 5; g.py = PLAY_Y + 5 * TILE + 5;
        puzzle_timers();                        /* leste primeiro: erro */
        ok = g.puzzle_step == 0;
        g.px = 80; g.py = PLAY_Y + 60; puzzle_timers();
        g.px = 7 * TILE + 5; g.py = PLAY_Y + 2 * TILE + 5;
        puzzle_timers();
        ok = ok && g.puzzle_step == 1;
        enter_room(R_CELEIRO, 80, PLAY_Y + 60, 0);
        enter_room(R_COLINA, 80, PLAY_Y + 60, 0);
        ok = ok && g.puzzle_step == 0;
        g.px = 80; g.py = PLAY_Y + 60;
        memset(g.blocks, 0, sizeof g.blocks);
        g.n_blocks = 1;                         /* bloco = peso */
        g.blocks[0].x = 7 * TILE + 5;
        g.blocks[0].y = PLAY_Y + 2 * TILE + 5;
        check_block_buttons();
        ok = ok && g.puzzle_step == 1;
        g.n_blocks = 0; g.puzzle_state = 0;
        g.px = 11 * TILE + 5; g.py = PLAY_Y + 5 * TILE + 5;
        puzzle_timers();
        g.px = 80; g.py = PLAY_Y + 60; puzzle_timers();
        g.px = 7 * TILE + 5; g.py = PLAY_Y + 7 * TILE + 5;
        puzzle_timers();
        g.px = 80; g.py = PLAY_Y + 60; puzzle_timers();
        g.px = 3 * TILE + 5; g.py = PLAY_Y + 5 * TILE + 5;
        puzzle_timers();
        ok = ok && g.puzzle_step == 4 &&
             flag_get(FL_GATE_BASE + 34) && g.torches_lit == 15;
        test_check(ok, "v13: placas de peso em sequencia resolvem e resetam",
                   buf, cap, &len, &fails);

        /* inimigos novos: spawn longe c/ aviso, tontura, comportamentos */
        {
            static const int types[4] = { EN_PORCO_ESPINHO, EN_SAPO,
                                          EN_CARANGUEJO, EN_FANTASMA };
            int k, seen_proj, seen_state;
            ok = 1;
            for (k = 0; k < 4; k++) {
                game_new(0);
                enter_room(R_GIRASSOL, 80, PLAY_Y + 60, 0);
                g.mode = MODE_PLAY;
                memset(g.enemies, 0, sizeof g.enemies);
                spawn_enemy_far(types[k], g.px, g.py);
                ok = ok && g.enemies[0].alive && g.enemies[0].state == 9 &&
                     distf(g.enemies[0].x, g.enemies[0].y, g.px, g.py) >=
                         WAVE_SPAWN_MIN_DIST - 0.1f;
                g.enemies[0].state = 0; g.enemies[0].spawn_grace = 0;
                damage_enemy(0, 0, 0, 0, SRC_BOOMERANG);
                ok = ok && g.enemies[0].stun_t > 0;
            }
            /* porco-espinho: leque, enrolado invulneravel */
            game_new(0);
            enter_room(R_GIRASSOL, 45, PLAY_Y + 60, 0);
            g.mode = MODE_PLAY;
            memset(g.enemies, 0, sizeof g.enemies);
            memset(g.projs, 0, sizeof g.projs);
            spawn_enemy(EN_PORCO_ESPINHO, 105, PLAY_Y + 60);
            g.enemies[0].x = 105; g.enemies[0].y = PLAY_Y + 60;
            en_cd[0] = 1; g.enemies[0].spawn_grace = 0;
            for (i = 0; i < 40; i++) update_enemies();
            seen_proj = 0;
            for (i = 0; i < MAX_PROJ; i++)
                if (g.projs[i].alive && g.projs[i].type == 6) seen_proj++;
            ok = ok && seen_proj >= 3;
            g.enemies[0].state = 2; g.enemies[0].t = 90;
            hp0 = g.enemies[0].hp;
            damage_enemy(0, 3, 90, 0, SRC_SWORD);
            ok = ok && g.enemies[0].hp == hp0;
            g.enemies[0].state = 3;
            damage_enemy(0, 1, 90, 0, SRC_SWORD);
            ok = ok && g.enemies[0].hp == hp0 - 1;
            /* sapo: pula e cospe */
            memset(g.enemies, 0, sizeof g.enemies);
            memset(g.projs, 0, sizeof g.projs);
            spawn_enemy(EN_SAPO, 105, PLAY_Y + 60);
            g.enemies[0].t = 1; g.enemies[0].spawn_grace = 0;
            seen_state = 0;
            for (i = 0; i < 160; i++) {
                update_enemies();
                if (g.enemies[0].state == 2) seen_state = 1;
            }
            g.enemies[0].state = 4; g.enemies[0].t = 1;
            update_enemies(); update_enemies();
            seen_proj = 0;
            for (i = 0; i < MAX_PROJ; i++)
                if (g.projs[i].alive && g.projs[i].type == 3) seen_proj++;
            ok = ok && seen_state && seen_proj >= 1;
            /* caranguejo: frente bloqueia, costas apanham */
            memset(g.enemies, 0, sizeof g.enemies);
            spawn_enemy(EN_CARANGUEJO, 105, PLAY_Y + 60);
            g.enemies[0].dir = 3; g.enemies[0].spawn_grace = 0;
            hp0 = g.enemies[0].hp;
            g.px = 80;                          /* de frente (oeste) */
            damage_enemy(0, 1, 90, 0, SRC_SWORD);
            ok = ok && g.enemies[0].hp == hp0;
            g.px = 130;                         /* pelas costas (leste) */
            g.enemies[0].dir = 3;               /* ainda olhando p/ leste */
            damage_enemy(0, 1, -90, 0, SRC_SWORD);
            ok = ok && g.enemies[0].hp == hp0 - 1;
            /* fantasma: some, reaparece longe, escondido intocavel */
            memset(g.enemies, 0, sizeof g.enemies);
            spawn_enemy(EN_FANTASMA, 100, PLAY_Y + 60);
            g.enemies[0].t = 1; g.enemies[0].spawn_grace = 0;
            seen_state = 0;
            for (i = 0; i < 260; i++) {
                update_enemies();
                if (g.enemies[0].state == 2 &&
                    distf(g.enemies[0].x, g.enemies[0].y, g.px, g.py) >=
                        WAVE_SPAWN_MIN_DIST - 0.1f)
                    seen_state = 1;
            }
            ok = ok && seen_state;
            g.enemies[0].state = 2; g.enemies[0].t = 40;
            g.enemies[0].x = g.px; g.enemies[0].y = g.py;
            hp0 = g.enemies[0].hp;
            damage_enemy(0, 3, 90, 0, SRC_SWORD);
            g.hp_half = g.max_hp_half; g.invuln_t = 0; g.roll_t = 0;
            update_enemies();
            ok = ok && g.enemies[0].hp == hp0 &&
                 g.hp_half == g.max_hp_half;
            g.enemies[0].state = 3; g.enemies[0].t = 40;
            g.enemies[0].x = 105; g.enemies[0].y = PLAY_Y + 60;
            damage_enemy(0, 1, 90, 0, SRC_SWORD);
            ok = ok && g.enemies[0].hp == hp0 - 1;
            /* invisibilidade: porco perde o alvo e nao atira */
            memset(g.enemies, 0, sizeof g.enemies);
            memset(g.projs, 0, sizeof g.projs);
            spawn_enemy(EN_PORCO_ESPINHO, 105, PLAY_Y + 60);
            g.enemies[0].t = 1; g.enemies[0].spawn_grace = 0;
            g.invis_t = 300;
            for (i = 0; i < 70; i++) update_enemies();
            seen_proj = 0;
            for (i = 0; i < MAX_PROJ; i++)
                if (g.projs[i].alive && !g.projs[i].friendly) seen_proj++;
            ok = ok && seen_proj == 0;
            g.invis_t = 0;
            /* crepusculo mais forte */
            g.twilight = 1;
            memset(g.enemies, 0, sizeof g.enemies);
            spawn_enemy(EN_PORCO_ESPINHO, 105, PLAY_Y + 60);
            ok = ok && g.enemies[0].hp == ENEMY_HP[EN_PORCO_ESPINHO] + 1;
            g.twilight = 0;
            test_check(ok, "v13: 4 inimigos novos (spawn/tontura/comportamento)",
                       buf, cap, &len, &fails);
        }

        /* chefes novos derrotaveis por bot nas janelas vulneraveis */
        {
            int boss_ids[2] = { BOSS_CORUJA, BOSS_GUARDIAO };
            int k, frames, reward_ok = 1;
            for (k = 0; k < 2; k++) {
                test_boss_setup(boss_ids[k]);
                g.max_hp_half = 20; g.hp_half = 20;
                hp0 = g.boss.hp;
                damage_boss(1, SRC_SWORD);      /* voando/escudo: nada */
                if (g.boss.hp != hp0) reward_ok = 0;
                for (frames = 0; frames < 60000 && g.boss.alive; frames++) {
                    g.invuln_t = 9999;          /* bot desvia de tudo */
                    g.hp_half = g.max_hp_half;
                    if (g.mode != MODE_PLAY) {
                        test_step(BTN_A, BTN_A, 0);
                        continue;
                    }
                    if (g.boss.state == 3) {
                        g.px = clampf(g.boss.x - 14.0f, 14, LW - 14);
                        g.py = g.boss.y; g.pdir = 3;
                        if (frames % 18 == 0)
                            test_step(BTN_Y, BTN_Y, 0);
                        else
                            test_step(0, 0, BTN_Y);
                    } else {
                        g.px = 30; g.py = PLAY_Y + 60;
                        test_step(0, 0, 0);
                    }
                }
                if (g.boss.alive) reward_ok = 0;
                for (frames = 0; frames < 900 && g.mode != MODE_PLAY;
                     frames++)
                    test_step(BTN_A, BTN_A, 0);
                if (k == 0)
                    reward_ok = reward_ok && (g.powers & POW_VENTO) &&
                                flag_get(FL_BOSS_CORUJA) &&
                                flag_get(FL_POWER_VENTO_CALMO);
                else
                    reward_ok = reward_ok && (g.powers & POW_LUZ_ALVORADA) &&
                                flag_get(FL_BOSS_GUARDIAO) &&
                                flag_get(FL_POWER_LUZ_ALVORADA);
            }
            /* cristal do altar derruba o escudo do Guardiao */
            game_new(0);
            enter_room(R_ALVORADA, 80, PLAY_Y + 60, 0);
            g.mode = MODE_PLAY;
            ok = g.boss.alive && g.boss.boss == BOSS_GUARDIAO &&
                 g.boss.state == 0;
            hit_tile(3, 2, SRC_ARROW);
            ok = ok && g.boss.state == 3;
            /* crepusculo: chefe novo ja nasce em furia */
            g.twilight = 1;
            enter_room(R_CELEIRO, 80, PLAY_Y + 60, 0);
            ok = ok && g.boss.boss == BOSS_CORUJA && g.boss.phase == 1;
            g.twilight = 0;
            test_check(reward_ok && ok,
                       "v13: Coruja/Guardiao derrotaveis; Vento/Luz; furia",
                       buf, cap, &len, &fails);
        }

        /* poderes novos: rolamento, coracao temporario, luz no escuro */
        game_new(0);
        g.powers |= POW_VENTO | POW_LUZ_ALVORADA;
        flag_set(FL_POWER_VENTO_CALMO);
        flag_set(FL_POWER_LUZ_ALVORADA);
        enter_room(R_VILA, 45, PLAY_Y + 60, 0);
        g.mode = MODE_PLAY;
        g.roll_cd = 0; g.roll_t = 0; g.invuln_t = 0;
        test_step(BTN_RIGHT | BTN_B, BTN_B, 0);
        ok = g.roll_t > 0 && g.roll_cd == 18;
        for (i = 0; i < 20; i++) test_step(BTN_RIGHT, 0, 0);
        ok = ok && g.roll_t == 0 && g.invuln_t >= 24;  /* graca maior */
        g.temp_heart_half = 0;
        enter_room(R_CELEIRO, 80, PLAY_Y + 60, 0);
        ok = ok && g.temp_heart_half >= 2;
        enter_room(R_CAVERNA, 80, PLAY_Y + 60, 0);
        ok = ok && g.dark_lit;
        test_check(ok, "v13: Vento Calmo e Luz da Alvorada funcionam",
                   buf, cap, &len, &fails);

        /* IA: sem repetir golpe, perto/longe, previsao, combo, finta */
        {
            int b2, prev, near_cnt, far_cnt, npat;
            ok = 1;
            game_new(0);
            enter_room(R_VILA, 55, PLAY_Y + 60, 0);
            g.mode = MODE_PLAY;
            for (b2 = BOSS_ALDAN; b2 <= BOSS_GUARDIAO; b2++) {
                g.boss.boss = b2; g.boss.phase = 0;
                boss_last_pattern = -1; prev = -1;
                npat = b2 == BOSS_ELIO ? 5 : b2 == BOSS_VERME ? 3 : 4;
                for (i = 0; i < 60; i++) {
                    int pat = boss_choose_pattern(npat, i % 2 ? 30.0f : 90.0f);
                    if (pat == prev || pat < 0 || pat >= npat) ok = 0;
                    prev = pat;
                }
            }
            g.boss.boss = BOSS_ALDAN; boss_last_pattern = -1;
            near_cnt = 0;
            for (i = 0; i < 300; i++)
                if (boss_choose_pattern(4, 28.0f) == 0) near_cnt++;
            boss_last_pattern = -1; far_cnt = 0;
            for (i = 0; i < 300; i++)
                if (boss_choose_pattern(4, 95.0f) == 0) far_cnt++;
            ok = ok && far_cnt > near_cnt + 40;
            /* previsao de rolamento */
            g.px = 60; g.py = PLAY_Y + 60;
            g.roll_t = 10; g.roll_vx = 148.0f; g.roll_vy = 0;
            g.invis_t = 0; boss_predict_roll = 1;
            ok = ok && boss_target_x() > g.px + 15.0f;
            boss_predict_roll = 0;
            ok = ok && boss_target_x() == g.px;
            g.roll_t = 0;
            /* combo de furia encurta uma vez */
            g.boss.phase = 1; boss_combo = 0;
            {
                int got = 0, guard;
                for (guard = 0; guard < 80 && !got; guard++)
                    if (boss_cd_base(120) == 42) got = 1;
                ok = ok && got && boss_cd_base(120) == 74;
            }
            g.boss.phase = 0;
            /* finta: desloca e recomeca telegrafo justo */
            test_boss_setup(BOSS_GUARDIAO);
            g.boss.phase = 1;
            ok = ok && 1;
            {
                int guard;
                boss_feint = 0;
                for (guard = 0; guard < 80 && !boss_feint; guard++)
                    boss_telegraph(0, 40);
                ex0 = g.boss.x;
                g.boss.t = boss_feint_frames;
                update_boss();
                ok = ok && boss_feint == 0 && g.boss.t == 40 &&
                     g.boss.x != ex0;
            }
            test_check(ok, "v13: IA chefes (distancia/sem loop/previsao/combo/finta)",
                       buf, cap, &len, &fails);
        }

        /* Giro da Aurora: mais dano que corte; raio maior de coracao cheio */
        {
            int dmg_spin, dmg_cut;
            game_new(0);
            enter_room(R_VILA, 80, PLAY_Y + 60, 0);
            g.mode = MODE_PLAY;
            memset(g.enemies, 0, sizeof g.enemies);
            spawn_enemy(EN_SPIDER, 101, PLAY_Y + 60);
            g.enemies[0].hp = 30; g.enemies[0].spawn_grace = 0;
            g.enemies[0].x = 101; g.enemies[0].y = PLAY_Y + 60;
            g.enemies[0].state = 0;
            g.pdir = 3; g.atk_t = 0; g.spin_t = 10;
            g.hp_half = g.max_hp_half - 2;
            enemy_hit_mark[0] = -1; swing_counter++;
            sword_hit_checks();
            dmg_spin = 30 - g.enemies[0].hp;
            g.enemies[0].hp = 30; g.enemies[0].hurt_t = 0;
            g.enemies[0].x = 101; g.enemies[0].y = PLAY_Y + 60;
            g.spin_t = 0; g.atk_t = 8;
            enemy_hit_mark[0] = -1; swing_counter++;
            sword_hit_checks();
            dmg_cut = 30 - g.enemies[0].hp;
            ok = dmg_spin > dmg_cut;
            test_boss_setup(BOSS_ALDAN);
            g.px = 80; g.py = PLAY_Y + 60; g.pdir = 3;
            g.boss.x = 95; g.boss.y = g.py; g.boss.state = 0;
            g.hp_half = g.max_hp_half - 2;
            g.atk_t = 0; g.spin_t = 10; boss_hit_mark = -1; swing_counter++;
            hp0 = g.boss.hp;
            sword_hit_checks();
            dmg_spin = hp0 - g.boss.hp;
            g.boss.hp = hp0; g.boss.hurt_t = 0;
            g.spin_t = 0; g.atk_t = 8; boss_hit_mark = -1; swing_counter++;
            sword_hit_checks();
            dmg_cut = hp0 - g.boss.hp;
            ok = ok && dmg_spin > dmg_cut;
            g.atk_t = 0; g.spin_t = 10;
            g.hp_half = g.max_hp_half - 2;
            ok = ok && spin_radius() == 22.0f &&
                 !point_in_sword(g.px + 24, g.py);
            g.hp_half = g.max_hp_half;
            ok = ok && spin_radius() > 22.0f &&
                 point_in_sword(g.px + 24, g.py);
            g.powers |= POW_LUZ;
            ok = ok && spin_radius() > 27.0f &&
                 point_in_sword(g.px + 29, g.py);
            g.spin_t = 0;
            test_check(ok, "v13: giro > corte; raio maior com coracoes cheios",
                       buf, cap, &len, &fails);
        }

        /* save: ala/poderes novos roundtrip; save antigo sem a ala */
        {
            static const char old_save3[] =
                "version=1\nlang=0\nmusic_vol=3\nsfx_vol=2\n"
                "checkpoint_room=0\ncheckpoint_x=80.0\ncheckpoint_y=76.0\n"
                "hp_half=8\nmax_hp_half=8\nrupees=10\nkeys=0\n"
                "arrows=0\nbombs=0\npotions=0\nitems=511\nselected=8\n"
                "shield=0\nsecret_blade=0\npowers=0\nfragments=0\n"
                "kills=0\ndeaths=0\nplay_frames=100\n"
                "flags=0000000000000000000000000000000000000000000000000000000000000000\n";
            game_new(0);
            flag_set(FL_BOSS_ECLIPSE);
            g.powers |= POW_VENTO | POW_LUZ_ALVORADA;
            flag_set(FL_POWER_VENTO_CALMO);
            flag_set(FL_POWER_LUZ_ALVORADA);
            enter_room(R_GIRASSOL, 80, PLAY_Y + 60, ENTER_CHECKPOINT);
            g.mode = MODE_PLAY;
            n = game_serialize(ser, (int)sizeof ser);
            ok = n > 0 && game_deserialize(ser) &&
                 g.checkpoint_room == R_GIRASSOL &&
                 (g.powers & POW_VENTO) && (g.powers & POW_LUZ_ALVORADA) &&
                 flag_get(FL_POWER_VENTO_CALMO) &&
                 flag_get(FL_POWER_LUZ_ALVORADA);
            ok = ok && game_deserialize(old_save3) &&
                 !(g.powers & POW_VENTO) &&
                 !flag_get(FL_BOSS_ECLIPSE) &&
                 !flag_get(FL_BOSS_CORUJA);
            test_check(ok, "v13: save da ala roundtrip; save antigo compativel",
                       buf, cap, &len, &fails);
        }

        /* v14: Continuar volta a sala/posicao exatas onde parou */
        {
            game_new(0);
            g.has_save = 1;
            enter_room(R_MOINHO, 43, PLAY_Y + 51, 0);
            g.mode = MODE_PLAY; g.pdir = 1;
            n = game_serialize(ser, (int)sizeof ser);   /* Select+Start */
            ok = n > 0 && game_deserialize(ser);
            game_continue();
            ok = ok && g.room == R_MOINHO &&
                 g.px > 42.0f && g.px < 44.0f &&
                 g.py > PLAY_Y + 50.0f && g.py < PLAY_Y + 52.0f &&
                 g.pdir == 1;
            /* pause -> menu principal tambem guarda o ponto exato */
            enter_room(R_CAMPO, 61, PLAY_Y + 37, 0);
            g.mode = MODE_PAUSE; g.pdir = 2;
            n = game_serialize(ser, (int)sizeof ser);
            ok = ok && n > 0 && game_deserialize(ser);
            game_continue();
            ok = ok && g.room == R_CAMPO &&
                 g.px > 60.0f && g.px < 62.0f &&
                 g.py > PLAY_Y + 36.0f && g.py < PLAY_Y + 38.0f &&
                 g.pdir == 2;
            test_check(ok, "v14: Continuar volta a sala/posicao exatas",
                       buf, cap, &len, &fails);
        }

        /* v14: save antigo sem resume cai no checkpoint; titulo c/ save */
        {
            static const char old_save4[] =
                "version=1\nlang=0\ncheckpoint_room=0\n"
                "checkpoint_x=80.0\ncheckpoint_y=76.0\n"
                "hp_half=8\nmax_hp_half=8\nflags="
                "0000000000000000000000000000000000000000000000000000000000000000\n";
            ok = game_deserialize(old_save4);
            g.has_save = 1;
            ok = ok && title_menu_count() == 6 &&
                 title_menu_action(0) == 0 && title_menu_action(2) == 2;
            game_continue();
            ok = ok && g.room == R_VILA && g.px > 79.0f && g.px < 81.0f;
            test_check(ok, "v14: save antigo compativel; Continuar no titulo",
                       buf, cap, &len, &fails);
        }

        /* v14: morte volta ao checkpoint; chefe selado nao salva dentro */
        {
            game_new(0);
            g.has_save = 1; g.potions_big = 0;
            g.checkpoint_room = R_VILA;
            g.checkpoint_x = 80; g.checkpoint_y = PLAY_Y + 60;
            enter_room(R_GIRASSOL, 50, PLAY_Y + 50, 0);
            g.mode = MODE_PLAY; g.hp_half = 1; g.invuln_t = 0;
            g.temp_heart_half = 0;
            hurt_player(2, g.px + 10, g.py);
            ok = g.mode == MODE_GAMEOVER &&
                 g.resume_room == R_VILA && g.resume_valid;
            /* chefe vivo e selado: resume cai no checkpoint pre-chefe */
            game_new(0);
            g.has_save = 1;
            g.checkpoint_room = R_GIRASSOL;
            g.checkpoint_x = 80; g.checkpoint_y = PLAY_Y + 60;
            enter_room(R_ALVORADA, 52, PLAY_Y + 88, 0);
            g.mode = MODE_PLAY;
            if (g.boss.alive) g.boss.sealed = 1;
            n = game_serialize(ser, (int)sizeof ser);
            ok = ok && n > 0 && game_deserialize(ser) &&
                 g.resume_room == R_GIRASSOL;
            test_check(ok, "v14: morte/chefe selado voltam ao checkpoint",
                       buf, cap, &len, &fails);
        }

        /* v14: faixinha de botoes so na sala certa e so na mudanca */
        {
            game_new(0);
            g.has_save = 1;
            enter_room(R_MOINHO, 40, PLAY_Y + 66, 0);
            g.mode = MODE_PLAY; g.toast_t = 0; g.toast[0] = 0;
            check_block_buttons();            /* linha de base: sem toast */
            ok = g.toast_t == 0;
            g.blocks[0].x = 65; g.blocks[0].y = PLAY_Y + 65;
            check_block_buttons();            /* 0 -> 1: toast na sala certa */
            ok = ok && g.toast_t > 0 && strstr(g.toast, "1 de 2") != NULL;
            /* entrar numa sala sem botoes limpa a faixinha */
            enter_room(R_CAMPO, 80, PLAY_Y + 66, 0);
            ok = ok && g.toast_t == 0;
            check_block_buttons();
            ok = ok && g.toast_t == 0;
            test_check(ok, "v14: faixinha so na sala do puzzle, na mudanca",
                       buf, cap, &len, &fails);
        }
    }

    /* ---- v15: visual crepusculo, dialogo qualquer botao, corpos,
     * espada pelo sprite (slime!), obstaculos e cantos ---- */
    {
        static const int DBTNS[8] = { BTN_Y, BTN_A, BTN_B, BTN_X,
                                      BTN_L, BTN_R, BTN_START, BTN_SELECT };
        int k, ok, hp0;
        /* dialogo: qualquer botao completa/avanca; guarda inicial */
        ok = 1;
        for (k = 0; k < 8; k++) {
            int line0, chars0;
            game_new(0);
            enter_room(R_VILA, 80, PLAY_Y + 60, 0);
            g.mode = MODE_PLAY; pending_shop = -1; pending_seal_msg = 0;
            start_dialog(DLG_LINA, 0);
            test_step(DBTNS[k], DBTNS[k], 0);   /* mesmo aperto: nao pula */
            if (g.mode != MODE_DIALOG || g.dialog_line != 0) ok = 0;
            for (i = 0; i < 10; i++) test_step(0, 0, 0);
            line0 = g.dialog_line; chars0 = g.dialog_chars;
            test_step(DBTNS[k], DBTNS[k], 0);
            if (g.mode == MODE_DIALOG && g.dialog_line == line0 &&
                g.dialog_chars <= chars0) ok = 0;
            for (i = 0; i < 10; i++) test_step(0, 0, 0);
            test_step(DBTNS[k], DBTNS[k], 0);
            if (g.mode == MODE_DIALOG && g.dialog_line == line0) ok = 0;
        }
        test_check(ok, "v15: qualquer botao avanca dialogo (c/ guarda)",
                   buf, cap, &len, &fails);
        /* fechar dialogo nao vaza o aperto p/ o jogo */
        ok = 1;
        for (k = 0; k < 8; k++) {
            game_new(0);
            enter_room(R_VILA, 80, PLAY_Y + 60, 0);
            g.mode = MODE_PLAY; pending_shop = -1; pending_seal_msg = 0;
            memset(g.enemies, 0, sizeof g.enemies);
            memset(g.projs, 0, sizeof g.projs);
            g.has_item[ITEM_BOOMERANG] = 1; g.has_item[ITEM_BOW] = 1;
            g.selected = ITEM_BOOMERANG; g.item_cd = 0;
            g.atk_t = 0; g.roll_t = 0; g.roll_cd = 0; arrow_type = 0;
            start_dialog(DLG_LINA, 0);
            g.dialog_line = dialog_line_count(dialog_get(DLG_LINA)) - 1;
            g.dialog_chars = 999; dialog_age = 99;
            test_step(DBTNS[k], DBTNS[k], 0);       /* fecha */
            if (g.mode != MODE_PLAY) ok = 0;
            for (i = 0; i < 6; i++) test_step(DBTNS[k], 0, 0); /* segurado */
            test_step(0, 0, DBTNS[k]);              /* solta */
            for (i = 0; i < 4; i++) test_step(0, 0, 0);
            if (g.mode != MODE_PLAY || g.atk_t > 0 || g.spin_t > 0 ||
                g.roll_t > 0 || g.selected != ITEM_BOOMERANG ||
                g.defending || arrow_type != 0) ok = 0;
            for (i = 0; i < MAX_PROJ; i++)
                if (g.projs[i].alive) ok = 0;
        }
        test_check(ok, "v15: fechar dialogo nao vaza ataque/item/etc",
                   buf, cap, &len, &fails);

        /* corpos: sobreposto separa sem dano injusto (slime, tonto,
         * mini da divisao, copia de chefe) */
        ok = 1;
        {
            static const int OT[4] = { EN_SLIME, EN_SLIME,
                                       EN_MINI_SLIME, EN_SPIDER };
            for (k = 0; k < 4; k++) {
                game_new(0);
                enter_room(R_CAMPO, 80, PLAY_Y + 60, 0);
                g.mode = MODE_PLAY;
                memset(g.enemies, 0, sizeof g.enemies);
                reset_runtime_statics();
                g.px = 80; g.py = PLAY_Y + 60; g.pdir = 3;
                g.hp_half = g.max_hp_half; g.invuln_t = 0; g.roll_t = 0;
                spawn_enemy(OT[k], 120, PLAY_Y + 60);
                g.enemies[0].x = g.px; g.enemies[0].y = g.py;
                g.enemies[0].state = 0; g.enemies[0].spawn_grace = 999;
                if (k == 1) g.enemies[0].stun_t = 90;      /* tonto */
                if (k == 3) { copy_enemy[0] = 1; g.enemies[0].t = 300; }
                update_enemies();
                if (distf(g.enemies[0].x, g.enemies[0].y, g.px, g.py) < 9.5f)
                    ok = 0;
                if (g.hp_half != g.max_hp_half) ok = 0;
            }
        }
        test_check(ok, "v15: sobreposto separa sem dano injusto",
                   buf, cap, &len, &fails);

        /* espada/giro acertam colado em qualquer direcao */
        ok = 1;
        for (k = 0; k < 4; k++) {
            game_new(0);
            enter_room(R_CAMPO, 80, PLAY_Y + 60, 0);
            g.mode = MODE_PLAY;
            memset(g.enemies, 0, sizeof g.enemies);
            reset_runtime_statics();
            g.px = 80; g.py = PLAY_Y + 60; g.pdir = k;
            g.sword_level = 0; g.secret_blade = 0; g.powers = 0;
            spawn_enemy(EN_SLIME, 120, PLAY_Y + 60);
            g.enemies[0].x = g.px; g.enemies[0].y = g.py;
            g.enemies[0].hp = 30; g.enemies[0].state = 0;
            g.enemies[0].spawn_grace = 0;
            g.atk_t = 8; g.spin_t = 0;
            enemy_hit_mark[0] = -1; swing_counter++;
            sword_hit_checks();
            if (g.enemies[0].hp >= 30) ok = 0;
            g.enemies[0].hp = 30; g.atk_t = 0; g.spin_t = 10;
            enemy_hit_mark[0] = -1; swing_counter++;
            sword_hit_checks();
            if (g.enemies[0].hp >= 30) ok = 0;
            g.spin_t = 0;
        }
        test_check(ok, "v15: espada/giro acertam colado nas 4 direcoes",
                   buf, cap, &len, &fails);

        /* slime verde: ponta do arco, diagonal, canto, pulo, achatado,
         * divisao (minis apanham ja, mesmo com graca de contato) */
        game_new(0);
        enter_room(R_CAMPO, 80, PLAY_Y + 60, 0);
        g.mode = MODE_PLAY;
        memset(g.enemies, 0, sizeof g.enemies);
        reset_runtime_statics();
        g.px = 80; g.py = PLAY_Y + 60; g.pdir = 3;
        g.sword_level = 0; g.secret_blade = 0; g.powers = 0;
        g.hp_half = g.max_hp_half - 2; g.invuln_t = 999;
        spawn_enemy(EN_SLIME, 120, PLAY_Y + 60);
        ok = 1;
        /* alcance maximo: centro a 34px, borda do sprite na ponta */
        g.enemies[0].x = g.px + 34; g.enemies[0].y = g.py;
        g.enemies[0].hp = 30; g.enemies[0].state = 0;
        g.enemies[0].spawn_grace = 0;
        g.atk_t = 8; g.spin_t = 0;
        enemy_hit_mark[0] = -1; swing_counter++;
        sword_hit_checks();
        if (g.enemies[0].hp >= 30) ok = 0;
        /* uma vez por golpe, mesmo chamando de novo no mesmo swing */
        hp0 = g.enemies[0].hp;
        sword_hit_checks();
        if (g.enemies[0].hp != hp0) ok = 0;
        /* diagonal */
        g.enemies[0].x = g.px + 24; g.enemies[0].y = g.py + 24;
        g.enemies[0].hp = 30;
        enemy_hit_mark[0] = -1; swing_counter++;
        sword_hit_checks();
        if (g.enemies[0].hp >= 30) ok = 0;
        /* pulando (state 1) e achatado (state 0) */
        g.enemies[0].x = g.px + 20; g.enemies[0].y = g.py;
        g.enemies[0].state = 1; g.enemies[0].hp = 30;
        enemy_hit_mark[0] = -1; swing_counter++;
        sword_hit_checks();
        if (g.enemies[0].hp >= 30) ok = 0;
        g.enemies[0].state = 0; g.enemies[0].hp = 30;
        enemy_hit_mark[0] = -1; swing_counter++;
        sword_hit_checks();
        if (g.enemies[0].hp >= 30) ok = 0;
        /* canto do mapa: slime no canto, Sofia encarando p/ ele */
        g.px = 26; g.py = PLAY_Y + 26; g.pdir = 2;
        g.enemies[0].x = 15; g.enemies[0].y = PLAY_Y + 15;
        g.enemies[0].hp = 30;
        enemy_hit_mark[0] = -1; swing_counter++;
        sword_hit_checks();
        if (g.enemies[0].hp >= 30) ok = 0;
        g.atk_t = 0;
        /* divisao: minis nascem e ja apanham (graca e so de contato) */
        memset(g.enemies, 0, sizeof g.enemies);
        reset_runtime_statics();
        g.px = 80; g.py = PLAY_Y + 60; g.pdir = 3;
        spawn_enemy(EN_SLIME, 120, PLAY_Y + 60);
        g.enemies[0].x = g.px + 18; g.enemies[0].y = g.py;
        g.enemies[0].hp = 1; g.enemies[0].state = 1;
        g.enemies[0].spawn_grace = 0;
        damage_enemy(0, 5, 60, 0, SRC_SWORD);
        n = 0;
        for (i = 0; i < MAX_ENEMIES; i++) {
            if (!g.enemies[i].alive || g.enemies[i].type != EN_MINI_SLIME)
                continue;
            n++;
            g.enemies[i].x = g.px + 18; g.enemies[i].y = g.py;
            hp0 = g.enemies[i].hp;
            g.atk_t = 8; enemy_hit_mark[i] = -1; swing_counter++;
            sword_hit_checks();
            if (g.enemies[i].alive && g.enemies[i].hp >= hp0) ok = 0;
        }
        if (n != 2) ok = 0;
        g.atk_t = 0; g.invuln_t = 0;
        test_check(ok, "v15: slime apanha ponta/diagonal/canto/pulo/divisao",
                   buf, cap, &len, &fails);

        /* espada atravessa obstaculo; parede da sala continua limite */
        game_new(0);
        enter_room(R_CAMARA, 35, PLAY_Y + 36, 0);
        g.mode = MODE_PLAY;
        memset(g.enemies, 0, sizeof g.enemies);
        reset_runtime_statics();
        g.px = 35; g.py = PLAY_Y + 36; g.pdir = 3; g.invuln_t = 999;
        g.sword_level = 0; g.secret_blade = 0; g.powers = 0;
        spawn_enemy(EN_SLIME, 95, PLAY_Y + 36);
        g.enemies[0].x = 58; g.enemies[0].y = PLAY_Y + 36; /* tras do pilar */
        g.enemies[0].hp = 30; g.enemies[0].state = 0;
        g.enemies[0].spawn_grace = 0;
        g.atk_t = 8; g.spin_t = 0;
        enemy_hit_mark[0] = -1; swing_counter++;
        sword_hit_checks();
        ok = g.enemies[0].hp < 30 &&
             sword_los_clear(58, PLAY_Y + 36) &&
             !sword_los_clear(5, g.py);
        g.atk_t = 0; g.invuln_t = 0;
        test_check(ok, "v15: espada atravessa obstaculo, nao a parede",
                   buf, cap, &len, &fails);

        /* IA: inimigo no canto sai p/ area aberta/direcao da Sofia */
        game_new(0);
        enter_room(R_CAMPO, 55, PLAY_Y + 55, 0);
        g.mode = MODE_PLAY;
        memset(g.enemies, 0, sizeof g.enemies);
        reset_runtime_statics();
        g.px = 55; g.py = PLAY_Y + 55; g.invuln_t = 999; g.roll_t = 0;
        spawn_enemy(EN_ARCHER, 120, PLAY_Y + 60);
        g.enemies[0].x = 16; g.enemies[0].y = PLAY_Y + 84;  /* canto */
        g.enemies[0].home_x = g.enemies[0].x;
        g.enemies[0].home_y = g.enemies[0].y;
        g.enemies[0].state = 0; g.enemies[0].spawn_grace = 0;
        en_cd[0] = 9999;
        for (i = 0; i < 120; i++) update_enemies();
        ok = g.enemies[0].x > 30.0f && g.enemies[0].y < PLAY_Y + 80.0f;
        g.invuln_t = 0;
        test_check(ok, "v15: inimigo sai do canto p/ area aberta",
                   buf, cap, &len, &fails);
    }


    /* ---- v16: sinalizacao, mapa, segredo, controles, Cavernas ---- */
    {
        int ok;
        /* save antigo pos-Eclipse sem visited/aviso: aviso 1x ao
         * Continuar, mapa derivado, ala acessivel */
        game_new(0);
        flag_set(FL_BOSS_ECLIPSE); flag_set(FL_GAME_BEATEN);
        flag_set(FL_ACT3_STARTED); flag_set(177); /* intro Trilha vista */
        g.checkpoint_room = R_TRILHA_PORTO;
        g.resume_room = R_TRILHA_PORTO; g.resume_valid = 1;
        g.resume_x = 80; g.resume_y = PLAY_Y + 55; g.resume_dir = 0;
        memset(g.visited, 0, sizeof g.visited);
        n = game_serialize(ser, (int)sizeof ser);
        /* remove a linha visited= p/ simular save pre-v16 */
        { char *v = strstr(ser, "visited=");
          if (v) { char *e = strchr(v, '\n');
                   if (e) memmove(v, e + 1, strlen(e + 1) + 1); } }
        ok = game_deserialize(ser) && game_room_visited(R_PORTO) &&
             game_room_visited(R_ECLIPSE) &&
             !game_room_visited(R_GIRASSOL) &&
             game_map_room_shown(R_GIRASSOL) == 1 &&
             game_map_room_shown(R_SEGREDO4) == 0;
        test_check(ok, "v16: save antigo deriva mapa, segredo oculto",
                   buf, cap, &len, &fails);
        game_continue();
        ok = g.mode == MODE_DIALOG && g.dialog_id == DLG_GIRASSOL_AVISO &&
             flag_get(FL_GIRASSOL_AVISO);
        test_check(ok, "v16: Continuar pos-Eclipse mostra aviso 1x",
                   buf, cap, &len, &fails);
        g.mode = MODE_PLAY;
        game_continue();
        test_check(g.mode == MODE_PLAY,
                   "v16: aviso nao repete no Continuar seguinte",
                   buf, cap, &len, &fails);
        enter_room(R_TRILHA_PORTO, 80, PLAY_Y + 55, 0);
        g.mode = MODE_PLAY;
        ok = strstr(game_objective(), "Girass") != NULL;
        enter_room(R_GIRASSOL, 80, PLAY_Y + 55, 0);
        g.mode = MODE_PLAY;
        ok = ok && game_room_visited(R_GIRASSOL) &&
             strstr(game_objective(), "girassois") != NULL;
        flag_set(FL_BOSS_CORUJA);
        enter_room(R_PORTO, 80, PLAY_Y + 55, 0);
        g.mode = MODE_PLAY;
        ok = ok && strstr(game_objective(), "altar") != NULL;
        flag_set(FL_BOSS_GUARDIAO);
        ok = ok && strstr(game_objective(), "Cavernas") != NULL;
        test_check(ok, "v16: objetivo Girassol->altar->Cavernas",
                   buf, cap, &len, &fails);
        /* aviso das Cavernas p/ quem ja tinha o Guardiao */
        game_continue();
        ok = g.mode == MODE_DIALOG && g.dialog_id == DLG_CRISTAL_AVISO &&
             flag_get(FL_CRISTAL_AVISO);
        test_check(ok, "v16: Continuar pos-Guardiao avisa Cavernas",
                   buf, cap, &len, &fails);
        g.mode = MODE_PLAY;
        enter_room(R_GIRASSOL, 80, PLAY_Y + 55, 0);
        g.mode = MODE_PLAY;
        enter_room(R_CRISTAL_ENTRADA, 80, PLAY_Y + 30, 0);
        g.mode = MODE_PLAY;
        test_check(game_room_visited(R_CRISTAL_ENTRADA) &&
                   game_map_room_shown(R_CRISTAL_GALERIA) == 1 &&
                   game_map_room_shown(R_SEGREDO6) == 0,
                   "v16: Cavernas no mapa, segredo novo oculto",
                   buf, cap, &len, &fails);
        /* visited roundtrip + NG+ mantem mapa */
        n = game_serialize(ser, (int)sizeof ser);
        ok = game_deserialize(ser) &&
             game_room_visited(R_CRISTAL_ENTRADA);
        game_new(1);
        ok = ok && game_room_visited(R_CRISTAL_ENTRADA);
        test_check(ok, "v16: visited salva/carrega e NG+ mantem",
                   buf, cap, &len, &fails);
        /* controles: Select mapa, L flecha, R escudo */
        game_new(0);
        enter_room(R_VILA, 80, PLAY_Y + 55, 0);
        g.mode = MODE_PLAY; arrow_type = 0;
        test_step(0, BTN_SELECT, 0);
        ok = g.mode == MODE_MAP && g.map_cx == MAP_X[R_VILA] &&
             g.map_cy == MAP_Y[R_VILA];
        test_step(0, BTN_RIGHT, 0);
        ok = ok && g.map_cx == MAP_X[R_VILA] + 1;
        test_step(0, BTN_B, 0);
        ok = ok && g.mode == MODE_PLAY;
        test_step(BTN_L, BTN_L, 0);
        ok = ok && arrow_type == 1 && !g.defending;
        test_step(0, 0, BTN_L);
        test_step(BTN_R, 0, 0);
        ok = ok && g.defending == 1 && arrow_type == 1;
        test_step(0, 0, BTN_R);
        test_check(ok, "v16: Select mapa, L flecha, R escudo",
                   buf, cap, &len, &fails);
        /* pause: Mapa e o 2o item, SELECT tambem abre */
        g.mode = MODE_PAUSE; g.pause_sel = 1;
        test_step(0, BTN_A, 0);
        ok = g.mode == MODE_MAP;
        test_step(0, BTN_B, 0);
        ok = ok && g.mode == MODE_PAUSE;
        test_step(0, BTN_SELECT, 0);
        ok = ok && g.mode == MODE_MAP;
        test_step(0, BTN_START, 0);
        ok = ok && g.mode == MODE_PAUSE;
        test_check(ok, "v16: pause Mapa + atalho Select, volta ao pause",
                   buf, cap, &len, &fails);
        /* dica de segredo: jingle + brilhinhos, some apos descobrir */
        game_new(0);
        enter_room(R_MOINHO, 80, PLAY_Y + 55, 0);
        g.mode = MODE_PLAY;
        ok = g.secret_hint_t > 0;
        { int k, parts = 0;
          for (k = 0; k < 130; k++) test_step(0, 0, 0);
          for (k = 0; k < MAX_PARTICLES; k++)
              if (g.parts[k].alive) parts++;
          ok = ok && parts > 0; }
        flag_set(FL_SECRET_BASE + 7);
        enter_room(R_MOINHO, 80, PLAY_Y + 55, 0);
        ok = ok && g.secret_hint_t == 0;
        test_check(ok, "v16: dica de segredo no ar, some ao descobrir",
                   buf, cap, &len, &fails);
        /* inimigos novos: cristalino blindado de frente, tonto apanha */
        game_new(0);
        enter_room(R_CRISTAL_GALERIA, 55, PLAY_Y + 55, 0);
        g.mode = MODE_PLAY;
        memset(g.enemies, 0, sizeof g.enemies);
        spawn_enemy(EN_CRISTALINO, 100, PLAY_Y + 55);
        g.enemies[0].x = 100; g.enemies[0].y = PLAY_Y + 55;
        g.enemies[0].dir = 2; g.enemies[0].state = 0;
        g.enemies[0].spawn_grace = 0; g.enemies[0].stun_t = 0;
        { int hp0 = g.enemies[0].hp;
          damage_enemy(0, 2, 60, 0, SRC_SWORD);   /* de frente */
          ok = g.enemies[0].hp == hp0;
          damage_enemy(0, 2, -60, 0, SRC_SWORD);  /* pelas costas */
          ok = ok && g.enemies[0].hp == hp0 - 2; }
        spawn_enemy(EN_VAGALUME, 60, PLAY_Y + 30);
        spawn_enemy(EN_ESCORPIAO, 120, PLAY_Y + 80);
        ok = ok && g.enemies[1].alive && g.enemies[2].alive;
        test_check(ok, "v16: cristalino blindado, vagalume/escorpiao",
                   buf, cap, &len, &fails);
        /* chefes novos: vulnerabilidade e poderes */
        test_boss_setup(BOSS_PRISMA);
        g.boss.state = 0;
        damage_boss(1, SRC_SWORD);
        ok = g.boss.hp == g.boss.max_hp;
        g.boss.state = 3;
        damage_boss(1, SRC_SWORD);
        ok = ok && g.boss.hp < g.boss.max_hp;
        test_boss_setup(BOSS_CORACAO);
        g.boss.state = 6;
        damage_boss(1, SRC_SWORD);
        ok = ok && g.boss.hp == g.boss.max_hp;
        g.boss.state = 0;
        damage_boss(1, SRC_SWORD);
        ok = ok && g.boss.hp < g.boss.max_hp;
        test_check(ok, "v16: Prisma/Coracao vulnerabilidade certa",
                   buf, cap, &len, &fails);
        /* melhorias: manto reduz, botas rolam mais, aurora regenera */
        game_new(0);
        enter_room(R_VILA, 80, PLAY_Y + 55, 0);
        g.mode = MODE_PLAY;
        { int tx;
          apply_reward(RW_CRYSTAL_MANTLE, &tx);
          apply_reward(RW_CRYSTAL_BOOTS, &tx); }
        ok = g.shield_level == 3 && g.crystal_boots;
        g.hp_half = g.max_hp_half; g.invuln_t = 0; g.defending = 0;
        hurt_player(2, g.px + 12, g.py);
        ok = ok && g.hp_half == g.max_hp_half - 1;
        g.powers |= POW_AURORA_ETERNA;
        g.hp_half = 4; g.since_hurt_t = 0; mare_t = 419;
        mare_update();
        ok = ok && g.hp_half == 5;
        test_check(ok, "v16: Manto/Botas/Aurora Eterna funcionam",
                   buf, cap, &len, &fails);
        /* como jogar no menu */
        g.has_save = 1;
        memset(g.flags, 0, sizeof g.flags);
        ok = title_menu_count() == 6 && title_menu_action(4) == 7;
        flag_set(FL_GAME_BEATEN);
        ok = ok && title_menu_count() == 8 && title_menu_action(6) == 7;
        g.mode = MODE_TITLE; g.menu_sel = 6;
        test_step(0, BTN_A, 0);
        ok = ok && g.mode == MODE_HOWTO && g.credits_page == 0;
        test_step(0, BTN_A, 0);
        ok = ok && g.mode == MODE_HOWTO && g.credits_page == 1;
        test_step(0, BTN_B, 0);
        ok = ok && g.mode == MODE_TITLE;
        test_check(ok, "v16: Como jogar no menu, 2 paginas",
                   buf, cap, &len, &fails);
    }

    /* v17: nascimento de transicao nunca dentro de parede/obstaculo.
     * Reproduz o ponto de entrada de start_transition p/ TODAS as
     * saidas de todas as salas e exige can_stand_player apos entrar
     * (flags todas abertas: grades/paredes rachadas destravadas). */
    {
        int room, side, bad = 0, total = 0;
        game_new(0);
        memset(g.flags, 0xFF, sizeof g.flags);
        g.mode = MODE_PLAY; g.arena = 0; g.twilight = 0;
        arena_saved_valid = 0;
        for (room = 0; room < ROOM_COUNT; room++) {
            const RoomDef *r = &ROOMS[room];
            for (side = 0; side < 4; side++) {
                const ExitDef *ex = exit_for_side(r, side);
                const RoomDef *nr;
                float ex_x, ex_y;
                if (ex->to < 0 || ex->to >= ROOM_COUNT) continue;
                nr = &ROOMS[ex->to];
                if (side == 0) {
                    ex_x = door_lane_center(nr, 2);
                    ex_y = PLAY_Y + PLAY_H - 9;
                } else if (side == 2) {
                    ex_x = door_lane_center(nr, 0);
                    ex_y = PLAY_Y + 10;
                } else if (side == 1) {
                    ex_x = 11;
                    ex_y = door_lane_center(nr, 3);
                } else {
                    ex_x = LW - 11;
                    ex_y = door_lane_center(nr, 1);
                }
                enter_room(ex->to, ex_x, ex_y, 0);
                g.mode = MODE_PLAY; g.arena = 0; arena_saved_valid = 0;
                total++;
                if (!can_stand_player(g.px, g.py)) bad++;
            }
        }
        test_check(bad == 0 && total > 100,
                   "v17: todo nascimento de transicao em ponto livre",
                   buf, cap, &len, &fails);
        /* salas secretas: do nascimento alcanca o bau e a saida (BFS) */
        {
            static const int secrets[6] = { R_SEGREDO1, R_SEGREDO2,
                R_SEGREDO3, R_SEGREDO4, R_SEGREDO5, R_SEGREDO6 };
            int si, sbad = 0;
            for (si = 0; si < 6; si++) {
                const RoomDef *r = &ROOMS[secrets[si]];
                int vis[GRID_W * GRID_H];
                int queue[GRID_W * GRID_H];
                int qh = 0, qt = 0, start_tx, start_ty, ok_chest = 0;
                int ok_exit = 0, d;
                memset(g.flags, 0xFF, sizeof g.flags);
                enter_room(secrets[si], 80, PLAY_Y + 55, 0);
                g.mode = MODE_PLAY;
                memset(vis, 0, sizeof vis);
                start_tx = clampi((int)(g.px / TILE), 0, GRID_W - 1);
                start_ty = clampi((int)((g.py - PLAY_Y) / TILE),
                                  0, GRID_H - 1);
                queue[qt++] = start_ty * GRID_W + start_tx;
                vis[start_ty * GRID_W + start_tx] = 1;
                while (qh < qt) {
                    int cur = queue[qh++];
                    int cx = cur % GRID_W, cy = cur / GRID_W;
                    static const int ddx[4] = { 1, -1, 0, 0 };
                    static const int ddy[4] = { 0, 0, 1, -1 };
                    for (d = 0; d < 4; d++) {
                        int nx2 = cx + ddx[d], ny2 = cy + ddy[d];
                        if (nx2 < 0 || nx2 >= GRID_W ||
                            ny2 < 0 || ny2 >= GRID_H) continue;
                        if (vis[ny2 * GRID_W + nx2]) continue;
                        if (!walkable_tile(nx2, ny2)) continue;
                        vis[ny2 * GRID_W + nx2] = 1;
                        queue[qt++] = ny2 * GRID_W + nx2;
                    }
                }
                if (chest_tx >= 0) {
                    static const int ddx[4] = { 1, -1, 0, 0 };
                    static const int ddy[4] = { 0, 0, 1, -1 };
                    for (d = 0; d < 4; d++) {
                        int nx2 = chest_tx + ddx[d];
                        int ny2 = chest_ty + ddy[d];
                        if (nx2 >= 0 && nx2 < GRID_W && ny2 >= 0 &&
                            ny2 < GRID_H && vis[ny2 * GRID_W + nx2])
                            ok_chest = 1;
                    }
                }
                for (side = 0; side < 4; side++) {
                    const ExitDef *ex = exit_for_side(r, side);
                    float lane;
                    int tx, ty;
                    if (ex->to < 0) continue;
                    lane = door_lane_center(r, side);
                    if (side == 0 || side == 2) {
                        tx = clampi((int)(lane / TILE), 0, GRID_W - 1);
                        ty = (side == 0) ? 0 : GRID_H - 1;
                    } else {
                        tx = (side == 3) ? 0 : GRID_W - 1;
                        ty = clampi((int)((lane - PLAY_Y) / TILE),
                                    0, GRID_H - 1);
                    }
                    if (vis[ty * GRID_W + tx]) ok_exit = 1;
                }
                if (!ok_chest || !ok_exit) sbad++;
            }
            test_check(sbad == 0,
                       "v17: secretas com rota p/ bau e saida",
                       buf, cap, &len, &fails);
        }
    }

    len = appendf(buf, cap, len, "selftest: %d falha(s)\n", fails);
    memcpy(&g, &saved, sizeof g);
    tw_slot = saved_tw; normal_slot = saved_normal;
    arena_saved_valid = saved_arena_valid;
    lantern_on = saved_lantern; arrow_type = saved_arrow;
    quiet = 0;
    suppress_save = 0;
    reset_runtime_statics();
    cur_music = -1;
    audio_set_volumes(g.music_vol, g.sfx_vol);
    music_for_context();
    return fails;
}
