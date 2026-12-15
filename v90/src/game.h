/* A Lenda da Alvorada - app nativo Powkiddy V90 (MiyooCFW 1.3.3, SDL 1.2)
 * Framebuffer logico 160x120 ampliado x2 nearest-neighbor para 320x240.
 * Modulos: main.c (plataforma SDL/desktop), render.c (pixel art),
 * content.c (salas/textos), logic.c (jogo), audio.c (musica/efeitos).
 */
#ifndef ALVORADA_GAME_H
#define ALVORADA_GAME_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>

#define LW 160
#define LH 120
#define HUD_H 16
#define TILE 10
#define GRID_W 16
#define GRID_H 10
#define PLAY_Y HUD_H
#define PLAY_H (GRID_H * TILE)          /* 100: y 16..115, rodape 116..119 */
#define MAX_ENEMIES 18
#define MAX_PROJ 40
#define MAX_PARTICLES 96
#define MAX_BLOCKS 6
#define MAX_PICKUPS 24
#define FLAG_BYTES 32                   /* 256 flags persistentes */
#define START_MAX_HP_HALF 8             /* heroina comeca com 4 coracoes */
#define BOOMERANG_STUN_FRAMES 150       /* tontura do bumerangue: 2,5s */
#define SPAWN_MIN_DIST 28.0f            /* nascimento longe do heroina (px) */
#define WAVE_SPAWN_MIN_DIST 48.0f       /* waves/invocados: ainda mais longe */
#define ENEMY_SPAWN_TELEGRAPH_FRAMES 45 /* aviso de nascimento (0,75s) */
/* enemy.state == ENEMY_STATE_SPAWNING: surgindo (telegraph de
 * nascimento de wave/invocado). enemy.t conta ENEMY_SPAWN_TELEGRAPH_FRAMES
 * -> 1. Nesse estado o inimigo e INVISIVEL e inofensivo: render NAO
 * desenha o sprite (no maximo poeira/sombra no ponto x,y; a logica ja
 * emite particulas de poeira), nao anda, nao atira, nao da dano de
 * contato e nao pode ser atingido. Ao zerar, a logica volta state p/ 0
 * (ou o estado inicial do tipo) com spawn_grace renovado. */
#define ENEMY_STATE_SPAWNING 9

/* ------------------------------------------------------------------ botoes */
enum {
    BTN_UP = 1 << 0, BTN_DOWN = 1 << 1, BTN_LEFT = 1 << 2, BTN_RIGHT = 1 << 3,
    BTN_A = 1 << 4, BTN_B = 1 << 5, BTN_X = 1 << 6, BTN_Y = 1 << 7,
    BTN_L = 1 << 8, BTN_R = 1 << 9, BTN_START = 1 << 10, BTN_SELECT = 1 << 11
};
typedef struct { int held, pressed, released; } Input;

/* ------------------------------------------------------------------- modos */
enum {
    MODE_TITLE, MODE_OPTIONS, MODE_STORY, MODE_PLAY, MODE_DIALOG, MODE_SHOP,
    MODE_PAUSE, MODE_REWARD, MODE_GAMEOVER, MODE_ENDING, MODE_MESSAGE, MODE_CREDITS,
    MODE_CREDITS_MENU, MODE_MAP, MODE_HOWTO
};

/* ------------------------------------------------------------------- salas */
enum {
    R_VILA, R_CAMPO, R_CLAREIRA, R_RIO, R_CAMARA, R_BLOCOS, R_GUARDA,
    R_GALERIA, R_ARSENAL, R_ALDAN,
    R_FLORESTA, R_ALVO, R_MURALHA, R_PEDREIRA, R_CUME, R_GOLEM,
    R_TEMPLO, R_CRIPTA, R_BIBLIOTECA, R_OBSERVATORIO, R_ELIO,
    R_MARGEM, R_SINOS, R_CAVERNA, R_GELO, R_TOCHAS, R_VENTO,
    R_GRUTA, R_NASCENTE, R_NAIARA,
    R_RUINAS, R_VITRAIS, R_LIMIAR, R_ESPELHO, R_FINAL,
    R_SEGREDO1, R_SEGREDO2, R_SEGREDO3,
    /* ato 3: Depois do Amanhecer */
    R_TRILHA_PORTO, R_PORTO, R_CAIS, R_FAROL, R_ONDINA,
    R_DESERTO, R_OASIS, R_DUNAS, R_RUINAS_VIDRO, R_VERME,
    R_PORTAO_ECLIPSE, R_TORRE_BASE, R_ESCADARIA, R_GALERIA_SOMBRA, R_ECLIPSE,
    R_ARENA,
    /* ala Campos de Girassol (pos-eclipse) + salas escondidas */
    R_GIRASSOL, R_MOINHO, R_LAGOA, R_ESPELHOS, R_CELEIRO, R_COLINA,
    R_ALVORADA, R_SEGREDO4, R_SEGREDO5,
    /* v16: Cavernas de Cristal (sul dos Girassois, pos-Guardiao) */
    R_CRISTAL_ENTRADA, R_CRISTAL_GALERIA, R_CRISTAL_LAGO,
    R_CRISTAL_FORJA, R_CRISTAL_SALAO, R_CRISTAL_PONTE,
    R_CRISTAL_JARDIM, R_CRISTAL_ALTAR, R_SEGREDO6,
    ROOM_COUNT
};
/* temas visuais */
enum {
    TH_VILA, TH_PRADARIA, TH_FLORESTA, TH_RIO, TH_MASMORRA, TH_PEDRA,
    TH_TEMPLO, TH_LAGO, TH_GELO, TH_RUINA, TH_SEGREDO, TH_PORTO, TH_DESERTO, TH_TORRE, TH_ARENA,
    TH_GIRASSOL, TH_CRISTAL
};
/* saidas: destino -1 = parede; lock: 0 livre, 1 chave, 2 grade de puzzle,
 * 3 grade de chefe (runtime), 4 parede rachada (bomba) */
typedef struct { int to; int lock; int flag; } ExitDef;
/* puzzle da sala */
enum {
    PZ_NONE, PZ_BLOCK_BUTTON, PZ_BOOMERANG_CRYSTAL, PZ_ARROW_TARGET,
    PZ_CRACKED_WALL, PZ_COLOR_SEQ, PZ_DARK_SWITCH, PZ_ICE_BLOCK,
    PZ_TORCHES, PZ_WIND, PZ_BRIDGE, PZ_TIMED_CRYSTAL, PZ_WAVES,
    PZ_BELLS, PZ_MULTI_BLOCK, PZ_TIDE, PZ_HOOK_POST, PZ_MIRAGE, PZ_LIGHT_SHADOW,
    PZ_BELL_ECLIPSE, PZ_DASH_GAP, PZ_HAMMER_STAKE, PZ_LANTERN_DARK, PZ_ICE_SLIDE,
    PZ_MIRROR_LIGHT, PZ_WEIGHT_SEQ
};
/* NPCs */
enum { NPC_NONE, NPC_LINA, NPC_TOMAS, NPC_MARINA, NPC_BIA, NPC_RUI, NPC_SORA, NPC_OTTO };
/* inimigos */
enum {
    EN_NONE, EN_OCTOROK, EN_LEEVER, EN_BAT, EN_ARCHER, EN_SLIME,
    EN_MINI_SLIME, EN_SPIDER, EN_MAGE,
    EN_PORCO_ESPINHO, EN_SAPO, EN_CARANGUEJO, EN_FANTASMA,
    /* v16 Cavernas de Cristal */
    EN_CRISTALINO, EN_VAGALUME, EN_ESCORPIAO
};
/* chefes */
enum { BOSS_NONE, BOSS_ALDAN, BOSS_GOLEM, BOSS_ELIO, BOSS_NAIARA, BOSS_ESPELHO,
       BOSS_ONDINA, BOSS_VERME, BOSS_ECLIPSE, BOSS_CORUJA, BOSS_GUARDIAO,
       BOSS_PRISMA, BOSS_CORACAO };
/* itens usaveis */
enum { ITEM_NONE = -1, ITEM_BOOMERANG, ITEM_BOW, ITEM_BOMB, ITEM_POTION,
       ITEM_HOOK, ITEM_CAPE, ITEM_HAMMER, ITEM_LANTERN, ITEM_ICE_BOOTS,
       ITEM_INVIS_CAPE, ITEM_COUNT };
/* recompensas de bau/pickup especial */
enum {
    RW_NONE, RW_KEY, RW_RUPEES30, RW_HEART_CONTAINER, RW_BOOMERANG, RW_BOW,
    RW_BOMBS, RW_POTION, RW_ARROWS, RW_FRAGMENT, RW_SECRET_BLADE,
    RW_SECRET_HEART, RW_SECRET_TREASURE,
    RW_HOOK, RW_CAPE, RW_HAMMER, RW_LANTERN, RW_ICE_BOOTS,
    RW_SWORD_LONG, RW_SHIELD_STEEL, RW_RUPEE_BAG, RW_POTION_BIG,
    RW_INVIS_CAPE,
    /* v16 Cavernas de Cristal: melhorias */
    RW_CRYSTAL_MANTLE, RW_CRYSTAL_BOOTS
};

typedef struct {
    const char *name_pt, *name_en;
    const char *objective_pt, *objective_en;
    int theme;
    const char *grid[GRID_H];      /* 16 chars por linha, ver content.c */
    ExitDef exit_n, exit_e, exit_s, exit_w;
    int npc;                        /* NPC_* */
    int boss;                       /* BOSS_* */
    int puzzle;                     /* PZ_* */
    int puzzle_flag;                /* flag persistente ao resolver (-1) */
    int checkpoint;                 /* 1 = salva checkpoint ao entrar */
    int chest_reward;               /* RW_* ou RW_NONE */
    int chest_flag;
    int spawns[MAX_ENEMIES][3];     /* {tipo, tile_x, tile_y}, tipo 0 encerra */
    int intro_pt, intro_en;         /* id de dialogo ou -1 (ver content.c) */
} RoomDef;

extern const RoomDef ROOMS[ROOM_COUNT];
/* v16: posicao de cada sala na grade do mapa (content.c) */
extern const signed char MAP_X[ROOM_COUNT];
extern const signed char MAP_Y[ROOM_COUNT];

/* flags persistentes nomeadas (indices < 256) */
enum {
    FL_BOSS_ALDAN = 1, FL_BOSS_GOLEM, FL_BOSS_ELIO, FL_BOSS_NAIARA, FL_BOSS_ESPELHO,
    FL_POWER_GIRO, FL_POWER_PEDRA, FL_POWER_LUZ, FL_POWER_MARE, FL_POWER_REFLEXO,
    FL_GATE_BASE = 16,             /* +n: grades/puzzles resolvidos */
    FL_CHEST_BASE = 64,            /* +n: baus abertos */
    FL_SECRET_BASE = 128,          /* +n: paredes secretas abertas/recompensas */
    FL_MISC_BASE = 160,
    /* ato 3 / modo crepusculo (faixa misc) */
    FL_BOSS_ONDINA = 161, FL_BOSS_VERME, FL_BOSS_ECLIPSE,
    FL_POWER_MARES, FL_POWER_VIDRO, FL_POWER_ECLIPSE,
    FL_ACT3_STARTED, FL_GAME_BEATEN, FL_TWILIGHT_BEATEN, FL_ARENA_CLEARED,
    FL_RUI_TRADE, FL_SORA_STORY, FL_BIA_SWORD, FL_BIA_SHIELD,
    /* ala Girassol: faixa misc livre apos as intros do ato 3
     * (175/176 internas, 177..192 intros); 197 fica livre */
    FL_BOSS_CORUJA = 193, FL_BOSS_GUARDIAO = 194,
    FL_POWER_VENTO_CALMO = 195, FL_POWER_LUZ_ALVORADA = 196,
    /* v16: aviso da ala Girassol ja mostrado (faixa livre 148..159) */
    FL_GIRASSOL_AVISO = 148,
    /* v16 Cavernas de Cristal: chefes/poderes na mesma faixa livre */
    FL_BOSS_PRISMA = 149, FL_BOSS_CORACAO = 150,
    FL_POWER_PASSO_CRISTAL = 151, FL_POWER_AURORA_ETERNA = 152,
    FL_CRISTAL_AVISO = 62,      /* faixa gate livre (gates 16..57) */
    FL_INVIS_CAPE_CHEST = FL_SECRET_BASE + 6  /* bau extra da capa (v13) */
};

/* ------------------------------------------------------------------ textos */
/* ids de texto; content.c devolve PT ou EN conforme g.lang */
enum {
    TX_CONTINUE, TX_NEW_GAME, TX_NEW_GAME_PLUS, TX_OPTIONS, TX_BACK,
    TX_MUSIC_VOL, TX_SFX_VOL, TX_LANGUAGE, TX_OFF, TX_LOW, TX_MED, TX_HIGH,
    TX_PAUSED, TX_RESUME, TX_MUSIC_ON, TX_MUSIC_OFF, TX_MAIN_MENU,
    TX_GAME_OVER, TX_RETRY, TX_ENDING_TITLE, TX_TIME, TX_KILLS, TX_DEATHS,
    TX_PRESS_START, TX_SHOP_TITLE, TX_HEAL, TX_ARROWS, TX_BOMBS_ITEM,
    TX_POTION_ITEM, TX_SHIELD_ITEM, TX_LEAVE, TX_NO_RUPEES, TX_FULL,
    TX_GOT_ITEM, TX_POWER_GIRO, TX_POWER_GIRO_D, TX_POWER_PEDRA, TX_POWER_PEDRA_D,
    TX_POWER_LUZ, TX_POWER_LUZ_D, TX_POWER_MARE, TX_POWER_MARE_D,
    TX_POWER_REFLEXO, TX_POWER_REFLEXO_D, TX_DOORS_OPEN, TX_DOORS_SEALED,
    TX_SAVED, TX_FRAGMENT, TX_KEY_GOT, TX_HEART_GOT, TX_SECRET_GOT,
    TX_STORY_1, TX_STORY_2, TX_STORY_3, TX_STORY_4,
    TX_END_1, TX_END_2, TX_END_3,
    TX_TWILIGHT, TX_ARENA, TX_CREDITS, TX_RUPEE_BAG, TX_POTION_BIG,
    TX_FIRE_ARROWS, TX_ICE_ARROWS, TX_SHIELD_MIRROR, TX_TEMP_HEART, TX_BAIT,
    TX_SWORD_LONG, TX_SHIELD_STEEL, TX_HOOK, TX_CAPE, TX_HAMMER,
    TX_LANTERN, TX_ICE_BOOTS,
    TX_POWER_MARES, TX_POWER_MARES_D, TX_POWER_VIDRO, TX_POWER_VIDRO_D,
    TX_POWER_ECLIPSE, TX_POWER_ECLIPSE_D,
    TX_ACT3_1, TX_ACT3_2, TX_END3_1, TX_END3_2, TX_END3_3,
    TX_INVIS_CAPE,
    TX_POWER_VENTO_CALMO, TX_POWER_VENTO_CALMO_D,
    TX_POWER_LUZ_ALVORADA, TX_POWER_LUZ_ALVORADA_D,
    TX_MAP,
    TX_POWER_PASSO_CRISTAL, TX_POWER_PASSO_CRISTAL_D,
    TX_POWER_AURORA_ETERNA, TX_POWER_AURORA_ETERNA_D,
    TX_CRYSTAL_MANTLE, TX_CRYSTAL_BOOTS, TX_HOWTO,
    TX_COUNT
};
const char *tr(int id);             /* usa g.lang (0=PT, 1=EN) */
/* dialogos: linhas terminadas por NULL; speaker pode ser "" */
typedef struct { const char *speaker_pt, *speaker_en; const char *lines_pt[6]; const char *lines_en[6]; } DialogDef;
const DialogDef *dialog_get(int id);
enum {
    DLG_LINA, DLG_TOMAS, DLG_MARINA,
    DLG_ALDAN_PRE, DLG_ALDAN_POS, DLG_GOLEM_PRE, DLG_GOLEM_POS,
    DLG_ELIO_PRE, DLG_ELIO_POS, DLG_NAIARA_PRE, DLG_NAIARA_POS,
    DLG_ESPELHO_PRE, DLG_ESPELHO_POS, DLG_VAGA,
    DLG_BIA, DLG_RUI, DLG_SORA, DLG_OTTO,
    DLG_ONDINA_PRE, DLG_ONDINA_POS, DLG_VERME_PRE, DLG_VERME_POS,
    DLG_ECLIPSE_PRE, DLG_ECLIPSE_POS,
    DLG_LINA_ACT3, DLG_TOMAS_ACT3, DLG_MARINA_ACT3,
    DLG_CORUJA_PRE, DLG_CORUJA_POS, DLG_GUARDIAO_PRE, DLG_GUARDIAO_POS,
    /* v16: sinalizacao da ala Girassol pos-Eclipse */
    DLG_GIRASSOL_AVISO, DLG_BIA_GIRASSOL, DLG_RUI_GIRASSOL,
    DLG_SORA_GIRASSOL,
    /* v16 Cavernas de Cristal */
    DLG_CRISTAL_AVISO, DLG_CRISTAL_INTRO,
    DLG_PRISMA_PRE, DLG_PRISMA_POS,
    DLG_CORACAO_PRE, DLG_CORACAO_POS,
    DLG_COUNT
};

/* ---------------------------------------------------------------- entidades */
typedef struct {
    /* state: ENEMY_STATE_SPAWNING (9) = surgindo, t contando p/ baixo
     * (ver define acima). Aranha: 0 espreitando devagar, 1 telegrafo
     * do bote (parada/agachada, t contando), 2 bote, 3 pausa pos-bote.
     * Leever 0/1/2 e slime 0/1 como antes; demais 0 normal.
     * Porco-espinho: 0 andando/atirando, 1 telegrafo de enrolar,
     * 2 enrolado (invulneravel, rola devagar), 3 desenrolando.
     * Sapo: 0 sentado, 1 agachado (telegrafo do pulo), 2 pulando em
     * arco p/ o ponto marcado, 3 pausa, 4 telegrafo do cuspe.
     * Caranguejo: 0 de frente p/ Sofia (escudo frontal; dir = frente),
     * 1 telegrafo da pinca, 2 investida, 3 pausa de costas expostas.
     * Fantasma: 0 visivel, 1 sumindo (piscando), 2 escondido no ponto
     * de destino (so sombra/telegrafo, sem contato nem dano),
     * 3 materializando (vulneravel, sem contato). */
    int type, alive, hp, state, t, hurt_t, spawn_grace;
    /* stun_t > 0: tonto pelo bumerangue (frames restantes de
     * BOOMERANG_STUN_FRAMES); parado, sem atacar nem dar dano de
     * contato. Render desenha as estrelinhas (e o morcego caindo
     * de leve) enquanto stun_t > 0. Dos chefes, so o Aldan atordoa. */
    int stun_t;
    float x, y, vx, vy, home_x, home_y;
    int dir;                        /* 0 baixo 1 cima 2 esquerda 3 direita */
} Enemy;
typedef struct {
    int type, alive, friendly, reflected, dmg, t;
    int returning;                  /* bumerangue (type 5): 1 = voltando */
    float x, y, vx, vy;             /* vx/vy dao a direcao (8 direcoes) */
} Proj;                             /* type: 0 pedra 1 flecha 2 orbe 3 agua 4 feixe 5 bumerangue 6 fragmento */
typedef struct { int alive, t, life, color; float x, y, vx, vy; } Particle;
typedef struct {
    int alive, type, t;
    int carried;                    /* 1 = sendo trazido pelo bumerangue */
    float x, y;
} Pickup; /* type: 0 coracao 1 rupia1 2 rupia5 3 chave 4 flechas 5 bombas */
typedef struct { float x, y; int seated; } Block;

typedef struct {
    int boss, alive, hp, max_hp, state, t, hurt_t, phase, sealed;
    /* state: 0 ativo, 1 telegrafo, 2 ataque, 3 vulneravel/cansado
     * (Coruja pousada; Guardiao sem escudo de luz), 4 submerso/
     * enterrado, 5 salto, 6/7 ataques especiais (redemoinho, raios,
     * sinos, ancora). telegraph/telegraph_x/y marcam o golpe. */
    /* hp/max_hp em MEIOS-pontos (espada = 2, bumerangue no Aldan = 1);
     * barra de vida usa a razao hp/max_hp. */
    /* stun_t > 0: chefe atordoado pelo bumerangue (so o Aldan; frames
     * restantes, ataque interrompido, sem dano de contato) — render
     * desenha estrelinhas. stun_cd > 0: imune a novo atordoamento. */
    int stun_t, stun_cd;
    float x, y, vx, vy;
    int telegraph, telegraph_x, telegraph_y, summon_cd;
} Boss;

/* ------------------------------------------------------------------- estado */
typedef struct {
    int mode, mode_t, frame;
    int lang;                       /* 0 PT-BR, 1 EN */
    int music_vol, sfx_vol;         /* 0..3 (0 desligado) */
    int has_save;
    /* jogador */
    float px, py;
    int pdir;                       /* 0 baixo 1 cima 2 esq 3 dir */
    int pmoving, panim;
    int hp_half, max_hp_half;       /* meios-coracoes */
    int rupees, keys, arrows, bombs, potions;
    int has_item[ITEM_COUNT];
    int selected;                   /* ITEM_* ou -1 */
    int shield_reinforced, secret_blade;
    int crystal_boots;              /* v16: Botas de Cristal (rolamento) */
    int powers;                     /* bitmask: 1 giro 2 pedra 4 luz 8 mare 16 reflexo
                                       32 mares 64 vidro 128 eclipse
                                       256 vento calmo 512 luz da alvorada */
    int fragments;
    unsigned char flags[FLAG_BYTES];
    int room, checkpoint_room;
    float checkpoint_x, checkpoint_y;
    /* v14: ponto exato p/ o Continuar (sala/posicao/direcao ao sair);
     * checkpoint continua sendo o retorno apos a morte */
    int resume_room, resume_dir, resume_valid;
    float resume_x, resume_y;
    int kills, deaths, play_frames;
    int invuln_t, hurt_t, knock_t;
    float knock_vx, knock_vy;
    int atk_t, atk_buffer, charge_t, spin_t, item_cd;
    int since_hurt_t;
    /* sala atual (runtime, reseta ao sair/voltar) */
    Enemy enemies[MAX_ENEMIES];
    Proj projs[MAX_PROJ];
    Particle parts[MAX_PARTICLES];
    Pickup pickups[MAX_PICKUPS];
    Block blocks[MAX_BLOCKS];
    int n_blocks;
    Boss boss;
    int puzzle_state, puzzle_t, puzzle_step, torches_lit, wave;
    int wind_t, dark_lit;
    int chest_opened_here;
    /* expansao ato 3 / modo crepusculo */
    int twilight;                   /* 1 = Modo Crepusculo (remix dificil) */
    int arena;                      /* 1 = Arena dos Chefes */
    int arena_boss_idx;             /* 0..9 na arena (10 chefes) */
    int timer_frames;               /* cronometro do modo crepusculo */
    int dash_t, dash_cd;            /* Capa do Vento */
    /* Capa da Invisibilidade (v13): invis_t > 0 = heroina invisivel
     * (render desenha translucido; frames restantes, ~300 = 5s);
     * invis_cd > 0 = recarga apos o efeito acabar/ser desfeito
     * (frames; render pode mostrar o icone apagado/recarregando).
     * Atacar ou usar outro item desfaz (invis_t -> 0, invis_cd sobe). */
    int invis_t, invis_cd;
    /* 1 = bau EXTRA da sala (segundo 'C' no grid, quando existe) ja
     * aberto; chest_opened_here segue sendo o bau principal. Render
     * usa p/ desenhar o segundo bau aberto/fechado. */
    int extra_chest_opened_here;
    int roll_t, roll_cd;            /* R: rolamento/esquiva (v10) */
    float roll_vx, roll_vy;
    int defending;                  /* L segurado: escudo levantado (v10) */
    int push_t;                     /* empurrando caixa (animacao) */
    float dash_vx, dash_vy;
    int glass_cd;                   /* Pele de Vidro: recarga do anula-golpe */
    int sword_level;                /* 0 normal, 1 Espada Longa */
    int shield_level;               /* 0 normal, 1 aco/reforcado, 2 espelhado */
    int rupee_bag;                  /* 0 = 99, 1 = 300, 2 = 999 */
    int potions_big, fire_arrows, ice_arrows, bait;
    int temp_heart_half;            /* coracao temporario (meios) */
    int hook_t;                     /* gancho em voo/preso */
    float hook_x, hook_y;
    int credits_t;
    /* v16: mapa metroidvania — salas visitadas (bit por sala) e
     * cursor do mapa em coordenadas de grade (MAP_X/MAP_Y) */
    unsigned char visited[12];
    int map_cx, map_cy;
    /* v16: dica sutil de segredo nao descoberto na sala (frames
     * restantes de brilhinhos no ar; jingle toca 1x ao entrar) */
    int secret_hint_t;
    /* UI */
    int menu_sel, options_sel, pause_sel, shop_sel, shop_npc;
    int credits_page;               /* tela de creditos do menu (v12) */
    int dialog_id, dialog_line, dialog_after;   /* dialog_after: 0 nada 1 recompensa 2 abre portas 3 final */
    int dialog_chars;               /* v15: caracteres ja revelados da fala (efeito digitando) */
    int reward_power;               /* 0..9 atributo de chefe, 100+RW_* bau, ou -1 */
    int message_id, message_t;      /* TX_* exibido como faixa */
    char toast[64];                 /* faixinha contextual temporaria (v13) */
    int toast_t;
    int story_page;
    int fade_t, fade_dir, fade_next_room, fade_entry; /* transicao de sala */
    float fade_entry_x, fade_entry_y;
    int title_t;
    unsigned int rng;
} Game;

extern Game g;
extern unsigned int fb[LW * LH];    /* framebuffer logico 0xRRGGBB */

/* plataforma (main.c) */
void plat_log(const char *fmt, ...);
void plat_save_game(void);          /* grava save.txt atomico via serialize */
void plat_quit(void);

/* logica (logic.c) */
void game_boot(void);               /* estado inicial + titulo */
void game_update(const Input *in);
void game_new(int plus);            /* plus=1 mantem itens/poderes */
void game_continue(void);
int  game_serialize(char *buf, int cap);
int  game_deserialize(const char *buf);   /* 1 ok */
int  flag_get(int f);
void flag_set(int f);
const char *game_objective(void);   /* objetivo atual (pause/mapa) */
int  game_room_visited(int room);
int  game_map_room_shown(int room); /* 0 oculta 1 silhueta 2 visitada */
int  game_selftest(char *buf, int cap);   /* 0 = tudo ok; escreve relatorio */
void game_debug_goto(int room);
void game_debug_give_all(void);
void game_debug_set_mode(int mode);

/* render (render.c) */
void render_frame(void);
void render_text(int x, int y, const char *s, unsigned int c, int scale);
int  render_text_w(const char *s, int scale);

/* audio (audio.c) */
enum { MUS_OFF, MUS_TITLE, MUS_CALM, MUS_BOSS, MUS_ENDING, MUS_PORT, MUS_DESERT, MUS_TOWER };
enum {
    SFX_NONE, SFX_CURSOR, SFX_CONFIRM, SFX_CANCEL, SFX_SWORD, SFX_SPIN,
    SFX_HIT, SFX_HURT, SFX_ENEMY_DIE, SFX_PICKUP, SFX_RUPEE, SFX_CHEST,
    SFX_GATE, SFX_SWITCH, SFX_BOOMERANG, SFX_ARROW, SFX_BOMB, SFX_EXPLOSION,
    SFX_SHIELD, SFX_REFLECT, SFX_BEAM, SFX_BOSS_HIT, SFX_BOSS_DIE,
    SFX_FANFARE, SFX_HEAL, SFX_LOCKED, SFX_PUSH, SFX_SPLASH, SFX_TELEPORT,
    SFX_CHARGE, SFX_DOOR_SEAL, SFX_STUN, SFX_HOOK, SFX_DASH, SFX_HAMMER,
    SFX_BELL, SFX_GLASS, SFX_ROLL, SFX_SECRET_HINT, SFX_COUNT
};
void audio_set_music(int theme);
void audio_sfx(int id);
void audio_set_volumes(int music_vol, int sfx_vol);  /* 0..3 */
/* chamado pelo callback SDL (main.c) e pelo harness desktop */
void audio_mix(short *out, int n_samples);
int  audio_current_theme(void);

#endif
