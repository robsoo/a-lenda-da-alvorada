#ifndef DATA_H
#define DATA_H
#include <gb/gb.h>
#define NUM_ROOMS 17
#define NUM_DIALOGS 13
typedef struct {
    const char *name;
    const char *objective;
    const char *map;      // 16 linhas de 20 chars
    uint8_t theme;
    uint8_t exits[4];     // N E S W, 255 = nenhum
    uint8_t boss;         // 0 nenhum, 1..4
    uint8_t chest_item;   // 0 nenhum
    uint8_t num_enemies;
    uint8_t enemies[18];  // tipo,x,y x6
    uint8_t num_npcs;
    uint8_t npcs[8];      // sprite,dialogo,x,y x2
} room_t;
extern const room_t rooms[NUM_ROOMS];
extern const char * const dialogs[NUM_DIALOGS];
#endif
