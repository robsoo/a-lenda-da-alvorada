/* Lenda de Auralia - plataforma V90 (SDL 1.2) + harness desktop.
 * Reaproveita a base do app de prova validado no aparelho do Robson:
 * video 320x240, logico 160x120 x2, botoes como teclas SDL, audio callback
 * 22050Hz, save atomico e log.txt na pasta do app, Select+Start sai limpo.
 * Desktop (-DGAME_DESKTOP): screenshots PPM, selftest, validacao e WAV.
 */
#include "game.h"

Game g;
unsigned int fb[LW * LH];

static char app_dir[512] = ".";
static int quit_flag = 0;

void plat_quit(void) { quit_flag = 1; }

void plat_log(const char *fmt, ...) {
    char path[600];
    FILE *f;
    va_list ap;
    snprintf(path, sizeof path, "%s/log.txt", app_dir);
    f = fopen(path, "a");
    if (!f) return;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}

void plat_save_game(void) {
    char tmp[600], dst[600], buf[4096];
    FILE *f;
    int n = game_serialize(buf, (int)sizeof buf);
    if (n <= 0) { plat_log("save: serialize falhou"); return; }
    snprintf(tmp, sizeof tmp, "%s/save.tmp", app_dir);
    snprintf(dst, sizeof dst, "%s/save.txt", app_dir);
    f = fopen(tmp, "w");
    if (!f) { plat_log("save: nao consegui abrir %s", tmp); return; }
    fwrite(buf, 1, (size_t)n, f);
    fflush(f);
#ifndef GAME_DESKTOP
    {
        extern int fsync(int);
        fsync(fileno(f));
    }
#endif
    fclose(f);
    if (rename(tmp, dst) != 0) plat_log("save: rename falhou");
}

static void load_save(void) {
    char path[600], buf[4096];
    FILE *f;
    size_t n;
    snprintf(path, sizeof path, "%s/save.txt", app_dir);
    f = fopen(path, "r");
    if (!f) { plat_log("save: nenhum save anterior"); return; }
    n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = 0;
    if (game_deserialize(buf)) {
        g.has_save = 1;
        plat_log("save: lido (checkpoint sala %d, fragmentos %d)", g.checkpoint_room, g.fragments);
    } else {
        plat_log("save: arquivo invalido, ignorando");
    }
}

#ifndef GAME_DESKTOP
#include <unistd.h>
#include <limits.h>
#include <SDL/SDL.h>

static int key_to_btn(SDLKey k) {
    switch (k) {
    case SDLK_UP: return BTN_UP;
    case SDLK_DOWN: return BTN_DOWN;
    case SDLK_LEFT: return BTN_LEFT;
    case SDLK_RIGHT: return BTN_RIGHT;
    case SDLK_LALT: return BTN_A;
    case SDLK_LCTRL: return BTN_B;
    case SDLK_LSHIFT: return BTN_X;
    case SDLK_SPACE: return BTN_Y;
    case SDLK_TAB: return BTN_L;
    case SDLK_BACKSPACE: return BTN_R;
    case SDLK_RETURN: return BTN_START;
    case SDLK_ESCAPE: return BTN_SELECT;
    default: return 0;   /* sem L2/R2: o V90 nao tem esses botoes fisicos */
    }
}

static void audio_cb(void *ud, Uint8 *stream, int len) {
    (void)ud;
    audio_mix((short *)stream, len / 2);
}

static void blit_scaled(SDL_Surface *screen) {
    int x, y;
    if (SDL_MUSTLOCK(screen)) SDL_LockSurface(screen);
    for (y = 0; y < LH; y++) {
        for (x = 0; x < LW; x++) {
            unsigned int c = fb[y * LW + x];
            int r = (int)((c >> 16) & 255), gg = (int)((c >> 8) & 255), b = (int)(c & 255);
            if (screen->format->BytesPerPixel == 2) {
                unsigned short v = (unsigned short)SDL_MapRGB(screen->format, (Uint8)r, (Uint8)gg, (Uint8)b);
                unsigned short *p = (unsigned short *)((char *)screen->pixels + (2 * y) * screen->pitch) + 2 * x;
                p[0] = v; p[1] = v;
                p = (unsigned short *)((char *)screen->pixels + (2 * y + 1) * screen->pitch) + 2 * x;
                p[0] = v; p[1] = v;
            } else {
                unsigned int v = SDL_MapRGB(screen->format, (Uint8)r, (Uint8)gg, (Uint8)b);
                unsigned int *p = (unsigned int *)((char *)screen->pixels + (2 * y) * screen->pitch) + 2 * x;
                p[0] = v; p[1] = v;
                p = (unsigned int *)((char *)screen->pixels + (2 * y + 1) * screen->pitch) + 2 * x;
                p[0] = v; p[1] = v;
            }
        }
    }
    if (SDL_MUSTLOCK(screen)) SDL_UnlockSurface(screen);
    SDL_Flip(screen);
}

static void find_app_dir(const char *argv0) {
    char buf[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
    char *slash;
    if (n > 0) {
        buf[n] = 0;
        slash = strrchr(buf, '/');
        if (slash) { *slash = 0; snprintf(app_dir, sizeof app_dir, "%s", buf); return; }
    }
    if (argv0 && strchr(argv0, '/')) {
        snprintf(app_dir, sizeof app_dir, "%s", argv0);
        slash = strrchr(app_dir, '/');
        if (slash) *slash = 0;
    }
}

int main(int argc, char **argv) {
    SDL_Surface *screen = NULL;
    SDL_AudioSpec want, got;
    int audio_ok = 0, held = 0;
    long frames = 0;
    (void)argc;
    find_app_dir(argv[0]);
    plat_log("=== boot Lenda de Auralia (pasta: %s) ===", app_dir);
    game_boot();
    load_save();
    audio_set_volumes(g.music_vol, g.sfx_vol);

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
        plat_log("SDL_Init(video+audio) falhou: %s; tentando so video", SDL_GetError());
        if (SDL_Init(SDL_INIT_VIDEO) != 0) {
            plat_log("SDL_Init(video) falhou: %s", SDL_GetError());
            return 1;
        }
    }
    screen = SDL_SetVideoMode(320, 240, 16, SDL_SWSURFACE | SDL_FULLSCREEN);
    if (!screen) screen = SDL_SetVideoMode(320, 240, 16, SDL_SWSURFACE);
    if (!screen) screen = SDL_SetVideoMode(320, 240, 32, SDL_SWSURFACE | SDL_FULLSCREEN);
    if (!screen) {
        plat_log("nenhum modo de video 320x240 funcionou: %s", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    plat_log("video aberto: %dx%d %dbpp", screen->w, screen->h, screen->format->BitsPerPixel);
    SDL_ShowCursor(SDL_DISABLE);

    memset(&want, 0, sizeof want);
    want.freq = 22050; want.format = AUDIO_S16SYS; want.channels = 1;
    want.samples = 1024; want.callback = audio_cb;
    if (SDL_OpenAudio(&want, &got) == 0) {
        audio_ok = 1;
        plat_log("audio aberto: %d Hz, %d canais", got.freq, got.channels);
        SDL_PauseAudio(0);
    } else {
        plat_log("audio falhou (segue sem som): %s", SDL_GetError());
    }

    while (!quit_flag) {
        SDL_Event ev;
        Input in;
        Uint32 t0 = SDL_GetTicks();
        in.held = held; in.pressed = 0; in.released = 0;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) quit_flag = 1;
            else if (ev.type == SDL_KEYDOWN) {
                int b = key_to_btn(ev.key.keysym.sym);
                if (b && !(held & b)) in.pressed |= b;
                held |= b;
            } else if (ev.type == SDL_KEYUP) {
                int b = key_to_btn(ev.key.keysym.sym);
                if (b && (held & b)) in.released |= b;
                held &= ~b;
            }
        }
        in.held = held;
        if ((held & BTN_SELECT) && (in.pressed & BTN_START)) {
            plat_log("Select+Start: salvando e saindo");
            plat_save_game();
            quit_flag = 1;
            break;
        }
        game_update(&in);
        render_frame();
        blit_scaled(screen);
        frames++;
        {
            Uint32 dt = SDL_GetTicks() - t0;
            if (dt < 16) SDL_Delay(16 - dt);
        }
    }
    plat_log("saida limpa apos %ld quadros", frames);
    if (audio_ok) SDL_CloseAudio();
    SDL_Quit();
    return 0;
}

#else /* GAME_DESKTOP: screenshots, selftest, validacao, WAV */
static void write_ppm(const char *path) {
    FILE *f = fopen(path, "wb");
    int x, y;
    if (!f) { fprintf(stderr, "nao consegui escrever %s\n", path); return; }
    fprintf(f, "P6\n320 240\n255\n");
    for (y = 0; y < 240; y++)
        for (x = 0; x < 320; x++) {
            unsigned int c = fb[(y / 2) * LW + (x / 2)];
            unsigned char rgb[3] = { (unsigned char)(c >> 16), (unsigned char)(c >> 8), (unsigned char)c };
            fwrite(rgb, 1, 3, f);
        }
    fclose(f);
    printf("shot: %s\n", path);
}

static void run_frames(int n, int held) {
    int i;
    for (i = 0; i < n; i++) {
        Input in; in.held = held; in.pressed = (i == 0) ? held : 0; in.released = 0;
        game_update(&in);
    }
}

static int validate(void) {
    int i, errs = 0, bosses = 0, checkpoints = 0, secrets = 0, puzzles = 0;
    int reach[ROOM_COUNT];
    int queue[ROOM_COUNT], qh = 0, qt = 0;
    for (i = 0; i < ROOM_COUNT; i++) {
        const RoomDef *r = &ROOMS[i];
        int y;
        reach[i] = 0;
        if (!r->name_pt || !r->name_en || !r->objective_pt || !r->objective_en) {
            printf("ERRO sala %d sem nome/objetivo\n", i); errs++;
        }
        for (y = 0; y < GRID_H; y++) {
            if (!r->grid[y] || (int)strlen(r->grid[y]) != GRID_W) {
                printf("ERRO sala %d linha %d largura != 16\n", i, y); errs++;
            }
        }
        if (r->boss != BOSS_NONE) bosses++;
        if (r->checkpoint) checkpoints++;
        if ((i >= R_SEGREDO1 && i <= R_SEGREDO3) || i == R_SEGREDO4 || i == R_SEGREDO5 || i == R_SEGREDO6) secrets++;
        if (r->puzzle != PZ_NONE) puzzles++;
        /* reciprocidade das saidas (ignora segredos de mao unica declarados) */
        {
            const ExitDef *ex[4] = { &r->exit_n, &r->exit_e, &r->exit_s, &r->exit_w };
            int d;
            for (d = 0; d < 4; d++) {
                int to = ex[d]->to;
                if (to < 0) continue;
                if (to >= ROOM_COUNT) { printf("ERRO sala %d saida %d invalida\n", i, d); errs++; continue; }
                {
                    const RoomDef *o = &ROOMS[to];
                    const ExitDef *back = (d == 0) ? &o->exit_s : (d == 1) ? &o->exit_w :
                                          (d == 2) ? &o->exit_n : &o->exit_e;
                    if (back->to != i) {
                        printf("AVISO sala %d -> %d sem volta direta (volta=%d)\n", i, to, back->to);
                    }
                }
            }
        }
    }
    /* alcance a partir da vila ignorando fechaduras */
    reach[R_VILA] = 1; queue[qt++] = R_VILA;
    while (qh < qt) {
        const RoomDef *r = &ROOMS[queue[qh++]];
        const ExitDef *ex[4] = { &r->exit_n, &r->exit_e, &r->exit_s, &r->exit_w };
        int d;
        for (d = 0; d < 4; d++)
            if (ex[d]->to >= 0 && !reach[ex[d]->to]) { reach[ex[d]->to] = 1; queue[qt++] = ex[d]->to; }
    }
    for (i = 0; i < ROOM_COUNT; i++)
        if (!reach[i]) { printf("ERRO sala %d inalcancavel da vila\n", i); errs++; }
    printf("salas=%d chefes=%d checkpoints=%d segredos=%d puzzles=%d erros=%d\n",
           ROOM_COUNT, bosses, checkpoints, secrets, puzzles, errs);
    if (bosses != 12) { printf("ERRO: esperados 12 chefes\n"); errs++; }
    if (ROOM_COUNT < 38) { printf("ERRO: esperadas 35 salas + 3 segredos\n"); errs++; }
    return errs;
}

int main(int argc, char **argv) {
    const char *outdir = (argc > 1) ? argv[1] : ".";
    char path[600], buf[24576];
    int i, errs;
    snprintf(app_dir, sizeof app_dir, "%s", outdir);
    game_boot();
    load_save();
    audio_set_volumes(g.music_vol, g.sfx_vol);

    /* screenshots das telas-chave: titulo COM save (Continuar no topo) */
    g.has_save = 1; g.menu_sel = 0; memset(g.flags, 0, sizeof g.flags);
    g.checkpoint_room = R_GIRASSOL; g.resume_room = R_GIRASSOL;
    g.resume_x = 80; g.resume_y = PLAY_Y + 66; g.resume_dir = 3;
    g.resume_valid = 1; g.max_hp_half = 12; g.hp_half = 12; g.fragments = 2;
    run_frames(90, 0);
    render_frame();
    snprintf(path, sizeof path, "%s/titulo.ppm", outdir); write_ppm(path);

    /* creditos do menu principal (v12): paginas 1 e 2 */
    g.mode = MODE_CREDITS_MENU; g.credits_page = 0;
    render_frame();
    snprintf(path, sizeof path, "%s/creditos.ppm", outdir); write_ppm(path);
    g.credits_page = 1;
    render_frame();
    snprintf(path, sizeof path, "%s/creditos2.ppm", outdir); write_ppm(path);
    g.credits_page = 2;
    render_frame();
    snprintf(path, sizeof path, "%s/creditos3.ppm", outdir); write_ppm(path);
    g.credits_page = 3;
    render_frame();
    snprintf(path, sizeof path, "%s/creditos4.ppm", outdir); write_ppm(path);
    g.credits_page = 4;
    render_frame();
    snprintf(path, sizeof path, "%s/creditos5.ppm", outdir); write_ppm(path);
    g.mode = MODE_TITLE; g.credits_page = 0;

    game_new(0);
    run_frames(10, 0);
    render_frame();
    snprintf(path, sizeof path, "%s/historia.ppm", outdir); write_ppm(path);

    game_debug_goto(R_VILA); run_frames(30, 0); g.invuln_t = 0; render_frame();
    snprintf(path, sizeof path, "%s/vila.ppm", outdir); write_ppm(path);

    game_debug_goto(R_CAMPO); run_frames(14, BTN_RIGHT); g.invuln_t = 0;
    for (i = 0; i < MAX_ENEMIES; i++) g.enemies[i].spawn_grace = 0; render_frame();
    snprintf(path, sizeof path, "%s/campo.ppm", outdir); write_ppm(path);

    /* corte DESCENDENTE v10: espada erguida acima da cabeca... */
    game_debug_goto(R_CAMPO); run_frames(5, 0);
    g.px = 66; g.py = PLAY_Y + 66;
    g.pdir = 3; g.atk_t = 10; g.spin_t = 0; g.invuln_t = 0;
    for (i = 0; i < MAX_ENEMIES; i++) g.enemies[i].spawn_grace = 0;
    render_frame();
    snprintf(path, sizeof path, "%s/corte-alto.ppm", outdir); write_ppm(path);
    /* ...e descendo em arco ate embaixo */
    g.atk_t = 5;
    render_frame();
    snprintf(path, sizeof path, "%s/corte.ppm", outdir); write_ppm(path);

    /* v13: ataque para CIMA (mesmo tamanho dos lados) */
    g.pdir = 1; g.atk_t = 5; render_frame();
    snprintf(path, sizeof path, "%s/ataque-cima.ppm", outdir); write_ppm(path);
    g.atk_t = 0;
    /* v13: andar animado */
    game_debug_goto(R_CAMPO); run_frames(22, BTN_RIGHT); g.invuln_t = 0;
    for (i = 0; i < MAX_ENEMIES; i++) g.enemies[i].spawn_grace = 0;
    render_frame();
    snprintf(path, sizeof path, "%s/andar.ppm", outdir); write_ppm(path);
    /* v13: capa da invisibilidade em acao */
    game_debug_goto(R_CAMPO); run_frames(5, 0);
    g.px = 70; g.py = PLAY_Y + 66; g.pdir = 3; g.invuln_t = 0;
    g.has_item[ITEM_INVIS_CAPE] = 1; g.selected = ITEM_INVIS_CAPE;
    g.invis_t = 200; g.invis_cd = 0;
    for (i = 0; i < MAX_ENEMIES; i++) g.enemies[i].spawn_grace = 0;
    render_frame();
    snprintf(path, sizeof path, "%s/capa-invisivel.ppm", outdir); write_ppm(path);
    g.invis_t = 0;
    /* v13: wave nascendo longe, com aviso no chao */
    game_debug_goto(R_CAMPO); run_frames(5, 0);
    g.px = 40; g.py = PLAY_Y + 70; g.pdir = 3; g.invuln_t = 0;
    memset(g.enemies, 0, sizeof g.enemies);
    for (i = 0; i < 3; i++) {
        g.enemies[i].type = EN_SPIDER; g.enemies[i].alive = 1;
        g.enemies[i].hp = 2; g.enemies[i].state = 9; g.enemies[i].t = 30 - i * 8;
        g.enemies[i].x = 105 + i * 18; g.enemies[i].y = PLAY_Y + 34 + (i % 2) * 34;
        g.enemies[i].spawn_grace = 45;
    }
    render_frame();
    snprintf(path, sizeof path, "%s/wave-aranhas.ppm", outdir); write_ppm(path);

    /* rolamento (R) com poeira */
    game_debug_goto(R_CAMPO); run_frames(5, 0);
    g.px = 60; g.py = PLAY_Y + 66; g.pdir = 3; g.invuln_t = 0;
    g.roll_t = 9; g.roll_vx = 148; g.roll_vy = 0;
    render_frame();
    snprintf(path, sizeof path, "%s/rolamento.ppm", outdir); write_ppm(path);
    g.roll_t = 0;

    /* defesa ativa (L/R): escudo levantado, projetil lateral bloqueado */
    game_debug_goto(R_CAMPO); run_frames(5, 0);
    g.px = 66; g.py = PLAY_Y + 66; g.pdir = 3; g.invuln_t = 0;
    g.defending = 1;
    memset(g.projs, 0, sizeof g.projs);
    g.projs[0].alive = 1; g.projs[0].type = 0;
    g.projs[0].x = g.px; g.projs[0].y = g.py - 17;
    g.projs[0].vy = 70; g.projs[0].t = 100;
    memset(g.parts, 0, sizeof g.parts);
    for (i = 0; i < 8; i++) {
        g.parts[i].alive = 1; g.parts[i].t = 8; g.parts[i].life = 12;
        g.parts[i].color = 0xFFE9A8;
        g.parts[i].x = g.px - 4 + i;
        g.parts[i].y = g.py - 13 + (i % 3);
    }
    render_frame();
    snprintf(path, sizeof path, "%s/defesa.ppm", outdir); write_ppm(path);
    snprintf(path, sizeof path, "%s/defesa-ativa.ppm", outdir); write_ppm(path);
    g.defending = 0;

    /* escudo passivo (v12): sem apertar, projetil frontal no escudo */
    game_debug_goto(R_CAMPO); run_frames(5, 0);
    g.px = 66; g.py = PLAY_Y + 66; g.pdir = 3; g.invuln_t = 0;
    g.defending = 0;
    memset(g.projs, 0, sizeof g.projs);
    memset(g.parts, 0, sizeof g.parts);
    g.projs[0].alive = 1; g.projs[0].type = 0;
    g.projs[0].x = g.px + 14; g.projs[0].y = g.py - 5;
    g.projs[0].vx = -70; g.projs[0].t = 100;
    for (i = 0; i < 8; i++) {
        g.parts[i].alive = 1; g.parts[i].t = 8; g.parts[i].life = 12;
        g.parts[i].color = 0xFFE9A8;
        g.parts[i].x = g.px + 9 + (i % 3) * 2;
        g.parts[i].y = g.py - 10 + i;
    }
    render_frame();
    snprintf(path, sizeof path, "%s/escudo-passivo.ppm", outdir); write_ppm(path);

    game_debug_goto(R_BLOCOS); run_frames(30, 0); render_frame();
    snprintf(path, sizeof path, "%s/masmorra.ppm", outdir); write_ppm(path);

    game_debug_goto(R_VILA);
    g.mode = MODE_SHOP; g.shop_npc = NPC_TOMAS; g.shop_sel = 0;
    run_frames(5, 0); render_frame();
    snprintf(path, sizeof path, "%s/loja.ppm", outdir); write_ppm(path);

    game_debug_goto(R_GALERIA);
    /* pause v12: mistura de obtidos (acesos) e nao obtidos (escuros) */
    memset(g.has_item, 0, sizeof g.has_item);
    g.has_item[ITEM_BOOMERANG] = 1; g.has_item[ITEM_BOW] = 1;
    g.has_item[ITEM_HOOK] = 1; g.has_item[ITEM_LANTERN] = 1;
    g.selected = ITEM_BOOMERANG; g.arrows = 18; g.bombs = 0;
    g.potions = 0; g.potions_big = 0;
    g.powers = (1 << 0) | (1 << 2) | (1 << 5);
    g.sword_level = 1; g.shield_level = 1; g.shield_reinforced = 1;
    g.rupee_bag = 1; g.fragments = 2; g.twilight = 0; g.arena = 0;
    g.mode = MODE_PAUSE; g.pause_sel = 0;
    run_frames(5, 0); render_frame();
    snprintf(path, sizeof path, "%s/pause.ppm", outdir); write_ppm(path);

    game_debug_give_all();
    game_debug_goto(R_ALDAN); run_frames(120, 0); g.invuln_t = 0; g.px = 52; g.py = 104; g.pdir = 3; render_frame();
    snprintf(path, sizeof path, "%s/chefe.ppm", outdir); write_ppm(path);

    game_debug_goto(R_NAIARA);
    run_frames(60, 0); render_frame();
    snprintf(path, sizeof path, "%s/naiara.ppm", outdir); write_ppm(path);

    game_debug_goto(R_FLORESTA); g.invuln_t = 0; run_frames(30, 0); render_frame();
    snprintf(path, sizeof path, "%s/floresta.ppm", outdir); write_ppm(path);

    game_debug_goto(R_PORTO); run_frames(30, 0); g.invuln_t = 0; render_frame();
    snprintf(path, sizeof path, "%s/porto.ppm", outdir); write_ppm(path);

    game_debug_goto(R_DESERTO); g.invuln_t = 0; run_frames(30, 0); render_frame();
    snprintf(path, sizeof path, "%s/deserto.ppm", outdir); write_ppm(path);

    game_debug_goto(R_TORRE_BASE); g.invuln_t = 0; run_frames(30, 0); render_frame();
    snprintf(path, sizeof path, "%s/torre.ppm", outdir); write_ppm(path);

    game_debug_goto(R_ONDINA); run_frames(120, 0); g.invuln_t = 0; g.px = 52; g.py = 104; g.pdir = 3; render_frame();
    snprintf(path, sizeof path, "%s/ondina.ppm", outdir); write_ppm(path);

    game_debug_goto(R_PORTO); g.invuln_t = 0;
    g.mode = MODE_REWARD; g.reward_power = 100 + RW_HOOK;
    run_frames(30, 0); render_frame();
    snprintf(path, sizeof path, "%s/bau.ppm", outdir); write_ppm(path);

    /* v13: ala Girassol, inimigos e chefes novos, faixinha, giro cheio */
    game_debug_give_all();
    game_debug_goto(R_GIRASSOL); run_frames(30, 0); g.invuln_t = 0; render_frame();
    snprintf(path, sizeof path, "%s/girassol.ppm", outdir); write_ppm(path);
    game_debug_goto(R_LAGOA); run_frames(30, 0); g.invuln_t = 0; render_frame();
    snprintf(path, sizeof path, "%s/lagoa.ppm", outdir); write_ppm(path);
    game_debug_goto(R_GIRASSOL); run_frames(5, 0);
    g.px = 40; g.py = PLAY_Y + 70; g.pdir = 3; g.invuln_t = 0;
    memset(g.enemies, 0, sizeof g.enemies);
    { static const int nt[4] = { EN_PORCO_ESPINHO, EN_SAPO, EN_CARANGUEJO, EN_FANTASMA };
      for (i = 0; i < 4; i++) {
        g.enemies[i].type = nt[i]; g.enemies[i].alive = 1; g.enemies[i].hp = 3;
        g.enemies[i].x = 82 + (i % 2) * 34; g.enemies[i].y = PLAY_Y + 36 + (i / 2) * 36;
        g.enemies[i].home_x = g.enemies[i].x; g.enemies[i].home_y = g.enemies[i].y;
      } }
    render_frame();
    snprintf(path, sizeof path, "%s/inimigos-novos.ppm", outdir); write_ppm(path);
    game_debug_goto(R_CELEIRO); run_frames(90, 0); g.invuln_t = 0; g.px = 52; g.py = 104; g.pdir = 3; render_frame();
    snprintf(path, sizeof path, "%s/coruja.ppm", outdir); write_ppm(path);
    game_debug_goto(R_ALVORADA); run_frames(90, 0); g.invuln_t = 0; g.px = 52; g.py = 104; g.pdir = 3; render_frame();
    snprintf(path, sizeof path, "%s/guardiao.ppm", outdir); write_ppm(path);
    /* faixinha contextual: sala COM botoes, bloco empurrado de verdade */
    game_debug_goto(R_MOINHO); run_frames(5, 0);
    memset(g.enemies, 0, sizeof g.enemies);
    g.px = 40; g.py = PLAY_Y + 66; g.pdir = 3; g.invuln_t = 0;
    g.blocks[0].x = 65; g.blocks[0].y = PLAY_Y + 65;
    run_frames(4, 0); render_frame();
    snprintf(path, sizeof path, "%s/faixinha.ppm", outdir); write_ppm(path);
    g.toast_t = 0;
    g.hp_half = g.max_hp_half; g.spin_t = 8; render_frame();
    snprintf(path, sizeof path, "%s/giro-cheio.ppm", outdir); write_ppm(path);
    g.spin_t = 0;

    /* v15: titulo com Modo Crepusculo SEPARADO (visual ja e do jogo) */
    g.mode = MODE_TITLE; g.has_save = 1; g.menu_sel = 0;
    memset(g.flags, 0, sizeof g.flags);
    flag_set(FL_GAME_BEATEN);
    g.twilight = 0; g.arena = 0;
    run_frames(90, 0); render_frame();
    snprintf(path, sizeof path, "%s/titulo-crepusculo.ppm", outdir); write_ppm(path);

    /* v15: dialogo (qualquer botao avanca, dica >>) */
    game_debug_goto(R_VILA); run_frames(5, 0);
    g.mode = MODE_DIALOG; g.dialog_id = DLG_LINA; g.dialog_line = 0;
    g.dialog_chars = 999; g.invuln_t = 0;
    render_frame();
    snprintf(path, sizeof path, "%s/dialogo.ppm", outdir); write_ppm(path);
    g.mode = MODE_PLAY;

    /* v15: slime verde no canto, espada descendo nele */
    game_debug_goto(R_CAMPO); run_frames(5, 0);
    memset(g.enemies, 0, sizeof g.enemies);
    g.px = 44; g.py = PLAY_Y + 36; g.pdir = 2; g.atk_t = 6; g.spin_t = 0;
    g.invuln_t = 0; g.hp_half = 6; g.max_hp_half = 8; g.powers = 0;
    g.enemies[0].type = EN_SLIME; g.enemies[0].alive = 1;
    g.enemies[0].hp = 4; g.enemies[0].x = 20; g.enemies[0].y = PLAY_Y + 22;
    g.enemies[0].home_x = g.enemies[0].x; g.enemies[0].home_y = g.enemies[0].y;
    render_frame();
    snprintf(path, sizeof path, "%s/slime-canto.ppm", outdir); write_ppm(path);
    g.atk_t = 0;

    /* v15: slime atras do pilar, espada atravessa o obstaculo */
    game_debug_goto(R_CAMARA); run_frames(5, 0);
    memset(g.enemies, 0, sizeof g.enemies);
    g.px = 35; g.py = PLAY_Y + 36; g.pdir = 3; g.atk_t = 6; g.spin_t = 0;
    g.invuln_t = 0; g.hp_half = 6; g.max_hp_half = 8; g.powers = 0;
    g.enemies[0].type = EN_SLIME; g.enemies[0].alive = 1;
    g.enemies[0].hp = 4; g.enemies[0].x = 58; g.enemies[0].y = PLAY_Y + 36;
    g.enemies[0].home_x = g.enemies[0].x; g.enemies[0].home_y = g.enemies[0].y;
    render_frame();
    snprintf(path, sizeof path, "%s/espada-obstaculo.ppm", outdir); write_ppm(path);
    g.atk_t = 0;


    /* v16: aviso pos-Rainha, pause/objetivo, saida sul, mapa, segredo,
     * Girassol ensolarado, Cavernas de Cristal e chefes novos */
    game_debug_give_all();
    memset(g.flags, 0, sizeof g.flags);
    flag_set(FL_BOSS_ECLIPSE); flag_set(FL_GAME_BEATEN);
    game_debug_goto(R_PORTO); run_frames(5, 0);
    g.mode = MODE_DIALOG; g.dialog_id = DLG_GIRASSOL_AVISO;
    g.dialog_line = 0; g.dialog_chars = 999; g.invuln_t = 0;
    render_frame();
    snprintf(path, sizeof path, "%s/v16-aviso.ppm", outdir); write_ppm(path);
    g.mode = MODE_PAUSE; g.pause_sel = 1;
    render_frame();
    snprintf(path, sizeof path, "%s/v16-pause-objetivo.ppm", outdir); write_ppm(path);
    game_debug_goto(R_TRILHA_PORTO); run_frames(40, 0);
    g.px = 80; g.py = PLAY_Y + 72; g.pdir = 0; g.invuln_t = 0;
    g.toast_t = 0;
    memset(g.enemies, 0, sizeof g.enemies);
    render_frame();
    snprintf(path, sizeof path, "%s/v16-saida-sul.ppm", outdir); write_ppm(path);
    /* mapa: quase tudo visitado, cursor num ponto de interesse */
    { int r; for (r = 0; r < ROOM_COUNT; r++)
        if (r != R_SEGREDO1 && r != R_SEGREDO2 && r != R_SEGREDO3 &&
            r != R_SEGREDO4 && r != R_SEGREDO5 && r != R_SEGREDO6)
            g.visited[r >> 3] |= (unsigned char)(1 << (r & 7)); }
    flag_set(FL_BOSS_ALDAN); flag_set(FL_BOSS_GOLEM);
    flag_set(FL_BOSS_ELIO); flag_set(FL_BOSS_NAIARA);
    flag_set(FL_BOSS_ESPELHO); flag_set(FL_BOSS_ONDINA);
    flag_set(FL_BOSS_VERME); flag_set(FL_BOSS_CORUJA);
    flag_set(FL_BOSS_GUARDIAO);
    game_debug_goto(R_GIRASSOL); run_frames(5, 0);
    g.mode = MODE_MAP; g.map_cx = MAP_X[R_PORTO]; g.map_cy = MAP_Y[R_PORTO];
    render_frame();
    snprintf(path, sizeof path, "%s/v16-mapa.ppm", outdir); write_ppm(path);
    g.map_cx = MAP_X[R_CRISTAL_SALAO]; g.map_cy = MAP_Y[R_CRISTAL_SALAO];
    render_frame();
    snprintf(path, sizeof path, "%s/v16-mapa-cavernas.ppm", outdir); write_ppm(path);
    g.mode = MODE_PLAY;
    /* Girassol ensolarado (sem veu Crepusculo, sem lua) */
    game_debug_goto(R_GIRASSOL); run_frames(40, 0);
    g.px = 80; g.py = PLAY_Y + 62; g.pdir = 0; g.invuln_t = 0;
    g.toast_t = 0;
    memset(g.enemies, 0, sizeof g.enemies);
    render_frame();
    snprintf(path, sizeof path, "%s/v16-girassol-sol.ppm", outdir); write_ppm(path);
    /* dica de segredo no ar (sala com segredo nao descoberto) */
    game_debug_goto(R_MOINHO); run_frames(120, 0);
    g.px = 80; g.py = PLAY_Y + 55; g.pdir = 0; g.invuln_t = 0;
    memset(g.enemies, 0, sizeof g.enemies);
    render_frame();
    snprintf(path, sizeof path, "%s/v16-segredo-dica.ppm", outdir); write_ppm(path);
    /* Cavernas de Cristal */
    game_debug_goto(R_CRISTAL_ENTRADA); run_frames(40, 0);
    g.invuln_t = 0; render_frame();
    snprintf(path, sizeof path, "%s/v16-caverna-entrada.ppm", outdir); write_ppm(path);
    game_debug_goto(R_CRISTAL_LAGO); run_frames(40, 0);
    g.invuln_t = 0; render_frame();
    snprintf(path, sizeof path, "%s/v16-caverna-lagoa.ppm", outdir); write_ppm(path);
    game_debug_goto(R_CRISTAL_ENTRADA); run_frames(5, 0);
    g.px = 40; g.py = PLAY_Y + 70; g.pdir = 3; g.invuln_t = 0;
    memset(g.enemies, 0, sizeof g.enemies);
    { static const int nt[3] = { EN_CRISTALINO, EN_VAGALUME, EN_ESCORPIAO };
      for (i = 0; i < 3; i++) {
        g.enemies[i].type = nt[i]; g.enemies[i].alive = 1; g.enemies[i].hp = 5;
        g.enemies[i].x = 84 + (i % 2) * 36; g.enemies[i].y = PLAY_Y + 34 + (i / 2) * 38;
        g.enemies[i].home_x = g.enemies[i].x; g.enemies[i].home_y = g.enemies[i].y;
      } }
    render_frame();
    snprintf(path, sizeof path, "%s/v16-inimigos-cristal.ppm", outdir); write_ppm(path);
    memset(g.flags, 0, sizeof g.flags);
    game_debug_goto(R_CRISTAL_SALAO); run_frames(90, 0);
    g.invuln_t = 0; g.px = 52; g.py = 104; g.pdir = 3; render_frame();
    snprintf(path, sizeof path, "%s/v16-prisma.ppm", outdir); write_ppm(path);
    game_debug_goto(R_CRISTAL_ALTAR); run_frames(90, 0);
    g.invuln_t = 0; g.px = 52; g.py = 104; g.pdir = 3; render_frame();
    snprintf(path, sizeof path, "%s/v16-coracao.ppm", outdir); write_ppm(path);
    g.mode = MODE_PLAY;
    g.mode = MODE_HOWTO; g.credits_page = 0; render_frame();
    snprintf(path, sizeof path, "%s/v16-como-jogar.ppm", outdir); write_ppm(path);
    g.credits_page = 1; render_frame();
    snprintf(path, sizeof path, "%s/v16-como-jogar2.ppm", outdir); write_ppm(path);
    g.mode = MODE_PLAY;

    /* v17: sair da sala secreta dos Girassois nao prende na parede:
     * sobe pela saida, cai na sala de destino em ponto livre e anda */
    game_debug_give_all();
    memset(g.flags, 0, sizeof g.flags);
    flag_set(FL_SECRET_BASE + 7);
    flag_set(FL_CHEST_BASE + 27);   /* bau do destino ja aberto */
    game_debug_goto(R_SEGREDO4); run_frames(5, 0);
    g.px = 80; g.py = PLAY_Y + 14; g.pdir = 1; g.invuln_t = 0;
    memset(g.enemies, 0, sizeof g.enemies);
    run_frames(100, BTN_UP);
    printf("v17 saida segredo: sala=%d pos=%.0f,%.0f\n",
           g.room, (double)g.px, (double)g.py);
    run_frames(28, BTN_UP);
    memset(g.enemies, 0, sizeof g.enemies);
    g.invuln_t = 0; g.toast_t = 0;
    render_frame();
    snprintf(path, sizeof path, "%s/v17-saida-segredo.ppm", outdir);
    write_ppm(path);
    run_frames(45, BTN_LEFT);
    memset(g.enemies, 0, sizeof g.enemies);
    g.invuln_t = 0;
    render_frame();
    snprintf(path, sizeof path, "%s/v17-andando-livre.ppm", outdir);
    write_ppm(path);
    g.mode = MODE_PLAY;

    /* validacao estrutural + selftest de logica */
    errs = validate();
    memset(buf, 0, sizeof buf);
    i = game_selftest(buf, (int)sizeof buf);
    printf("--- selftest (%d falhas) ---\n%s\n", i, buf);
    errs += i;

    /* WAV: 6s de tema calmo + efeitos */
    {
        static short samples[22050 * 6];
        long peak = 0; double sumsq = 0;
        FILE *f;
        audio_set_music(MUS_CALM);
        audio_sfx(SFX_SWORD);
        audio_mix(samples, 22050 * 3);
        audio_set_music(MUS_BOSS);
        audio_sfx(SFX_FANFARE);
        audio_mix(samples + 22050 * 3, 22050 * 3);
        for (i = 0; i < 22050 * 6; i++) {
            long a = samples[i] < 0 ? -samples[i] : samples[i];
            if (a > peak) peak = a;
            sumsq += (double)samples[i] * samples[i];
        }
        snprintf(path, sizeof path, "%s/audio.wav", outdir);
        f = fopen(path, "wb");
        if (f) {
            unsigned int data = 22050 * 6 * 2, riff = 36 + data, fmt = 16, rate = 22050, brate = rate * 2;
            unsigned short chans = 1, bits = 16, align = 2, pcm = 1;
            fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
            fwrite(&fmt, 4, 1, f); fwrite(&pcm, 2, 1, f); fwrite(&chans, 2, 1, f);
            fwrite(&rate, 4, 1, f); fwrite(&brate, 4, 1, f); fwrite(&align, 2, 1, f);
            fwrite(&bits, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&data, 4, 1, f);
            fwrite(samples, 2, 22050 * 6, f);
            fclose(f);
        }
        printf("audio: %s pico=%ld rms=%.0f\n", path, peak, sqrt(sumsq / (22050 * 6)));
        if (peak < 1000) { printf("ERRO: audio silencioso\n"); errs++; }
    }
    printf("RESULTADO: %s (%d erros)\n", errs ? "FALHOU" : "OK", errs);
    return errs ? 1 : 0;
}
#endif
