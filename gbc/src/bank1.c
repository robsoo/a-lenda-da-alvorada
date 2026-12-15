#pragma bank 1
#include "game.h"
static uint8_t oam_next;

void spawn_boss(void) BANKED {
    boss_active = 1;
    boss_type = room_boss;
    boss_state = 0; boss_timer = 90; boss_stun = 0; boss_flash = 0; boss_crystals = 0;
    boss_vx = 0; boss_vy = 0;
    boss_x = 64 << 4; boss_y = 24 << 4;
    switch (boss_type) {
        case 1: boss_hp_max = 14; break;
        case 2: boss_hp_max = 16; boss_x = 64 << 4; boss_y = 32 << 4; break;
        case 3: boss_hp_max = 16; break;
        default: boss_hp_max = 22; break;
    }
    boss_hp = boss_hp_max;
    num_enemies = 0;
}

uint8_t boss_vulnerable(void) {
    if (boss_type == 2) return boss_state == 1;      // Naiara na superficie
    if (boss_type == 3) return boss_state == 3;      // Coruja pousada
    if (boss_type == 4) return boss_crystals >= 2;   // Guardiao sem escudo
    return 1;
}

void boss_defeated(void) {
    boss_active = 0;
    boss_dead[boss_type] = 1;
    sfx_beep(24); sfx_noise(20, 0x63);
    heal(hearts_max);
    hud_dirty = 1;
    if (boss_type == 1) { power_giro = 1; start_dialog(4, 0); }
    else if (boss_type == 2) { power_mare = 1; start_dialog(6, 0); }
    else if (boss_type == 3) { power_vento = 1; start_dialog(8, 0); }
    else { start_dialog(10, 9); }
    set_song(0);
    save_game();
}

void damage_boss(uint8_t dmg) {
    if (!boss_active) return;
    if (!boss_vulnerable()) { sfx_beep(32); show_toast("N" "\x89" "O ADIANTA AGORA!"); return; }
    boss_hp -= dmg;
    boss_flash = 8;
    sfx_noise(4, 0x43);
    hud_dirty = 1;
    if (boss_hp <= 0) boss_defeated();
}

void update_boss(void) BANKED {
    int16_t cx, cy, pcx, pcy, dx, dy;
    if (!boss_active) return;
    if (boss_flash) boss_flash--;
    cx = (boss_x >> 4) + 16; cy = (boss_y >> 4) + 16;
    pcx = (px >> 4) + 8; pcy = (py >> 4) + 8;
    dx = pcx - cx; dy = pcy - cy;
    if (boss_stun) { boss_stun--; return; }
    if (boss_timer) boss_timer--;
    switch (boss_type) {
        case 1: // ALDAN: persegue, telegrafa, investe, onda de espada
            if (boss_state == 0) { // persegue
                if (!invis_timer) {
                    if (dx > 4) boss_x += 9; else if (dx < -4) boss_x -= 9;
                    if (dy > 4) boss_y += 9; else if (dy < -4) boss_y -= 9;
                }
                if (boss_timer == 0) {
                    if ((frame & 1) && dist2_approx(dx, dy) > 60) {
                        shoot_at_player(0, cx, cy, 22);
                        boss_timer = boss_hp < 7 ? 55 : 80;
                    } else { boss_state = 1; boss_timer = 35; sfx_beep(18); }
                }
            } else if (boss_state == 1) { // telegrafo
                if (boss_timer == 0) {
                    int16_t m = dist2_approx(dx, dy); if (!m) m = 1;
                    boss_vx = (dx * 52) / m; boss_vy = (dy * 52) / m;
                    boss_state = 2; boss_timer = 26;
                }
            } else if (boss_state == 2) { // investida
                boss_x += boss_vx; boss_y += boss_vy;
                if (boss_timer == 0) { boss_state = 3; boss_timer = 55; }
            } else { // cansado
                if (boss_timer == 0) { boss_state = 0; boss_timer = boss_hp < 7 ? 45 : 70; }
            }
            break;
        case 2: // NAIARA: mergulha, emerge atirando
            if (boss_state == 0) { // submersa se move
                if (boss_timer == 0) {
                    boss_x = ((24 + ((frame * 37) % 96)) << 4);
                    boss_y = ((24 + ((frame * 53) % 40)) << 4);
                    boss_state = 1; boss_timer = boss_hp < 8 ? 150 : 200;
                    sfx_noise(8, 0x73);
                }
            } else { // superficie
                if (boss_timer % 55 == 0 && !invis_timer) shoot_at_player(0, cx, cy, 20);
                if (boss_timer == 0) { boss_state = 0; boss_timer = 70; }
            }
            break;
        case 3: // CORUJA: voa, rasante, pousa vulneravel
            if (boss_state == 0) { // voando em circulo
                boss_x += (dx > 0 ? 12 : -12);
                boss_y += ((frame >> 3) & 1) ? 6 : -6;
                if (boss_y < (16 << 4)) boss_y = 16 << 4;
                if (boss_y > (48 << 4)) boss_y = 48 << 4;
                if (boss_timer == 0) { boss_state = 1; boss_timer = 30; sfx_beep(20); }
            } else if (boss_state == 1) { // telegrafo rasante
                if (boss_timer == 0) {
                    int16_t m = dist2_approx(dx, dy); if (!m) m = 1;
                    boss_vx = (dx * 56) / m; boss_vy = (dy * 56) / m;
                    boss_state = 2; boss_timer = 30;
                }
            } else if (boss_state == 2) { // rasante
                boss_x += boss_vx; boss_y += boss_vy;
                if (boss_timer % 10 == 0) spawn_proj(1, cx << 4, cy << 4, 0, 18);
                if (boss_timer == 0) { boss_state = 3; boss_timer = 170; boss_y = 64 << 4; }
            } else { // pousada
                if (boss_timer == 0) { boss_state = 0; boss_timer = boss_hp < 8 ? 80 : 120; }
            }
            break;
        default: // GUARDIAO
            if (boss_state == 0) {
                if (!invis_timer) {
                    if (dx > 4) boss_x += 8; else if (dx < -4) boss_x -= 8;
                    if (dy > 4) boss_y += 8; else if (dy < -4) boss_y -= 8;
                }
                if (boss_timer == 0) {
                    if (dist2_approx(dx, dy) > 55) {
                        shoot_at_player(0, cx, cy, 24);
                        if (boss_hp < 11) shoot_at_player(0, cx - 10, cy, 24);
                        boss_timer = 65;
                    } else { boss_state = 1; boss_timer = 32; sfx_beep(16); }
                }
            } else if (boss_state == 1) {
                if (boss_timer == 0) {
                    int16_t m = dist2_approx(dx, dy); if (!m) m = 1;
                    boss_vx = (dx * 50) / m; boss_vy = (dy * 50) / m;
                    boss_state = 2; boss_timer = 26;
                }
            } else if (boss_state == 2) {
                boss_x += boss_vx; boss_y += boss_vy;
                if (boss_timer == 0) { boss_state = 3; boss_timer = 60; }
            } else {
                if (boss_timer == 0) { boss_state = 0; boss_timer = 55; }
            }
            break;
    }
    // limites da sala
    if (boss_x < (8 << 4)) boss_x = 8 << 4;
    if (boss_x > (120 << 4)) boss_x = 120 << 4;
    if (boss_y < (8 << 4)) boss_y = 8 << 4;
    if (boss_y > (88 << 4)) boss_y = 88 << 4;
    // contato
    if (pcx > cx - 14 && pcx < cx + 14 && pcy > cy - 14 && pcy < cy + 14) {
        if (!(boss_type == 2 && boss_state == 0) && !(boss_type == 3 && boss_state == 0))
            hurt_player(2, cx, cy);
    }
}

uint8_t sword_hits_point(int16_t ex, int16_t ey, uint8_t spin) {
    int16_t pcx = (px >> 4) + 8, pcy = (py >> 4) + 8;
    int16_t dx = ex - pcx, dy = ey - pcy;
    int16_t adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    if (spin) {
        int16_t r = (hearts >= hearts_max) ? 30 : 25;
        return adx <= r && ady <= r && (adx + ady) <= r + 10;
    }
    // arco generoso: alcance 22, largura 26, inclui sobreposto e diagonais
    switch (atk_dir) {
        case 0: return dy >= -10 && dy <= 24 && adx <= 16;
        case 1: return dy <= 10 && dy >= -24 && adx <= 16;
        case 2: return dx <= 10 && dx >= -24 && ady <= 16;
        default: return dx >= -10 && dx <= 24 && ady <= 16;
    }
}

void apply_sword(uint8_t spin) BANKED {
    uint8_t i, dmg = spin ? 2 : 1;
    int16_t pcx = (px >> 4) + 8, pcy = (py >> 4) + 8;
    for (i = 0; i < num_enemies; i++) {
        enemy_t *e = &enemies[i];
        if (e->hp <= 0) continue;
        if (sword_hits_point((e->x >> 4) + 8, (e->y >> 4) + 8, spin)) {
            int16_t kx = ((e->x >> 4) + 8 > pcx) ? 96 : -96;
            int16_t ky = ((e->y >> 4) + 8 > pcy) ? 64 : -64;
            damage_enemy(i, dmg, kx, ky);
        }
    }
    if (boss_active && sword_hits_point((boss_x >> 4) + 16, (boss_y >> 4) + 16, spin))
        damage_boss(dmg);
    // cristais do guardiao / cristais do cenario
    {
        uint8_t x, y;
        for (y = 0; y < 16; y++) for (x = 0; x < 20; x++) {
            if (room_map[y * 20 + x] == 'C' && sword_hits_point(x * 8 + 4, y * 8 + 4, spin)) {
                if (boss_active && boss_type == 4) {
                    room_map[y * 20 + x] = '.';
                    redraw_tile(x, y);
                    boss_crystals++;
                    sfx_beep(26);
                    if (boss_crystals >= 2) show_toast("O ESCUDO CAIU!");
                    else show_toast("CRISTAL QUEBRADO!");
                }
            }
        }
    }
    // cortar mato alto / flores
    {
        uint8_t x, y;
        for (y = 0; y < 16; y++) for (x = 0; x < 20; x++) {
            char c = room_map[y * 20 + x];
            if ((c == '^' || c == '*') && sword_hits_point(x * 8 + 4, y * 8 + 4, spin)) {
                room_map[y * 20 + x] = '.';
                redraw_tile(x, y);
                if ((frame + x + y) % 3 == 0) spawn_drop(x * 8, y * 8);
            }
        }
    }
}

void enemy_move(enemy_t *e, int16_t vx, int16_t vy, uint8_t fly) {
    int16_t nx = e->x + vx, ny = e->y + vy;
    if (fly) { e->x = nx; e->y = ny; }
    else {
        if (!feet_blocked(nx >> 4, e->y >> 4)) e->x = nx;
        if (!feet_blocked(e->x >> 4, ny >> 4)) e->y = ny;
    }
    if (e->x < (8 << 4)) e->x = 8 << 4;
    if (e->x > (136 << 4)) e->x = 136 << 4;
    if (e->y < (8 << 4)) e->y = 8 << 4;
    if (e->y > (104 << 4)) e->y = 104 << 4;
}

void update_enemies(void) BANKED {
    uint8_t i;
    int16_t pcx = (px >> 4) + 8, pcy = (py >> 4) + 8;
    for (i = 0; i < num_enemies; i++) {
        enemy_t *e = &enemies[i];
        int16_t cx, cy, dx, dy;
        if (e->hp <= 0) continue;
        if (e->flash) e->flash--;
        cx = (e->x >> 4) + 8; cy = (e->y >> 4) + 8;
        dx = pcx - cx; dy = pcy - cy;
        // separacao: nunca ficar dentro da Sofia
        if (dx > -10 && dx < 10 && dy > -10 && dy < 10) {
            e->x += (cx < pcx) ? -32 : 32;
            e->y += (cy < pcy) ? -16 : 16;
            cx = (e->x >> 4) + 8; cy = (e->y >> 4) + 8;
            dx = pcx - cx; dy = pcy - cy;
        }
        if (e->stun) { e->stun--; }
        else if (!invis_timer) {
            if (e->timer) e->timer--;
            switch (e->type) {
                case EN_SLIME: // pula em direcao
                    if (e->state == 0 && e->timer == 0) {
                        int16_t m = dist2_approx(dx, dy); if (!m) m = 1;
                        e->vx = (dx * 26) / m; e->vy = (dy * 26) / m;
                        e->state = 1; e->timer = 16;
                    } else if (e->state == 1) {
                        enemy_move(e, e->vx, e->vy, 0);
                        if (e->timer == 0) { e->state = 0; e->timer = 34; }
                    }
                    break;
                case EN_SPIDER: // espreita, para, bote
                    if (e->state == 0) {
                        if (dx > 6) enemy_move(e, 7, 0, 0); else if (dx < -6) enemy_move(e, -7, 0, 0);
                        if (dy > 6) enemy_move(e, 0, 7, 0); else if (dy < -6) enemy_move(e, 0, -7, 0);
                        if (e->timer == 0 && dist2_approx(dx, dy) < 70) { e->state = 1; e->timer = 28; }
                    } else if (e->state == 1) {
                        if (e->timer == 0) {
                            int16_t m = dist2_approx(dx, dy); if (!m) m = 1;
                            e->vx = (dx * 44) / m; e->vy = (dy * 44) / m;
                            e->state = 2; e->timer = 14;
                        }
                    } else {
                        enemy_move(e, e->vx, e->vy, 0);
                        if (e->timer == 0) { e->state = 0; e->timer = 50; }
                    }
                    break;
                case EN_BAT: {
                    int16_t vx = dx > 0 ? 11 : -11;
                    int16_t vy = ((frame >> 3) + i) & 1 ? 9 : -9;
                    if (dy > 24) vy = 11; else if (dy < -24) vy = -11;
                    enemy_move(e, vx, vy, 1);
                    break;
                }
                case EN_SKEL: // mantem distancia e atira
                    if (dist2_approx(dx, dy) < 48) {
                        enemy_move(e, dx > 0 ? -8 : 8, dy > 0 ? -8 : 8, 0);
                    } else if (dist2_approx(dx, dy) > 84) {
                        enemy_move(e, dx > 0 ? 8 : -8, dy > 0 ? 8 : -8, 0);
                    }
                    if (e->timer == 0) { shoot_at_player(0, cx, cy, 20); e->timer = 110; }
                    break;
                case EN_FROG:
                    if (e->state == 0 && e->timer == 0) {
                        int16_t m = dist2_approx(dx, dy); if (!m) m = 1;
                        e->vx = (dx * 34) / m; e->vy = (dy * 34) / m;
                        e->state = 1; e->timer = 13;
                    } else if (e->state == 1) {
                        enemy_move(e, e->vx, e->vy, 0);
                        if (e->timer == 0) { e->state = 0; e->timer = 44; }
                    }
                    break;
                case EN_HEDGE: // anda, enrola e rola
                    if (e->state == 0) {
                        if (dx > 4) enemy_move(e, 8, 0, 0); else if (dx < -4) enemy_move(e, -8, 0, 0);
                        if (dy > 4) enemy_move(e, 0, 8, 0); else if (dy < -4) enemy_move(e, 0, -8, 0);
                        if (e->timer == 0 && dist2_approx(dx, dy) < 80) {
                            int16_t m = dist2_approx(dx, dy); if (!m) m = 1;
                            e->vx = (dx * 40) / m; e->vy = (dy * 40) / m;
                            e->state = 2; e->timer = 34; sfx_beep(22);
                        }
                    } else {
                        enemy_move(e, e->vx, e->vy, 0);
                        if (e->timer == 0) { e->state = 0; e->timer = 70; }
                    }
                    break;
                default: // GHOST: some e reaparece perto
                    if (e->state == 0) {
                        enemy_move(e, dx > 0 ? 9 : -9, dy > 0 ? 9 : -9, 1);
                        if (e->timer == 0) { e->state = 2; e->timer = 50; }
                    } else if (e->state == 2) {
                        if (e->timer == 0) {
                            e->x = ((pcx + ((frame & 1) ? 36 : -36)) << 4);
                            e->y = ((pcy + ((frame & 2) ? 24 : -24)) << 4);
                            if (e->x < (8 << 4)) e->x = 8 << 4;
                            if (e->x > (136 << 4)) e->x = 136 << 4;
                            if (e->y < (8 << 4)) e->y = 8 << 4;
                            if (e->y > (104 << 4)) e->y = 104 << 4;
                            e->state = 0; e->timer = 130;
                        }
                    }
                    break;
            }
            // evitar cantos: empurra p/ area aberta
            if ((e->x >> 4) < 20) e->x += 4;
            if ((e->x >> 4) > 124) e->x -= 4;
            if ((e->y >> 4) < 20) e->y += 4;
            if ((e->y >> 4) > 92) e->y -= 4;
        }
        // contato
        cx = (e->x >> 4) + 8; cy = (e->y >> 4) + 8;
        if (pcx > cx - 11 && pcx < cx + 11 && pcy > cy - 11 && pcy < cy + 11) {
            if (!(e->type == EN_GHOST && e->state == 2))
                hurt_player(1, cx, cy);
        }
    }
}

void update_objects(void) BANKED {
    uint8_t i;
    int16_t pcx = (px >> 4) + 8, pcy = (py >> 4) + 8;
    for (i = 0; i < 6; i++) {
        proj_t *p = &projs[i];
        if (!p->active) continue;
        p->x += p->vx; p->y += p->vy;
        if ((p->x >> 4) < 4 || (p->x >> 4) > 152 || (p->y >> 4) < 4 || (p->y >> 4) > 120) { p->active = 0; continue; }
        if (dist2_approx(pcx - ((p->x >> 4) + 4), pcy - ((p->y >> 4) + 4)) < 12) {
            p->active = 0;
            hurt_player(1, (p->x >> 4), (p->y >> 4));
        }
    }
    for (i = 0; i < 4; i++) {
        drop_t *d = &drops[i];
        if (!d->active) continue;
        if (d->timer && --d->timer == 0) { d->active = 0; continue; }
        if (dist2_approx(pcx - (d->x + 4), pcy - (d->y + 4)) < 14) {
            d->active = 0;
            if (d->kind == 0) { rupees += 5; sfx_beep(29); }
            else { heal(2); sfx_beep(26); }
            hud_dirty = 1;
        }
    }
    if (boom_active) {
        int16_t bx = boom_x >> 4, by = boom_y >> 4;
        if (!boom_return) {
            boom_x += boom_vx; boom_y += boom_vy;
            if (bx < 8 || bx > 144 || by < 8 || by > 104) boom_return = 1;
            if (is_solid(map_at_px(bx + 8, by + 8)) && map_at_px(bx + 8, by + 8) != 'C') boom_return = 1;
        } else {
            int16_t dx = (px >> 4) - bx, dy = (py >> 4) - by;
            int16_t m = dist2_approx(dx, dy);
            if (m < 10) boom_active = 0;
            else { boom_x += (dx * 44) / m; boom_y += (dy * 44) / m; }
        }
        bx = boom_x >> 4; by = boom_y >> 4;
        for (i = 0; i < num_enemies; i++) {
            enemy_t *e = &enemies[i];
            if (e->hp <= 0) continue;
            if (dist2_approx((bx + 8) - ((e->x >> 4) + 8), (by + 8) - ((e->y >> 4) + 8)) < 15) {
                e->stun = 150; e->flash = 8;
                if (e->type == EN_HEDGE) e->state = 0;
                boom_return = 1;
                sfx_beep(27);
            }
        }
        if (boss_active && dist2_approx((bx + 8) - ((boss_x >> 4) + 16), (by + 8) - ((boss_y >> 4) + 16)) < 22) {
            if (boss_type == 1) { boss_stun = 130; show_toast("ALDAN ATORDOADO!"); }
            else if (boss_type == 3 && boss_state != 3) { boss_state = 3; boss_timer = 150; boss_y = 64 << 4; show_toast("A CORUJA CAIU!"); }
            boom_return = 1;
        }
        // cristal do guardiao com bumerangue
        {
            uint8_t x, y;
            for (y = 0; y < 16; y++) for (x = 0; x < 20; x++) {
                if (room_map[y * 20 + x] == 'C' && dist2_approx((bx + 8) - (x * 8 + 4), (by + 8) - (y * 8 + 4)) < 13) {
                    if (boss_active && boss_type == 4) {
                        room_map[y * 20 + x] = '.'; redraw_tile(x, y);
                        boss_crystals++; sfx_beep(26);
                        show_toast(boss_crystals >= 2 ? "O ESCUDO CAIU!" : "CRISTAL QUEBRADO!");
                    }
                    boom_return = 1;
                }
            }
        }
        // recolher drops
        for (i = 0; i < 4; i++) {
            if (drops[i].active && dist2_approx((bx + 8) - (drops[i].x + 4), (by + 8) - (drops[i].y + 4)) < 13) {
                drops[i].x = px >> 4; drops[i].y = py >> 4;
            }
        }
    }
    if (bomb_active) {
        if (--bomb_timer == 0) {
            uint8_t x, y;
            int16_t bx = (bomb_x >> 4) + 8, by = (bomb_y >> 4) + 8;
            bomb_active = 0;
            sfx_noise(24, 0x63);
            for (i = 0; i < num_enemies; i++) {
                enemy_t *e = &enemies[i];
                if (e->hp > 0 && dist2_approx(bx - ((e->x >> 4) + 8), by - ((e->y >> 4) + 8)) < 34)
                    damage_enemy(i, 3, 0, 0);
            }
            if (boss_active && dist2_approx(bx - ((boss_x >> 4) + 16), by - ((boss_y >> 4) + 16)) < 40)
                damage_boss(2);
            for (y = 0; y < 16; y++) for (x = 0; x < 20; x++) {
                if (room_map[y * 20 + x] == 'X' && dist2_approx(bx - (x * 8 + 4), by - (y * 8 + 4)) < 30) {
                    room_map[y * 20 + x] = '.';
                    redraw_tile(x, y);
                    crack_open[cur_room] = 1;
                    show_toast("A PAREDE RACHOU... ABRIU!");
                    save_game();
                }
            }
            if (dist2_approx(bx - pcx, by - pcy) < 22) hurt_player(1, bx, by);
        }
    }
}

void draw_16(int16_t x, int16_t y, uint8_t frame_tiles, uint8_t pal, uint8_t flip) {
    // x,y em pixels da sala; tela = +16 HUD
    if (oam_next > 37) return;
    set_sprite_tile(oam_next, frame_tiles + (flip ? 2 : 0));
    set_sprite_prop(oam_next, pal | (flip ? S_FLIPX : 0));
    move_sprite(oam_next, x + 8, y + 32);
    oam_next++;
    set_sprite_tile(oam_next, frame_tiles + (flip ? 0 : 2));
    set_sprite_prop(oam_next, pal | (flip ? S_FLIPX : 0));
    move_sprite(oam_next, x + 16, y + 32);
    oam_next++;
}

void draw_32(int16_t x, int16_t y, uint8_t base, uint8_t pal) {
    uint8_t col, row;
    for (row = 0; row < 2; row++) {
        for (col = 0; col < 4; col++) {
            if (oam_next > 39) return;
            set_sprite_tile(oam_next, base + col * 4 + row * 2);
            set_sprite_prop(oam_next, pal);
            move_sprite(oam_next, x + 8 + col * 8, y + 32 + row * 16);
            oam_next++;
        }
    }
}

void hide_sprites_from(uint8_t from) {
    uint8_t i;
    for (i = from; i < 40; i++) move_sprite(i, 0, 0);
}

void draw_sprites(void) BANKED {
    uint8_t i;
    oam_next = 0;
    if (gmode == MODE_TITLE || gmode == MODE_CREDITS) {
        draw_16(72, 58, SPR_SOFIA_D0, SPR_SOFIA_D0_PAL, 0);
        hide_sprites_from(oam_next);
        return;
    }
    if (gmode == MODE_OVER || gmode == MODE_END) { hide_sprites_from(0); return; }
    // NPCs
    for (i = 0; i < num_npcs; i++) {
        uint8_t fr = npcs[i].spr == 0 ? SPR_LINA : npcs[i].spr == 1 ? SPR_TOMAS : SPR_RUI;
        uint8_t pal = npcs[i].spr == 0 ? SPR_LINA_PAL : npcs[i].spr == 1 ? SPR_TOMAS_PAL : SPR_RUI_PAL;
        draw_16(npcs[i].x * 8, npcs[i].y * 8 + (((frame >> 4) + i) & 1), fr, pal, 0);
    }
    // inimigos
    for (i = 0; i < num_enemies; i++) {
        enemy_t *e = &enemies[i];
        uint8_t fr, pal;
        if (e->hp <= 0) continue;
        if (e->type == EN_GHOST && e->state == 2) continue;
        switch (e->type) {
            case EN_SLIME: fr = e->state ? SPR_SLIME1 : SPR_SLIME0; pal = SPR_SLIME0_PAL; break;
            case EN_SPIDER: fr = ((frame >> 3) & 1) ? SPR_SPIDER1 : SPR_SPIDER0; pal = SPR_SPIDER0_PAL; break;
            case EN_BAT: fr = ((frame >> 2) & 1) ? SPR_BAT1 : SPR_BAT0; pal = SPR_BAT0_PAL; break;
            case EN_SKEL: fr = ((frame >> 4) & 1) ? SPR_SKEL1 : SPR_SKEL0; pal = SPR_SKEL0_PAL; break;
            case EN_FROG: fr = SPR_FROG; pal = SPR_FROG_PAL; break;
            case EN_HEDGE: fr = SPR_HEDGE; pal = SPR_HEDGE_PAL; break;
            default: fr = SPR_GHOST; pal = SPR_GHOST_PAL; break;
        }
        if (e->flash && (frame & 1)) pal = 7;
        if (e->stun && ((frame >> 2) & 1)) pal = 4;
        draw_16(e->x >> 4, e->y >> 4, fr, pal, 0);
    }
    // chefe
    if (boss_active && !(boss_type == 2 && boss_state == 0)) {
        uint8_t base, pal;
        switch (boss_type) {
            case 1: base = BOSS_SPR_ALDAN; pal = BOSS_SPR_ALDAN_PAL; break;
            case 2: base = BOSS_SPR_NAIARA; pal = 1; break;
            case 3: base = BOSS_SPR_CORUJA; pal = 7; break;
            default: base = BOSS_SPR_GUARDIAO; pal = BOSS_SPR_GUARDIAO_PAL; break;
        }
        if (boss_flash && (frame & 1)) pal = 7;
        if (boss_state == 1 && ((frame >> 2) & 1)) pal = 7; // telegrafo
        draw_32(boss_x >> 4, boss_y >> 4, base, pal);
    }
    // drops
    for (i = 0; i < 4; i++) {
        if (!drops[i].active) continue;
        draw_16(drops[i].x, drops[i].y + ((frame >> 3) & 1),
                drops[i].kind ? SPR_ITEM_HEART : SPR_ORB,
                drops[i].kind ? SPR_ITEM_HEART_PAL : 1, 0);
    }
    // projeteis
    for (i = 0; i < 6; i++) {
        if (!projs[i].active) continue;
        draw_16(projs[i].x >> 4, projs[i].y >> 4,
                projs[i].kind ? SPR_FEATHER : SPR_ORB,
                projs[i].kind ? SPR_FEATHER_PAL : SPR_ORB_PAL, 0);
    }
    if (boom_active)
        draw_16(boom_x >> 4, boom_y >> 4, SPR_ITEM_BOOM, SPR_ITEM_BOOM_PAL, (frame >> 1) & 1);
    if (bomb_active && ((frame >> 2) & 1))
        draw_16(bomb_x >> 4, bomb_y >> 4, SPR_ITEM_BOMB, SPR_ITEM_BOMB_PAL, 0);
    // Sofia
    if (!(invuln && (frame & 2))) {
        uint8_t fr, flip = 0, pal = SPR_SOFIA_D0_PAL;
        uint8_t step = (walk_anim >> 3) & 1;
        if (facing == 0) fr = step ? SPR_SOFIA_D1 : SPR_SOFIA_D0;
        else if (facing == 1) fr = step ? SPR_SOFIA_U1 : SPR_SOFIA_U0;
        else { fr = step ? SPR_SOFIA_S1 : SPR_SOFIA_S0; flip = (facing == 2); }
        if (invis_timer) pal = 3;
        draw_16(px >> 4, py >> 4, fr, pal, flip);
        // espada
        if (atk_timer > 4) {
            int16_t sx = px >> 4, sy = py >> 4;
            uint8_t sfr = SPR_SLASH_R, sflip = 0;
            if (atk_dir == 3) { sx += 12; }
            else if (atk_dir == 2) { sx -= 12; sflip = 1; }
            else if (atk_dir == 0) { sy += 12; sfr = SPR_SLASH_D; }
            else { sy -= 12; sfr = SPR_SLASH_D; }
            draw_16(sx, sy, sfr, SPR_SLASH_R_PAL, sflip);
        }
        if (charge_timer >= 45 && ((frame >> 1) & 1))
            draw_16((px >> 4), (py >> 4) - 14, SPR_ORB, 4, 0);
    }
    hide_sprites_from(oam_next);
}

void draw_title(void) BANKED {
    uint8_t x, y;
    fill_bkg(0, 0, 20, 18, TILE_UI_BG, 7);
    for (y = 0; y < 10; y++) for (x = 0; x < 20; x++) {
        if (((x * 7 + y * 13) % 11) == 0) {
            uint8_t t = TILE_STAR;
            VBK_REG = 0; set_bkg_tiles(x, y, 1, 1, &t);
        }
    }
    { uint8_t t = TILE_MOON; set_bkg_tiles(17, 1, 1, 1, &t); }
    { uint8_t t = TILE_SUN_T; VBK_REG = 0; set_bkg_tiles(1, 8, 1, 1, &t);
      VBK_REG = 1; t = 5; set_bkg_tiles(1, 8, 1, 1, &t); VBK_REG = 0; }
    fill_bkg(0, 11, 20, 1, TILE_TREE, 0);
    fill_bkg(0, 12, 20, 1, TILE_GRASS, 0);
    fill_bkg(0, 13, 20, 5, TILE_UI_BG, 7);
    draw_text_bkg(3, 2, "A LENDA DA");
    draw_text_bkg(4, 4, "ALVORADA");
    draw_text_bkg(5, 6, "GAME BOY COLOR");
    if (save_exists) draw_text_bkg(6, 13, "CONTINUAR");
    draw_text_bkg(6, 14, "NOVO JOGO");
    draw_text_bkg(6, 15, "CREDITOS");
    draw_text_bkg(5, 13 + title_sel, ">");
    draw_text_bkg(2, 17, "CRIADO POR ROBSON");
    WY_REG = 144;
}

void draw_credits(void) BANKED {
    fill_bkg(0, 0, 20, 18, TILE_UI_BG, 7);
    draw_text_bkg(6, 1, "CREDITOS");
    if (credits_page == 0) {
        draw_text_bkg(1, 4, "CRIADO POR:");
        draw_text_bkg(1, 5, "ROBSON VIEIRA");
        draw_text_bkg(1, 6, "NASCIMENTO");
        draw_text_bkg(1, 8, "FA DA FRANQUIA");
        draw_text_bkg(1, 9, "DE AVENTURA QUE");
        draw_text_bkg(1, 10, "INSPIROU ESTE JOGO.");
    } else if (credits_page == 1) {
        draw_text_bkg(1, 4, "DESENVOLVIMENTO E");
        draw_text_bkg(1, 5, "PIXEL ART: MUSE,");
        draw_text_bkg(1, 6, "PARCEIRO DE CRIACAO.");
        draw_text_bkg(1, 8, "MENCAO HONROSA:");
        draw_text_bkg(1, 9, "GEMINI, QUE CRIOU");
        draw_text_bkg(1, 10, "A PRIMEIRA VERSAO.");
    } else {
        draw_text_bkg(1, 4, "A SOFIA E O CHAPEU");
        draw_text_bkg(1, 5, "DO AV" "\x88" " NASCERAM DOS");
        draw_text_bkg(1, 6, "TESTES DO ROBSON.");
        draw_text_bkg(1, 8, "OBRIGADO POR JOGAR!");
    }
    draw_text_bkg(1, 16, "QUALQUER BOTAO: MAIS");
    WY_REG = 144;
}

void draw_pause(void) BANKED {
    uint8_t i;
    static const uint8_t items[4] = {ITEM_BOOM, ITEM_BOMB, ITEM_POTION, ITEM_CLOAK};
    SHOW_WIN; WY_REG = 16;
    fill_win(0, 0, 20, 2, TILE_UI_BG, 7);
    draw_box_win(2, 16);
    draw_text_win(7, 3, "PAUSADO");
    draw_text_win(1, 5, room_name);
    draw_text_win(1, 6, room_objective);
    draw_text_win(1, 8, "ITENS:");
    for (i = 0; i < 4; i++) {
        char buf[20];
        strcpy(buf, equip == items[i] ? "> " : "  ");
        strcat(buf, owned[items[i]] ? item_name(items[i]) : "?????");
        draw_text_win(2, 9 + i, buf);
    }
    draw_text_win(1, 13, power_giro ? "GIRO DA AURORA: SIM" : "GIRO DA AURORA: ---");
    draw_text_win(1, 14, power_mare ? "MARE SERENA: SIM" : "MARE SERENA: ---");
    draw_text_win(1, 15, power_vento ? "VENTO CALMO: SIM" : "VENTO CALMO: ---");
    draw_text_win(1, 16, "A: SALVAR  START: VOLTAR");
}

void draw_ending(void) BANKED {
    char buf[8];
    fill_bkg(0, 0, 20, 18, TILE_UI_BG, 7);
    fill_bkg(0, 12, 20, 1, TILE_GRASS, 0);
    fill_bkg(0, 13, 20, 5, TILE_UI_BG, 7);
    { uint8_t t = TILE_SUN_T; VBK_REG = 0; set_bkg_tiles(9, 3, 1, 1, &t);
      VBK_REG = 1; t = 5; set_bkg_tiles(9, 3, 1, 1, &t); VBK_REG = 0; }
    draw_text_bkg(4, 5, "A ALVORADA");
    draw_text_bkg(6, 6, "VOLTOU!");
    draw_text_bkg(2, 9, "SOFIA SALVOU O DIA");
    draw_text_bkg(2, 10, "COM O CHAPEU DO");
    num_str(buf, rupees, 3);
    draw_text_bkg(2, 12, "RUPIAS:"); draw_text_bkg(10, 12, buf);
    num_str(buf, play_minutes, 3);
    draw_text_bkg(2, 13, "MINUTOS:"); draw_text_bkg(11, 13, buf);
    draw_text_bkg(2, 16, "START: TITULO");
    WY_REG = 144;
}
