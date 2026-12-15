#ifndef GAME_H
#define GAME_H
#include <gb/gb.h>
#include <gb/cgb.h>
#include <string.h>
#include <stdlib.h>
#include "assets.h"
#include "data.h"

#define MODE_TITLE 0
#define MODE_PLAY 1
#define MODE_DIALOG 2
#define MODE_PAUSE 3
#define MODE_OVER 4
#define MODE_END 5
#define MODE_CREDITS 6

#define ITEM_NONE 0
#define ITEM_BOOM 1
#define ITEM_BOMB 2
#define ITEM_POTION 3
#define ITEM_CLOAK 4
#define ITEM_KEY 5
#define ITEM_HEARTC 6

#define EN_SLIME 0
#define EN_SPIDER 1
#define EN_BAT 2
#define EN_SKEL 3
#define EN_FROG 4
#define EN_HEDGE 5
#define EN_GHOST 6

typedef struct { uint8_t type; int16_t x, y; int8_t hp; uint8_t state; uint16_t timer; int16_t vx, vy; uint8_t stun; uint8_t flash; } enemy_t;
typedef struct { uint8_t active; uint8_t kind; int16_t x, y, vx, vy; } proj_t;
typedef struct { uint8_t active; uint8_t kind; int16_t x, y; uint16_t timer; } drop_t;
typedef struct { uint8_t spr, dlg, x, y; } npc_t;

extern uint8_t gmode;
extern uint16_t frame;
extern uint8_t joy, joy_prev, joy_pressed;

// jogador (fixed point 4 bits)
extern int16_t px, py;
extern uint8_t facing; // 0 baixo 1 cima 2 esq 3 dir
extern uint8_t hearts, hearts_max; // em meios coracoes
extern uint16_t rupees;
extern uint8_t keys, bombs_n, potions_n;
extern uint8_t owned[7];
extern uint8_t equip;
extern uint8_t power_giro, power_mare, power_vento;
extern uint8_t invuln;
extern uint8_t atk_timer, atk_dir, charge_timer;
extern uint8_t roll_timer, roll_dir, roll_cd;
extern uint8_t last_tap_dir, last_tap_time;
extern uint16_t invis_timer, invis_cd;
extern uint16_t no_damage_timer;
extern uint8_t walk_anim;

// mundo
extern uint8_t cur_room;
extern char room_map[320];
extern char room_name[24];
extern char room_objective[28];
extern uint8_t room_theme, room_boss, room_chest_item;
extern uint8_t room_exits[4];
extern uint8_t chest_open[NUM_ROOMS];
extern uint8_t crack_open[NUM_ROOMS];
extern uint8_t boss_dead[5];
extern uint8_t gate_open;
extern uint8_t checkpoint_room;
extern uint8_t boss_door_unlocked;
extern uint16_t play_frames_lo;
extern uint8_t play_minutes;

extern enemy_t enemies[6];
extern uint8_t num_enemies;
extern npc_t npcs[2];
extern uint8_t num_npcs;
extern proj_t projs[6];
extern drop_t drops[4];

// bumerangue / bomba
extern uint8_t boom_active, boom_return;
extern int16_t boom_x, boom_y, boom_vx, boom_vy;
extern uint8_t bomb_active, bomb_timer;
extern int16_t bomb_x, bomb_y;

// chefe
extern uint8_t boss_active, boss_type;
extern int16_t boss_x, boss_y, boss_vx, boss_vy;
extern int8_t boss_hp, boss_hp_max;
extern uint8_t boss_state;
extern uint16_t boss_timer;
extern uint8_t boss_stun, boss_flash, boss_crystals;
extern uint8_t boss_intro_done;

// dialogo / toast
extern char dlg_buf[220];
extern uint8_t dlg_page, dlg_chars, dlg_after; // dlg_after: 0 nada, 1..4 vitoria chefe, 9 final
extern char toast_buf[40];
extern uint16_t toast_timer;
extern uint8_t hud_dirty;
extern uint8_t title_sel, credits_page;
extern uint8_t save_exists;


extern uint8_t font_map_ram[128];
extern uint8_t bg_pal_ram[64];
// funcoes do banco 0 usadas pelo banco 1
void sfx_beep(uint8_t note);
void sfx_noise(uint8_t len, uint8_t poly);
void set_song(uint8_t id);
void draw_text_win(uint8_t x, uint8_t y, const char *s);
void draw_text_bkg(uint8_t x, uint8_t y, const char *s);
void fill_win(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t tile, uint8_t pal);
void fill_bkg(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t tile, uint8_t pal);
void draw_box_win(uint8_t y, uint8_t h);
const char *item_name(uint8_t it);
void num_str(char *dst, uint16_t v, uint8_t digits);
void draw_hud(void);
void show_toast(const char *s);
uint8_t is_solid(char c);
char map_at_px(int16_t x, int16_t y);
uint8_t feet_blocked(int16_t x, int16_t y);
void redraw_tile(uint8_t tx, uint8_t ty);
void save_game(void);
void start_dialog(uint8_t id, uint8_t after);
int16_t dist2_approx(int16_t dx, int16_t dy);
void hurt_player(uint8_t halves, int16_t from_x, int16_t from_y);
void heal(uint8_t halves);
void spawn_drop(int16_t x, int16_t y);
void spawn_proj(uint8_t kind, int16_t x, int16_t y, int16_t vx, int16_t vy);
void shoot_at_player(uint8_t kind, int16_t x, int16_t y, int16_t speed);
void damage_enemy(uint8_t i, uint8_t dmg, int16_t kx, int16_t ky);
// funcoes BANKED (banco 1)
void spawn_boss(void) BANKED;
void update_boss(void) BANKED;
void apply_sword(uint8_t spin) BANKED;
void update_enemies(void) BANKED;
void update_objects(void) BANKED;
void draw_sprites(void) BANKED;
void draw_title(void) BANKED;
void draw_credits(void) BANKED;
void draw_pause(void) BANKED;
void draw_ending(void) BANKED;
#endif
