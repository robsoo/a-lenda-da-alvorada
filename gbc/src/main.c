#include "game.h"
uint8_t font_map_ram[128];
uint8_t bg_pal_ram[64];






uint8_t gmode;
uint16_t frame;
uint8_t joy, joy_prev, joy_pressed;

// jogador (fixed point 4 bits)
int16_t px, py;
uint8_t facing; // 0 baixo 1 cima 2 esq 3 dir
uint8_t hearts, hearts_max; // em meios coracoes
uint16_t rupees;
uint8_t keys, bombs_n, potions_n;
uint8_t owned[7];
uint8_t equip;
uint8_t power_giro, power_mare, power_vento;
uint8_t invuln;
uint8_t atk_timer, atk_dir, charge_timer;
uint8_t roll_timer, roll_dir, roll_cd;
uint8_t last_tap_dir, last_tap_time;
uint16_t invis_timer, invis_cd;
uint16_t no_damage_timer;
uint8_t walk_anim;

// mundo
uint8_t cur_room;
char room_map[320];
char room_name[24];
char room_objective[28];
uint8_t room_theme, room_boss, room_chest_item;
uint8_t room_exits[4];
uint8_t chest_open[NUM_ROOMS];
uint8_t crack_open[NUM_ROOMS];
uint8_t boss_dead[5];
uint8_t gate_open;
uint8_t btn_x[4], btn_y[4], num_btns;
uint8_t checkpoint_room;
uint8_t boss_door_unlocked;
uint16_t play_frames_lo;
uint8_t play_minutes;

enemy_t enemies[6];
uint8_t num_enemies;
npc_t npcs[2];
uint8_t num_npcs;
proj_t projs[6];
drop_t drops[4];

// bumerangue / bomba
uint8_t boom_active, boom_return;
int16_t boom_x, boom_y, boom_vx, boom_vy;
uint8_t bomb_active, bomb_timer;
int16_t bomb_x, bomb_y;

// chefe
uint8_t boss_active, boss_type;
int16_t boss_x, boss_y, boss_vx, boss_vy;
int8_t boss_hp, boss_hp_max;
uint8_t boss_state;
uint16_t boss_timer;
uint8_t boss_stun, boss_flash, boss_crystals;
uint8_t boss_intro_done;

// dialogo / toast
char dlg_buf[220];
char dlg_lines[12][19];
uint8_t dlg_num_lines;
uint8_t dlg_page, dlg_chars, dlg_after; // dlg_after: 0 nada, 1..4 vitoria chefe, 9 final
char toast_buf[40];
uint16_t toast_timer;
uint8_t hud_dirty;
uint8_t title_sel, credits_page;
uint8_t save_exists;

// ---------- audio ----------
static const uint16_t note_period[36] = {
    0x02c,0x09c,0x106,0x16b,0x1c9,0x223,0x277,0x2c6,0x312,0x358,0x39b,0x3da, // C3..B3 aprox
    0x416,0x44e,0x483,0x4b5,0x4e5,0x511,0x53b,0x563,0x589,0x5ac,0x5ce,0x5ed, // C4..B4
    0x60b,0x627,0x642,0x65b,0x672,0x688,0x69e,0x6b2,0x6c5,0x6d6,0x6e7,0x6f7  // C5..B5
};
// melodias: indice = nota (12=C4), 255 = pausa. 32 passos
static const uint8_t song_calm_mel[32] = {24,255,28,255,31,255,28,255,26,255,24,255,21,255,24,255,24,255,28,255,31,255,33,255,31,28,26,255,24,255,255,255};
static const uint8_t song_calm_bas[32] = {12,255,255,255,19,255,255,255,17,255,255,255,19,255,255,255,12,255,255,255,19,255,255,255,14,255,17,255,12,255,255,255};
static const uint8_t song_dark_mel[32] = {21,255,20,255,21,255,24,255,23,255,21,255,20,255,18,255,21,255,20,255,21,255,26,255,24,255,23,255,21,255,255,255};
static const uint8_t song_dark_bas[32] = {9,255,9,255,9,255,12,255,8,255,8,255,8,255,11,255,9,255,9,255,9,255,14,255,12,255,11,255,9,255,255,255};
static const uint8_t song_boss_mel[32] = {21,21,255,21,24,255,23,21,20,20,255,20,23,255,21,255,21,21,255,21,26,255,24,23,24,255,23,255,21,255,255,255};
static const uint8_t song_boss_bas[32] = {9,255,9,9,255,9,255,9,8,255,8,8,255,8,255,8,9,255,9,9,255,9,255,9,10,255,10,255,9,255,255,255};
static uint8_t song_id, song_step, song_timer, sfx_timer;

void play_note(uint8_t ch, uint8_t note, uint8_t vol) {
    uint16_t p;
    if (note == 255) return;
    p = note_period[note % 36];
    if (ch == 1) {
        NR10_REG = 0x00; NR11_REG = 0x80; NR12_REG = (vol << 4) | 0x03;
        NR13_REG = p & 0xFF; NR14_REG = 0x80 | (p >> 8);
    } else {
        NR21_REG = 0x80; NR22_REG = (vol << 4) | 0x03;
        NR23_REG = p & 0xFF; NR24_REG = 0x80 | (p >> 8);
    }
}
void sfx_beep(uint8_t note) { play_note(2, note, 10); sfx_timer = 6; }
void sfx_noise(uint8_t len, uint8_t poly) {
    NR41_REG = 0; NR42_REG = 0xF1; NR43_REG = poly; NR44_REG = 0x80;
    (void)len;
}
void audio_update(void) {
    const uint8_t *mel, *bas;
    if (sfx_timer) sfx_timer--;
    if (song_id == 255) return;
    if (++song_timer < 9) return;
    song_timer = 0;
    if (song_id == 0) { mel = song_calm_mel; bas = song_calm_bas; }
    else if (song_id == 1) { mel = song_dark_mel; bas = song_dark_bas; }
    else { mel = song_boss_mel; bas = song_boss_bas; }
    if (!sfx_timer) play_note(2, mel[song_step], 7);
    play_note(1, bas[song_step], 9);
    song_step = (song_step + 1) & 31;
}
void set_song(uint8_t id) { if (song_id != id) { song_id = id; song_step = 0; song_timer = 0; } }

// ---------- texto ----------
uint8_t font_tile(uint8_t c) {
    uint8_t idx;
    if (c >= 0x80) idx = FONT_ACCENT_BASE + (c - 0x80);
    else {
        if (c >= 'a' && c <= 'z') c -= 32;
        idx = (c < 128) ? font_map_ram[c] : 255;
        if (idx == 255) idx = font_map_ram[' '];
    }
    return TILE_FONT_START + idx;
}
void draw_text_win(uint8_t x, uint8_t y, const char *s) {
    uint8_t buf[20]; uint8_t i = 0;
    while (s[i] && x + i < 20) { buf[i] = font_tile((uint8_t)s[i]); i++; }
    if (i) {
        VBK_REG = 0; set_win_tiles(x, y, i, 1, buf);
        memset(buf, 7, i); VBK_REG = 1; set_win_tiles(x, y, i, 1, buf); VBK_REG = 0;
    }
}
void draw_text_bkg(uint8_t x, uint8_t y, const char *s) {
    uint8_t buf[20]; uint8_t i = 0;
    while (s[i] && x + i < 20) { buf[i] = font_tile((uint8_t)s[i]); i++; }
    if (i) {
        VBK_REG = 0; set_bkg_tiles(x, y, i, 1, buf);
        memset(buf, 7, i); VBK_REG = 1; set_bkg_tiles(x, y, i, 1, buf); VBK_REG = 0;
    }
}
void fill_win(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t tile, uint8_t pal) {
    static uint8_t buf[20];
    uint8_t r;
    memset(buf, tile, w);
    VBK_REG = 0;
    for (r = 0; r < h; r++) set_win_tiles(x, y + r, w, 1, buf);
    memset(buf, pal, w);
    VBK_REG = 1;
    for (r = 0; r < h; r++) set_win_tiles(x, y + r, w, 1, buf);
    VBK_REG = 0;
}
void fill_bkg(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t tile, uint8_t pal) {
    static uint8_t buf[20];
    uint8_t r;
    memset(buf, tile, w);
    VBK_REG = 0;
    for (r = 0; r < h; r++) set_bkg_tiles(x, y + r, w, 1, buf);
    memset(buf, pal, w);
    VBK_REG = 1;
    for (r = 0; r < h; r++) set_bkg_tiles(x, y + r, w, 1, buf);
    VBK_REG = 0;
}
void draw_box_win(uint8_t y, uint8_t h) {
    uint8_t x;
    fill_win(0, y, 20, h, TILE_UI_BG, 7);
    for (x = 1; x < 19; x++) {
        uint8_t t = TILE_FRAME_T, b = TILE_FRAME_B;
        VBK_REG = 0; set_win_tiles(x, y, 1, 1, &t); set_win_tiles(x, y + h - 1, 1, 1, &b);
    }
    { uint8_t t;
      t = TILE_FRAME_TL; set_win_tiles(0, y, 1, 1, &t);
      t = TILE_FRAME_TR; set_win_tiles(19, y, 1, 1, &t);
      t = TILE_FRAME_BL; set_win_tiles(0, y + h - 1, 1, 1, &t);
      t = TILE_FRAME_BR; set_win_tiles(19, y + h - 1, 1, 1, &t);
      t = TILE_FRAME_L; { uint8_t r; for (r = 1; r < h - 1; r++) set_win_tiles(0, y + r, 1, 1, &t); }
      t = TILE_FRAME_R; { uint8_t r; for (r = 1; r < h - 1; r++) set_win_tiles(19, y + r, 1, 1, &t); }
    }
    VBK_REG = 1; fill_win(0, y, 20, 1, 7, 7); VBK_REG = 0;
}

// ---------- HUD ----------
const char *item_name(uint8_t it) {
    switch (it) {
        case ITEM_BOOM: return "BUMERANGUE";
        case ITEM_BOMB: return "BOMBA";
        case ITEM_POTION: return "POCAO";
        case ITEM_CLOAK: return "CAPA INVIS.";
        case ITEM_KEY: return "CHAVE";
        default: return "---";
    }
}
void num_str(char *dst, uint16_t v, uint8_t digits) {
    uint8_t i;
    for (i = 0; i < digits; i++) dst[i] = '0';
    dst[digits] = 0;
    i = digits;
    while (v && i) { dst[--i] = '0' + (v % 10); v /= 10; }
}
void draw_hud(void) {
    uint8_t i, t;
    char buf[8];
    fill_bkg(0, 0, 20, 2, TILE_UI_BG, 7);
    for (i = 0; i < hearts_max / 2 && i < 8; i++) {
        if (hearts >= (i + 1) * 2) t = TILE_HEART_FULL;
        else if (hearts == i * 2 + 1) t = TILE_HEART_HALF;
        else t = TILE_HEART_EMPTY;
        VBK_REG = 0; set_bkg_tiles(i, 0, 1, 1, &t);
        VBK_REG = 1; t = 7; set_bkg_tiles(i, 0, 1, 1, &t); VBK_REG = 0;
    }
    t = TILE_RUPEE_T; VBK_REG = 0; set_bkg_tiles(9, 0, 1, 1, &t);
    VBK_REG = 1; t = 0; set_bkg_tiles(9, 0, 1, 1, &t); VBK_REG = 0;
    num_str(buf, rupees, 3); draw_text_bkg(10, 0, buf);
    t = TILE_KEY_T; VBK_REG = 0; set_bkg_tiles(14, 0, 1, 1, &t);
    VBK_REG = 1; t = 5; set_bkg_tiles(14, 0, 1, 1, &t); VBK_REG = 0;
    num_str(buf, keys, 1); draw_text_bkg(15, 0, buf);
    draw_text_bkg(0, 1, "A:");
    draw_text_bkg(2, 1, item_name(equip));
    if (equip == ITEM_BOMB) { num_str(buf, bombs_n, 2); draw_text_bkg(13, 1, buf); }
    if (equip == ITEM_POTION) { num_str(buf, potions_n, 1); draw_text_bkg(13, 1, buf); }
    if (boss_active) {
        draw_text_bkg(13, 1, "CHEFE");
        num_str(buf, boss_hp > 0 ? boss_hp : 0, 2); draw_text_bkg(18, 1, buf);
    }
    hud_dirty = 0;
}
void show_toast(const char *s) {
    uint8_t i = 0;
    while (s[i] && i < 38) { toast_buf[i] = s[i]; i++; }
    toast_buf[i] = 0;
    toast_timer = 150;
    SHOW_WIN; WY_REG = 112;
    draw_box_win(0, 4);
    // quebra em 2 linhas de 18
    {
        char line[19]; uint8_t j;
        for (j = 0; j < 18 && toast_buf[j]; j++) line[j] = toast_buf[j];
        line[j] = 0; draw_text_win(1, 1, line);
        if (toast_buf[18]) {
            for (j = 0; j < 18 && toast_buf[18 + j]; j++) line[j] = toast_buf[18 + j];
            line[j] = 0; draw_text_win(1, 2, line);
        }
    }
}

// ---------- mapa ----------
uint8_t tile_for(char c) {
    switch (c) {
        case '#': return (room_theme >= 2 && room_theme != 3 && room_theme != 4) ? TILE_DWALL : TILE_TREE;
        case '.': return (room_theme == 2 || room_theme == 5) ? TILE_FLOOR : TILE_GRASS;
        case ',': return TILE_GRASS2;
        case 'p': return TILE_PATH;
        case 'T': return TILE_TREE;
        case 'b': return TILE_BUSH;
        case 'r': return TILE_ROCK;
        case 'H': return TILE_WALL_HOUSE;
        case 'R': return TILE_ROOF;
        case 'D': return TILE_DOOR;
        case 'W': return TILE_WINDOW;
        case '~': return TILE_WATER;
        case 's': return TILE_SAND;
        case '=': return TILE_BRIDGE;
        case 'f': return TILE_FENCE;
        case 'S': return TILE_SIGN;
        case 'C': return TILE_CRYSTAL;
        case 't': return TILE_TORCH;
        case 'B': case 'O': return TILE_BLOCK;
        case 'o': return TILE_BUTTON_UP;
        case 'F': return TILE_SUNFLOWER;
        case '*': return TILE_FLOWER;
        case '^': return TILE_TALLGRASS;
        case 'X': return TILE_CRACK;
        case 'A': return TILE_ALTAR;
        case 'G': return TILE_PILLAR;
        case 'c': return TILE_CHEST;
        case 'e': return TILE_CHEST_OPEN;
        case 'L': return TILE_DOOR;
        default: return TILE_GRASS;
    }
}
uint8_t is_solid(char c) {
    switch (c) {
        case '#': case 'T': case 'b': case 'r': case 'H': case 'R': case 'D':
        case 'W': case '~': case 'f': case 'S': case 'C': case 't': case 'B':
        case 'O': case 'F': case 'X': case 'A': case 'G': case 'c': case 'e':
        case 'L':
            return 1;
        default: return 0;
    }
}
char map_at_px(int16_t x, int16_t y) {
    int16_t tx = x >> 3, ty = y >> 3;
    if (tx < 0 || tx >= 20 || ty < 0 || ty >= 16) return '#';
    return room_map[ty * 20 + tx];
}
// caixa dos pes 10x6 em (x+3,y+10)
uint8_t feet_blocked(int16_t x, int16_t y) {
    return is_solid(map_at_px(x + 3, y + 10)) || is_solid(map_at_px(x + 12, y + 10)) ||
           is_solid(map_at_px(x + 3, y + 15)) || is_solid(map_at_px(x + 12, y + 15));
}
void redraw_tile(uint8_t tx, uint8_t ty) {
    uint8_t t = tile_for(room_map[ty * 20 + tx]);
    uint8_t pal = bg_pal_ram[t];
    VBK_REG = 0; set_bkg_tiles(tx, ty + 2, 1, 1, &t);
    VBK_REG = 1; set_bkg_tiles(tx, ty + 2, 1, 1, &pal); VBK_REG = 0;
}
void draw_room(void) {
    static uint8_t row[20];
    uint8_t x, y;
    for (y = 0; y < 16; y++) {
        for (x = 0; x < 20; x++) row[x] = tile_for(room_map[y * 20 + x]);
        VBK_REG = 0; set_bkg_tiles(0, y + 2, 20, 1, row);
        for (x = 0; x < 20; x++) row[x] = bg_pal_ram[row[x]];
        VBK_REG = 1; set_bkg_tiles(0, y + 2, 20, 1, row);
    }
    VBK_REG = 0;
    fill_bkg(0, 0, 20, 2, TILE_UI_BG, 7);
}

// ---------- save SRAM ----------
typedef struct {
    char magic[4];
    uint8_t room, hearts, hearts_max, keys, bombs_n, potions_n, equip;
    uint16_t rupees;
    uint8_t owned[7];
    uint8_t powers[3];
    uint8_t chest_open[NUM_ROOMS];
    uint8_t crack_open[NUM_ROOMS];
    uint8_t boss_dead[5];
    uint8_t checkpoint, boss_door;
    int16_t px, py;
    uint8_t checksum;
} save_t;
static save_t save_buf;
uint8_t save_checksum(save_t *s) {
    uint8_t *p = (uint8_t *)s; uint8_t sum = 0; uint16_t i;
    for (i = 0; i < sizeof(save_t) - 1; i++) sum += p[i];
    return sum;
}
void save_game(void) {
    uint8_t i;
    memset(&save_buf, 0, sizeof(save_buf));
    memcpy(save_buf.magic, "ALV1", 4);
    save_buf.room = cur_room; save_buf.hearts = hearts; save_buf.hearts_max = hearts_max;
    save_buf.keys = keys; save_buf.bombs_n = bombs_n; save_buf.potions_n = potions_n;
    save_buf.equip = equip; save_buf.rupees = rupees;
    for (i = 0; i < 7; i++) save_buf.owned[i] = owned[i];
    save_buf.powers[0] = power_giro; save_buf.powers[1] = power_mare; save_buf.powers[2] = power_vento;
    for (i = 0; i < NUM_ROOMS; i++) { save_buf.chest_open[i] = chest_open[i]; save_buf.crack_open[i] = crack_open[i]; }
    for (i = 0; i < 5; i++) save_buf.boss_dead[i] = boss_dead[i];
    save_buf.checkpoint = checkpoint_room; save_buf.boss_door = boss_door_unlocked;
    save_buf.px = px >> 4; save_buf.py = py >> 4;
    save_buf.checksum = save_checksum(&save_buf);
    ENABLE_RAM; SWITCH_RAM(0);
    memcpy((void *)0xA000, &save_buf, sizeof(save_t));
    DISABLE_RAM;
    save_exists = 1;
}
uint8_t load_game(void) {
    uint8_t i;
    ENABLE_RAM; SWITCH_RAM(0);
    memcpy(&save_buf, (void *)0xA000, sizeof(save_t));
    DISABLE_RAM;
    if (memcmp(save_buf.magic, "ALV1", 4) != 0) return 0;
    if (save_buf.checksum != save_checksum(&save_buf)) return 0;
    cur_room = save_buf.room; hearts = save_buf.hearts; hearts_max = save_buf.hearts_max;
    keys = save_buf.keys; bombs_n = save_buf.bombs_n; potions_n = save_buf.potions_n;
    equip = save_buf.equip; rupees = save_buf.rupees;
    for (i = 0; i < 7; i++) owned[i] = save_buf.owned[i];
    power_giro = save_buf.powers[0]; power_mare = save_buf.powers[1]; power_vento = save_buf.powers[2];
    for (i = 0; i < NUM_ROOMS; i++) { chest_open[i] = save_buf.chest_open[i]; crack_open[i] = save_buf.crack_open[i]; }
    for (i = 0; i < 5; i++) boss_dead[i] = save_buf.boss_dead[i];
    checkpoint_room = save_buf.checkpoint; boss_door_unlocked = save_buf.boss_door;
    px = save_buf.px << 4; py = save_buf.py << 4;
    return 1;
}
void new_game_state(void) {
    uint8_t i;
    cur_room = 0; hearts_max = 8; hearts = 8; rupees = 0;
    keys = 0; bombs_n = 0; potions_n = 0; equip = ITEM_NONE;
    for (i = 0; i < 7; i++) owned[i] = 0;
    power_giro = power_mare = power_vento = 0;
    for (i = 0; i < NUM_ROOMS; i++) { chest_open[i] = 0; crack_open[i] = 0; }
    for (i = 0; i < 5; i++) boss_dead[i] = 0;
    checkpoint_room = 0; boss_door_unlocked = 0;
    px = 72 << 4; py = 88 << 4; facing = 0;
    play_minutes = 0; play_frames_lo = 0;
}

// ---------- dialogo ----------
void start_dialog_text(const char *src, uint8_t after) {
    uint8_t i = 0;
    uint16_t pos = 0;
    while (src[i] && i < 218) { dlg_buf[i] = src[i]; i++; }
    dlg_buf[i] = 0;
    dlg_num_lines = 0;
    while (dlg_buf[pos] && dlg_num_lines < 12) {
        uint8_t col = 0, last_space = 0;
        uint16_t line_start = pos, scan = pos;
        while (dlg_buf[scan] && col < 18) {
            if (dlg_buf[scan] == ' ') last_space = (uint8_t)(scan - line_start);
            scan++; col++;
        }
        if (dlg_buf[scan] && dlg_buf[scan] != ' ' && last_space)
            scan = line_start + last_space;
        col = 0;
        while (pos < scan && col < 18) dlg_lines[dlg_num_lines][col++] = dlg_buf[pos++];
        dlg_lines[dlg_num_lines][col] = 0;
        dlg_num_lines++;
        if (dlg_buf[pos] == ' ') pos++;
    }
    dlg_page = 0; dlg_chars = 0; dlg_after = after;
    gmode = MODE_DIALOG;
    SHOW_WIN; WY_REG = 88;
    draw_dialog();
}
void start_dialog(uint8_t id, uint8_t after) {
    static char buf[220];
    const char *src;
    SWITCH_ROM(2);
    src = dialogs[id];
    { uint8_t i = 0; while (src[i] && i < 218) { buf[i] = src[i]; i++; } buf[i] = 0; }
    SWITCH_ROM(1);
    start_dialog_text(buf, after);
}
uint8_t dialog_page_chars(uint8_t page) {
    uint8_t total = 0, l;
    for (l = 0; l < 3; l++) {
        uint8_t idx = page * 3 + l, n = 0;
        if (idx >= dlg_num_lines) break;
        while (dlg_lines[idx][n]) n++;
        total += n + 1;
    }
    return total;
}
void draw_dialog(void) {
    uint8_t l, shown = dlg_chars;
    draw_box_win(0, 7);
    for (l = 0; l < 3; l++) {
        uint8_t idx = dlg_page * 3 + l, n = 0, i;
        char buf[19];
        if (idx >= dlg_num_lines) break;
        while (dlg_lines[idx][n]) n++;
        if (shown == 0) break;
        if (shown >= n) {
            draw_text_win(1, 1 + l * 2, dlg_lines[idx]);
            shown = shown > n + 1 ? shown - (n + 1) : 0;
        } else {
            for (i = 0; i < shown && i < 18; i++) buf[i] = dlg_lines[idx][i];
            buf[i] = 0;
            draw_text_win(1, 1 + l * 2, buf);
            shown = 0;
        }
    }
    if (dlg_chars >= dialog_page_chars(dlg_page)) draw_text_win(16, 5, "v");
}

// ---------- salas ----------
void load_room(uint8_t id, uint8_t from_side) {
    const room_t *r;
    uint8_t i, x, y;
    cur_room = id;
    SWITCH_ROM(2);
    r = &rooms[id];
    memcpy(room_map, r->map, 320);
    { uint8_t j = 0; while (r->name[j] && j < 23) { room_name[j] = r->name[j]; j++; } room_name[j] = 0; }
    { uint8_t j = 0; while (r->objective[j] && j < 27) { room_objective[j] = r->objective[j]; j++; } room_objective[j] = 0; }
    room_theme = r->theme; room_boss = r->boss; room_chest_item = r->chest_item;
    for (i = 0; i < 4; i++) room_exits[i] = r->exits[i];
    num_enemies = r->num_enemies;
    for (i = 0; i < num_enemies && i < 6; i++) {
        enemies[i].type = r->enemies[i * 3];
        enemies[i].x = (r->enemies[i * 3 + 1] * 8) << 4;
        enemies[i].y = (r->enemies[i * 3 + 2] * 8) << 4;
        enemies[i].state = 0; enemies[i].timer = 30 + i * 17;
        enemies[i].vx = 0; enemies[i].vy = 0; enemies[i].stun = 0; enemies[i].flash = 0;
        switch (enemies[i].type) {
            case EN_SLIME: enemies[i].hp = 2; break;
            case EN_SPIDER: enemies[i].hp = 3; break;
            case EN_BAT: enemies[i].hp = 1; break;
            case EN_SKEL: enemies[i].hp = 4; break;
            case EN_FROG: enemies[i].hp = 3; break;
            case EN_HEDGE: enemies[i].hp = 4; break;
            default: enemies[i].hp = 3; break;
        }
    }
    num_npcs = r->num_npcs;
    for (i = 0; i < num_npcs && i < 2; i++) {
        npcs[i].spr = r->npcs[i * 4]; npcs[i].dlg = r->npcs[i * 4 + 1];
        npcs[i].x = r->npcs[i * 4 + 2]; npcs[i].y = r->npcs[i * 4 + 3];
    }
    SWITCH_ROM(1);
    // bau ja aberto / parede rachada ja aberta
    for (y = 0; y < 16; y++) for (x = 0; x < 20; x++) {
        char c = room_map[y * 20 + x];
        if (c == 'c' && chest_open[id]) room_map[y * 20 + x] = 'e';
        if (c == 'X' && crack_open[id]) room_map[y * 20 + x] = '.';
    }
    gate_open = 0;
    num_btns = 0;
    for (y = 0; y < 16; y++) for (x = 0; x < 20; x++) {
        char c = room_map[y * 20 + x];
        if ((c == 'o' || c == 'O') && num_btns < 4) {
            btn_x[num_btns] = x; btn_y[num_btns] = y; num_btns++;
        }
    }
    boom_active = 0; bomb_active = 0;
    for (i = 0; i < 6; i++) projs[i].active = 0;
    for (i = 0; i < 4; i++) drops[i].active = 0;
    boss_active = 0;
    if (room_boss && !boss_dead[room_boss]) spawn_boss();
    else num_enemies = room_boss ? 0 : num_enemies;
    // posicao de entrada
    if (from_side == 0) { px = 72 << 4; py = 8 << 4; facing = 0; }        // veio do norte
    else if (from_side == 2) { px = 72 << 4; py = 104 << 4; facing = 1; } // veio do sul
    else if (from_side == 3) { px = 8 << 4; py = 56 << 4; facing = 3; }   // veio do oeste
    else if (from_side == 1) { px = 136 << 4; py = 56 << 4; facing = 2; } // veio do leste
    // from_side 255 = manter posicao (continue)
    if (!room_boss) checkpoint_room = id;
    draw_room();
    hud_dirty = 1;
    if (boss_active) set_song(2);
    else if (room_theme == 2 || room_theme == 5) set_song(1);
    else set_song(0);
    show_toast(room_name);
    if (boss_active && !boss_intro_done) {
        boss_intro_done = 1;
        start_dialog(2 + room_boss * 2 - 1 + 0, 0); // ids 3,5,7,9
    }
    save_game();
}

int16_t dist2_approx(int16_t dx, int16_t dy) {
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    return dx + dy;
}
void hurt_player(uint8_t halves, int16_t from_x, int16_t from_y) {
    if (invuln || roll_timer || invis_timer > 0 && halves == 0) return;
    if (invuln || roll_timer) return;
    if (hearts > halves) hearts -= halves; else hearts = 0;
    invuln = 70;
    no_damage_timer = 0;
    sfx_noise(6, 0x53);
    // empurrao
    if ((px >> 4) < from_x) px -= 10 << 4; else px += 10 << 4;
    if ((py >> 4) < from_y) py -= 6 << 4; else py += 6 << 4;
    if (feet_blocked(px >> 4, py >> 4)) { px = (px >> 4) << 4; }
    hud_dirty = 1;
    if (hearts == 0) {
        gmode = MODE_OVER;
        set_song(255);
        fill_bkg(0, 0, 20, 18, TILE_UI_BG, 7);
        draw_text_bkg(5, 6, "GAME OVER");
        draw_text_bkg(2, 9, "SOFIA CAIU NO");
        draw_text_bkg(2, 10, "CREP" "\x84" "SCULO...");
        draw_text_bkg(2, 13, "APERTE START P/");
        draw_text_bkg(2, 14, "VOLTAR AO CHECKPOINT");
        WY_REG = 144;
    }
}
void heal(uint8_t halves) {
    hearts += halves;
    if (hearts > hearts_max) hearts = hearts_max;
    hud_dirty = 1;
}
void spawn_drop(int16_t x, int16_t y) {
    uint8_t i;
    for (i = 0; i < 4; i++) if (!drops[i].active) {
        drops[i].active = 1;
        drops[i].kind = ((frame + i * 7) % 3 == 0) ? 1 : 0; // 0 rupia 1 coracao
        drops[i].x = x; drops[i].y = y; drops[i].timer = 600;
        return;
    }
}
void spawn_proj(uint8_t kind, int16_t x, int16_t y, int16_t vx, int16_t vy) {
    uint8_t i;
    for (i = 0; i < 6; i++) if (!projs[i].active) {
        projs[i].active = 1; projs[i].kind = kind;
        projs[i].x = x; projs[i].y = y; projs[i].vx = vx; projs[i].vy = vy;
        return;
    }
}
// tiro mirado na Sofia
void shoot_at_player(uint8_t kind, int16_t x, int16_t y, int16_t speed) {
    int16_t dx = (px >> 4) + 8 - x, dy = (py >> 4) + 8 - y;
    int16_t adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    int16_t m = adx > ady ? adx : ady;
    if (m == 0) m = 1;
    spawn_proj(kind, x << 4, y << 4, (dx * speed) / m, (dy * speed) / m);
}

void damage_enemy(uint8_t i, uint8_t dmg, int16_t kx, int16_t ky) {
    enemy_t *e = &enemies[i];
    if (e->hp <= 0) return;
    if (e->type == EN_HEDGE && e->state == 2 && !e->stun) { sfx_beep(30); return; } // enrolado
    if (e->type == EN_GHOST && e->state == 2) return; // sumido
    e->hp -= dmg;
    e->flash = 8;
    e->x += kx; e->y += ky;
    sfx_noise(4, 0x43);
    if (e->hp <= 0) {
        spawn_drop(e->x >> 4, e->y >> 4);
        if ((frame & 3) == 0) spawn_drop((e->x >> 4) + 8, e->y >> 4);
        sfx_beep(28);
    }
}

// ---------- chefes ----------






// ---------- espada ----------



// ---------- inimigos ----------



// ---------- interacoes ----------
void give_item(uint8_t it) {
    char buf[40];
    owned[it] = 1;
    if (it == ITEM_BOMB) bombs_n += 10;
    if (it == ITEM_POTION) potions_n += 1;
    if (it == ITEM_KEY) keys += 1;
    if (it == ITEM_HEARTC) { hearts_max += 2; heal(hearts_max); }
    if (it != ITEM_HEARTC && it != ITEM_KEY) equip = it;
    strcpy(buf, "VOC" "\x87" " PEGOU: ");
    strcat(buf, it == ITEM_HEARTC ? "CORACAO EXTRA" : item_name(it));
    show_toast(buf);
    sfx_beep(24);
    hud_dirty = 1;
}
uint8_t try_interact(void) {
    int16_t pcx = (px >> 4) + 8, pcy = (py >> 4) + 8;
    uint8_t i, x, y;
    // NPC perto
    for (i = 0; i < num_npcs; i++) {
        int16_t nx = npcs[i].x * 8 + 8, ny = npcs[i].y * 8 + 8;
        if (dist2_approx(pcx - nx, pcy - ny) < 26) {
            if (npcs[i].dlg == 2 && hearts < hearts_max && rupees >= 8) {
                rupees -= 8; heal(hearts_max);
                show_toast("RUI CUROU VOC" "\x87" "! -8 RUPIAS");
                hud_dirty = 1;
            } else start_dialog(npcs[i].dlg, 0);
            return 1;
        }
    }
    // bau / placa adjacentes
    for (y = 0; y < 16; y++) for (x = 0; x < 20; x++) {
        char c = room_map[y * 20 + x];
        if ((c == 'c' || c == 'S') && dist2_approx(pcx - (x * 8 + 4), pcy - (y * 8 + 4)) < 26) {
            if (c == 'c') {
                room_map[y * 20 + x] = 'e';
                redraw_tile(x, y);
                chest_open[cur_room] = 1;
                if (room_chest_item) give_item(room_chest_item);
                save_game();
            } else {
                start_dialog(cur_room == 9 ? 12 : 11, 0);
            }
            return 1;
        }
    }
    return 0;
}
void use_item(void) {
    if (try_interact()) return;
    switch (equip) {
        case ITEM_BOOM:
            if (!boom_active) {
                int16_t vx = 0, vy = 0;
                if (joy & J_LEFT) vx = -36; if (joy & J_RIGHT) vx = 36;
                if (joy & J_UP) vy = -36; if (joy & J_DOWN) vy = 36;
                if (!vx && !vy) {
                    if (facing == 0) vy = 36; else if (facing == 1) vy = -36;
                    else if (facing == 2) vx = -36; else vx = 36;
                }
                boom_active = 1; boom_return = 0;
                boom_x = px; boom_y = py; boom_vx = vx; boom_vy = vy;
                sfx_beep(27);
            }
            break;
        case ITEM_BOMB:
            if (!bomb_active && bombs_n > 0) {
                bombs_n--; bomb_active = 1; bomb_timer = 110;
                bomb_x = px; bomb_y = py;
                hud_dirty = 1;
            } else if (bombs_n == 0) show_toast("SEM BOMBAS!");
            break;
        case ITEM_POTION:
            if (potions_n > 0 && hearts < hearts_max) {
                potions_n--; heal(hearts_max);
                show_toast("POCAO! CORACOES CHEIOS");
                sfx_beep(25);
            } else if (potions_n == 0) show_toast("SEM POCAO!");
            break;
        case ITEM_CLOAK:
            if (!invis_timer && !invis_cd) {
                invis_timer = 300; invis_cd = 600;
                show_toast("CAPA DA INVISIBILIDADE!");
                sfx_beep(29);
            }
            break;
        default:
            break;
    }
}
void cycle_item(void) {
    uint8_t i, start = equip;
    for (i = 1; i <= 5; i++) {
        uint8_t cand = (start + i) % 6;
        if (cand >= 1 && cand <= 4 && owned[cand]) { equip = cand; break; }
    }
    hud_dirty = 1;
    sfx_beep(26);
}
void check_puzzle(void) {
    uint8_t i, pressed = 0;
    int16_t pcx, pcy;
    if (!num_btns || gate_open) return;
    if (frame & 3) return;
    pcx = (px >> 4) + 8; pcy = (py >> 4) + 8;
    for (i = 0; i < num_btns; i++) {
        char c = room_map[btn_y[i] * 20 + btn_x[i]];
        if (c == 'O') pressed++;
        else if (pcx >= btn_x[i] * 8 && pcx < btn_x[i] * 8 + 8 &&
                 pcy >= btn_y[i] * 8 && pcy < btn_y[i] * 8 + 8) pressed++;
    }
    if (pressed >= num_btns) {
        uint8_t x, y;
        gate_open = 1;
        for (y = 0; y < 16; y++) for (x = 0; x < 20; x++) {
            if (room_map[y * 20 + x] == 'G') { room_map[y * 20 + x] = '.'; redraw_tile(x, y); }
        }
        show_toast("BOT" "\x8a" "ES: TODOS! A GRADE ABRIU");
        sfx_beep(24);
    } else if (pressed && !toast_timer && (frame % 200) == 0) {
        char buf[24]; char n[4];
        strcpy(buf, "BOT" "\x8a" "ES: ");
        num_str(n, pressed, 1); strcat(buf, n); strcat(buf, " DE ");
        num_str(n, num_btns, 1); strcat(buf, n);
        show_toast(buf);
    }
}
uint8_t push_block(int16_t nx, int16_t ny, int8_t dirx, int8_t diry) {
    // tenta empurrar bloco na frente dos pes
    int16_t fx = nx + 8 + dirx * 8, fy = ny + 13 + diry * 8;
    int16_t tx = fx >> 3, ty = fy >> 3;
    char c, beyond;
    if (tx < 0 || tx >= 20 || ty < 0 || ty >= 16) return 0;
    c = room_map[ty * 20 + tx];
    if (c != 'B' && c != 'O') return 0;
    if (tx + dirx < 0 || tx + dirx >= 20 || ty + diry < 0 || ty + diry >= 16) return 0;
    beyond = room_map[(ty + diry) * 20 + (tx + dirx)];
    if (beyond != '.' && beyond != 'o' && beyond != 'p') return 0;
    room_map[ty * 20 + tx] = (c == 'O') ? 'o' : '.';
    room_map[(ty + diry) * 20 + (tx + dirx)] = (beyond == 'o') ? 'O' : 'B';
    redraw_tile(tx, ty);
    redraw_tile(tx + dirx, ty + diry);
    sfx_noise(3, 0x33);
    return 1;
}

void try_transition(void) {
    int16_t x = px >> 4, y = py >> 4;
    uint8_t side = 255;
    if (y < 6) side = 0;
    else if (y > 106) side = 2;
    else if (x < 6) side = 3;
    else if (x > 138) side = 1;
    if (side == 255) return;
    // segredos: pisar na parede rachada aberta
    if (cur_room == 2 && side == 0 && crack_open[2]) { load_room(14, 2); return; }
    if (cur_room == 14 && side == 2) { load_room(2, 0); px = 72 << 4; py = 16 << 4; return; }
    if (cur_room == 16 && side == 3) { load_room(13, 1); return; }
    if (room_exits[side] == 255) {
        // volta p/ dentro
        if (side == 0) py = 4 << 4; if (side == 2) py = 108 << 4;
        if (side == 3) px = 4 << 4; if (side == 1) px = 140 << 4;
        return;
    }
    if (boss_active) {
        show_toast("PORTAS SELADAS!");
        if (side == 0) py = 12 << 4; if (side == 2) py = 100 << 4;
        if (side == 3) px = 12 << 4; if (side == 1) px = 132 << 4;
        return;
    }
    // porta trancada do arsenal -> salao de Aldan
    if (cur_room == 4 && side == 1 && !boss_door_unlocked) {
        if (keys > 0) {
            keys--; boss_door_unlocked = 1;
            show_toast("CHAVE USADA! PORTA ABERTA");
            hud_dirty = 1;
        } else {
            show_toast("TRANCADO. PRECISA DE CHAVE");
            px = 132 << 4;
            return;
        }
    }
    {
        uint8_t dest = room_exits[side];
        uint8_t from = (side == 0) ? 2 : (side == 2) ? 0 : (side == 1) ? 3 : 1;
        boss_intro_done = 0;
        load_room(dest, from);
    }
}

// ---------- jogador ----------
void update_player(void) {
    int16_t vx = 0, vy = 0;
    int16_t speed = 19; // ~1.2 px/frame
    uint8_t moving = 0;
    if (invuln) invuln--;
    if (roll_cd) roll_cd--;
    if (invis_timer) invis_timer--;
    if (invis_cd) invis_cd--;
    if (power_mare && hearts < hearts_max && !boss_active) {
        if (++no_damage_timer > 480) { heal(1); no_damage_timer = 0; }
    }
    // ataque
    if (atk_timer) {
        atk_timer--;
        if (atk_timer == 10) apply_sword(0);
    }
    if ((joy_pressed & J_B) && !atk_timer && !roll_timer) {
        atk_timer = 16; atk_dir = facing; charge_timer = 0;
        sfx_noise(2, 0x23);
        if (invis_timer) invis_timer = 0;
    }
    if ((joy & J_B) && power_giro && !atk_timer) {
        if (++charge_timer == 45) sfx_beep(28);
    } else if (!(joy & J_B)) {
        if (power_giro && charge_timer >= 45 && !atk_timer) {
            atk_timer = 20; atk_dir = facing;
            apply_sword(1);
            sfx_noise(8, 0x53);
            if (invis_timer) invis_timer = 0;
        }
        charge_timer = 0;
    }
    if (joy_pressed & J_A) use_item();
    if (joy_pressed & J_SELECT) cycle_item();
    // rolamento: dois toques na mesma direcao
    {
        uint8_t dir_pressed = 255;
        if (joy_pressed & J_DOWN) dir_pressed = 0;
        else if (joy_pressed & J_UP) dir_pressed = 1;
        else if (joy_pressed & J_LEFT) dir_pressed = 2;
        else if (joy_pressed & J_RIGHT) dir_pressed = 3;
        if (dir_pressed != 255) {
            if (dir_pressed == last_tap_dir && (frame - last_tap_time) < 22 && !roll_cd && !roll_timer) {
                roll_timer = power_vento ? 20 : 15;
                roll_dir = dir_pressed;
                roll_cd = 34;
                sfx_noise(3, 0x33);
            }
            last_tap_dir = dir_pressed; last_tap_time = frame;
        }
    }
    if (roll_timer) {
        roll_timer--;
        speed = 46;
        if (roll_dir == 0) vy = speed; else if (roll_dir == 1) vy = -speed;
        else if (roll_dir == 2) vx = -speed; else vx = speed;
        moving = 1;
    } else {
        if (joy & J_LEFT) { vx = -speed; facing = 2; moving = 1; }
        if (joy & J_RIGHT) { vx = speed; facing = 3; moving = 1; }
        if (joy & J_UP) { vy = -speed; facing = 1; moving = 1; }
        if (joy & J_DOWN) { vy = speed; facing = 0; moving = 1; }
        if (vx && vy) { vx = vx * 3 / 4; vy = vy * 3 / 4; }
    }
    if (moving) {
        int16_t nx = px + vx, ny = py + vy;
        walk_anim++;
        if (!feet_blocked(nx >> 4, py >> 4)) px = nx;
        else if (vx && (frame & 7) == 0) push_block(px >> 4, py >> 4, vx > 0 ? 1 : -1, 0);
        if (!feet_blocked(px >> 4, ny >> 4)) py = ny;
        else if (vy && (frame & 7) == 0) push_block(px >> 4, py >> 4, 0, vy > 0 ? 1 : -1);
        // empurrar NPC nao; NPC bloqueia suave
    }
    // limites suaves (transicao trata as bordas)
    if (px < 0) px = 0; if (px > (144 << 4)) px = 144 << 4;
    if (py < 0) py = 0; if (py > (112 << 4)) py = 112 << 4;
    try_transition();
    check_puzzle();
}

// ---------- projeteis / itens no chao / bumerangue / bomba ----------


// ---------- desenho de sprites ----------
static uint8_t oam_next;





// ---------- telas ----------





// ---------- main ----------
void start_play(uint8_t continue_game) {
    gmode = MODE_PLAY;
    HIDE_WIN; SHOW_BKG; SHOW_SPRITES;
    WX_REG = 7;
    if (continue_game && load_game()) {
        boss_intro_done = 1;
        load_room(cur_room, 255);
        // load_room salva por cima da posicao; restaura posicao salva
        load_game();
        draw_room();
    } else {
        new_game_state();
        boss_intro_done = 0;
        load_room(0, 255);
    }
    draw_hud();
}
void main(void) {
    uint8_t i;
    DISPLAY_OFF;
    cpu_fast();
    SWITCH_ROM(3);
    memcpy(font_map_ram, font_ascii_map, 128);
    memcpy(bg_pal_ram, bg_tile_pal, 52);
    set_bkg_data(0, NUM_BG_TILES, bg_tiles);
    set_sprite_data(0, NUM_SPR_TILES, spr_tiles);
    set_bkg_palette(0, 8, bg_palettes);
    set_sprite_palette(0, 8, obj_palettes);
    SWITCH_ROM(1);
    SPRITES_8x16;
    NR52_REG = 0x80; NR51_REG = 0xFF; NR50_REG = 0x77;
    song_id = 255;
    // checa save
    save_exists = load_game() ? 1 : 0;
    gmode = MODE_TITLE;
    title_sel = save_exists ? 0 : 1;
    draw_title();
    SHOW_BKG; SHOW_SPRITES; HIDE_WIN;
    DISPLAY_ON;
    set_song(0);
    while (1) {
        vsync();
        frame++;
        joy_prev = joy;
        joy = joypad();
        joy_pressed = joy & ~joy_prev;
        audio_update();
        if (gmode == MODE_PLAY || gmode == MODE_DIALOG || gmode == MODE_PAUSE) {
            if (++play_frames_lo >= 3600) { play_frames_lo = 0; if (play_minutes < 999) play_minutes++; }
        }
        switch (gmode) {
            case MODE_TITLE:
                if (joy_pressed & J_DOWN) { title_sel = (title_sel + 1) % 3; if (!save_exists && title_sel == 0) title_sel = 1; draw_title(); sfx_beep(26); }
                if (joy_pressed & J_UP) { title_sel = (title_sel + 2) % 3; if (!save_exists && title_sel == 0) title_sel = 2; draw_title(); sfx_beep(26); }
                if (joy_pressed & (J_A | J_B | J_START)) {
                    if (title_sel == 0) start_play(1);
                    else if (title_sel == 1) start_play(0);
                    else { gmode = MODE_CREDITS; credits_page = 0; draw_credits(); }
                }
                break;
            case MODE_CREDITS:
                if (joy_pressed) {
                    credits_page++;
                    if (credits_page > 2) { gmode = MODE_TITLE; draw_title(); }
                    else draw_credits();
                }
                break;
            case MODE_PLAY:
                if (joy_pressed & J_START) {
                    gmode = MODE_PAUSE;
                    draw_pause();
                    break;
                }
                update_player();
                if (gmode != MODE_PLAY) break; // dialogo de chefe / game over
                update_enemies();
                update_boss();
                update_objects();
                if (toast_timer) {
                    if (--toast_timer == 0) { HIDE_WIN; draw_hud(); }
                } else if (hud_dirty) draw_hud();
                break;
            case MODE_DIALOG: {
                uint8_t len;
                len = dialog_page_chars(dlg_page);
                if ((frame & 1) && dlg_chars < len) { dlg_chars++; draw_dialog(); }
                if (joy_pressed) {
                    if (dlg_chars < len) { dlg_chars = len; draw_dialog(); }
                    else {
                        uint8_t nlen;
                        nlen = dialog_page_chars(dlg_page + 1);
                        if (nlen > 0) { dlg_page++; dlg_chars = 0; draw_dialog(); }
                        else {
                            HIDE_WIN;
                            draw_hud();
                            if (dlg_after == 9) {
                                gmode = MODE_END;
                                draw_ending();
                                set_song(0);
                            } else gmode = MODE_PLAY;
                        }
                    }
                }
                break;
            }
            case MODE_PAUSE:
                if (joy_pressed & J_A) { save_game(); show_toast("JOGO SALVO!"); gmode = MODE_PLAY; }
                else if (joy_pressed & (J_START | J_B)) {
                    gmode = MODE_PLAY;
                    HIDE_WIN;
                    draw_hud();
                }
                break;
            case MODE_OVER:
                if (joy_pressed & J_START) {
                    hearts = hearts_max;
                    gmode = MODE_PLAY;
                    HIDE_WIN;
                    boss_intro_done = 0;
                    load_room(checkpoint_room, 255);
                    px = 72 << 4; py = 64 << 4;
                    draw_hud();
                }
                break;
            case MODE_END:
                if (joy_pressed & J_START) {
                    gmode = MODE_TITLE;
                    save_exists = 1;
                    title_sel = 0;
                    HIDE_WIN;
                    draw_title();
                }
                break;
        }
        draw_sprites();
        (void)i;
    }
}
