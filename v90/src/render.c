/*
 * A Lenda da Alvorada - render.c (toda a pixel art do app nativo V90)
 *
 * Framebuffer logico fb[160x120] (0xRRGGBB), ampliado x2 pela plataforma.
 * Convencoes de coordenadas (contrato com logic.c):
 *  - entidades (heroi, inimigos, chefe, projeteis, pickups, blocos,
 *    particulas) usam x,y = CENTRO em pixels da area de jogo
 *    absolutas (sala em y=16..115, HUD de 16px acima).
 *  - boss.telegraph_x/y: pixels da area de jogo (valores pequenos
 *    <16x<10 sao tratados como coordenadas de tile, por seguranca).
 * Sem SDL, sem alocacao dinamica, deterministico (hash por posicao).
 * So depende de tr(), dialog_get(), ROOMS e flag_get() dos outros modulos.
 */
#include "game.h"

/* ================================================================== cores */
#define C(r,g,b) (((unsigned int)(r) << 16) | ((unsigned int)(g) << 8) | (unsigned int)(b))
/* paleta alinhada a web (hexes do index.html: #ffcf3f #e81f4e #7ed6ff
 * #1d2b53 #ffccaa #14101c ...), saturada estilo GBC/16-bit */
#define COL_BLACK   C(5,7,15)
#define COL_SHADOW  C(20,16,28)
#define COL_WHITE   C(255,255,255)
#define COL_TEXT    C(255,255,255)   /* web: #ffffff */
#define COL_MENU    C(194,195,199)   /* web: #c2c3c7 (menu nao sel.) */
#define COL_DIM     C(131,118,156)   /* web: #83769c */
#define COL_GOLD    C(255,207,63)
#define COL_GOLD_D  C(201,147,10)
#define COL_GOLD_L  C(255,236,39)
#define COL_RED     C(232,31,78)
#define COL_RED_D   C(126,37,83)
#define COL_CYAN    C(126,214,255)
#define COL_PANEL   C(5,8,24)        /* web: rgba(5,8,24) painel */
#define COL_PANEL2  C(44,58,117)     /* web: #2c3a75 faixa/interno */
#define COL_PANEL_E C(201,147,10)    /* web: #c9930a moldura dourada */
#define COL_PANEL_I C(44,58,117)     /* web: #2c3a75 moldura interna */
#define COL_NAVY    C(29,43,83)      /* web: #1d2b53 etiqueta dialogo */
#define COL_SKIN    C(255,204,170) /* NPCs/chefes: nao mexer */
/* Sofia: pele parda meio clara (moreno claro), so da heroina */
#define COL_HERO_SKIN   C(198,142,94)
#define COL_HERO_SKIN_L C(222,171,122)
#define COL_HERO_SKIN_D C(165,108,64)
#define COL_INVIS       C(150,130,255) /* capa da invisibilidade */
#define COL_INVIS_D     C(91,42,138)
#define COL_OUTLINE C(20,16,28)
#define COL_OUT_SOFT C(61,43,43) /* contorno suave estilo Minish */

static void px(int x, int y, unsigned int c) {
    if ((unsigned)x < LW && (unsigned)y < LH) fb[y * LW + x] = c;
}
static unsigned int getpx(int x, int y) {
    if ((unsigned)x < LW && (unsigned)y < LH) return fb[y * LW + x];
    return 0;
}
static void rect(int x, int y, int w, int h, unsigned int c) {
    int i, j;
    for (j = 0; j < h; j++) for (i = 0; i < w; i++) px(x + i, y + j, c);
}
static void frame_rect(int x, int y, int w, int h, unsigned int c) {
    rect(x, y, w, 1, c); rect(x, y + h - 1, w, 1, c);
    rect(x, y, 1, h, c); rect(x + w - 1, y, 1, h, c);
}
static unsigned int mix(unsigned int a, unsigned int b, int t, int n) {
    int r, g, bl;
    if (n <= 0) return b;
    if (t < 0) t = 0;
    if (t > n) t = n;
    r  = (int)((a >> 16) & 255) + ((int)((b >> 16) & 255) - (int)((a >> 16) & 255)) * t / n;
    g  = (int)((a >> 8) & 255)  + ((int)((b >> 8) & 255)  - (int)((a >> 8) & 255))  * t / n;
    bl = (int)(a & 255)         + ((int)(b & 255)         - (int)(a & 255))         * t / n;
    return C(r, g, bl);
}
static unsigned int shade(unsigned int c, int num, int den) { /* escurece */
    return mix(c, COL_BLACK, den - num, den);
}
static unsigned int tint(unsigned int c, int num, int den) {  /* clareia */
    return mix(c, COL_WHITE, num, den);
}
/* escurece um retangulo ja desenhado (dim de paineis, fade, caverna) */
static void dim_rect(int x, int y, int w, int h, int t, int n) {
    int i, j;
    for (j = 0; j < h; j++) for (i = 0; i < w; i++) {
        int X = x + i, Y = y + j;
        if ((unsigned)X < LW && (unsigned)Y < LH)
            fb[Y * LW + X] = mix(fb[Y * LW + X], COL_BLACK, t, n);
    }
}
static void line(int x0, int y0, int x1, int y1, unsigned int c) {
    int dx = abs(x1 - x0), dy = -abs(y1 - y0);
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;
    for (;;) {
        int e2;
        px(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}
static void disc(int cx, int cy, int r, unsigned int c) {
    int x, y;
    for (y = -r; y <= r; y++) for (x = -r; x <= r; x++)
        if (x * x + y * y <= r * r + r / 2) px(cx + x, cy + y, c);
}
static void ellipse(int cx, int cy, int rx, int ry, unsigned int c) {
    int x, y;
    if (rx < 1) rx = 1;
    if (ry < 1) ry = 1;
    for (y = -ry; y <= ry; y++) for (x = -rx; x <= rx; x++)
        if (x * x * ry * ry + y * y * rx * rx <= rx * rx * ry * ry)
            px(cx + x, cy + y, c);
}
static void ring(int cx, int cy, int r, unsigned int c) {
    int x, y;
    for (y = -r - 1; y <= r + 1; y++) for (x = -r - 1; x <= r + 1; x++) {
        int d = x * x + y * y;
        if (d <= (r + 1) * (r + 1) && d > (r - 1) * (r - 1)) px(cx + x, cy + y, c);
    }
}
/* hash deterministico p/ variacao de tiles (sem estado global) */
static unsigned int hash2(int x, int y, int salt) {
    unsigned int h = (unsigned int)x * 374761393u + (unsigned int)y * 668265263u
                   + (unsigned int)salt * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (h ^ (h >> 16)) & 0x7FFFFFFFu;
}
static int irnd(int x, int y, int salt, int n) { return (int)(hash2(x, y, salt) % (unsigned)n); }

/* painel estilo web: fundo azul-marinho quase preto, moldura
 * dourada #c9930a, moldura interna #2c3a75, cantos arredondados
 * com losango dourado #ffcf3f e estrelinhas discretas no fundo */
static void panel(int x, int y, int w, int h) {
    int i;
    rect(x + 1, y, w - 2, h, COL_PANEL);
    rect(x, y + 1, w, h - 2, COL_PANEL);
    for (i = 0; i < w * h / 170 && i < 42; i++)
        px(x + 3 + irnd(i, x, 139, w - 6), y + 3 + irnd(i, y, 149, h - 6),
           C(52,62,104)); /* estrela rgba(120,135,190) */
    frame_rect(x, y, w, h, COL_PANEL_E);
    if (w > 12 && h > 15) frame_rect(x + 2, y + 2, w - 4, h - 4, COL_PANEL_I);
    /* losangos dourados nos cantos (web) */
    px(x, y, COL_GOLD); px(x + w - 1, y, COL_GOLD);
    px(x, y + h - 1, COL_GOLD); px(x + w - 1, y + h - 1, COL_GOLD);
    px(x + 1, y, COL_GOLD); px(x, y + 1, COL_GOLD);
    px(x + w - 2, y, COL_GOLD); px(x + w - 1, y + 1, COL_GOLD);
    px(x + 1, y + h - 1, COL_GOLD); px(x, y + h - 2, COL_GOLD);
    px(x + w - 2, y + h - 1, COL_GOLD); px(x + w - 1, y + h - 2, COL_GOLD);
}
/* faixinha (toast/item): caixa marinho, moldura dourada simples,
 * pontinhos dourados internos nos cantos, como draw_chest_reward web */
static void banner_panel(int x, int y, int w, int h) {
    rect(x + 1, y, w - 2, h, COL_PANEL);
    rect(x, y + 1, w, h - 2, COL_PANEL);
    frame_rect(x, y, w, h, COL_PANEL_E);
    px(x, y, COL_PANEL); px(x + w - 1, y, COL_PANEL);
    px(x, y + h - 1, COL_PANEL); px(x + w - 1, y + h - 1, COL_PANEL);
    px(x + 2, y + 2, COL_GOLD); px(x + w - 3, y + 2, COL_GOLD);
    px(x + 2, y + h - 3, COL_GOLD); px(x + w - 3, y + h - 3, COL_GOLD);
}
/* faixa de selecao web: fundo #2c3a75, contorno #ffec27, barra
 * dourada de 2px a esquerda */
static void sel_band(int x, int y, int w, int h) {
    rect(x, y, w, h, COL_PANEL2);
    frame_rect(x, y, w, h, COL_GOLD_L);
    rect(x, y, 2, h, COL_GOLD);
}

/* ================================================================== fonte */
/* 5x8, bit4 = esquerda. Linha 0 guarda o acento das maiusculas;
 * minusculas de verdade: altura-x nas linhas 3..7, ascendentes 1..7,
 * descendentes ocupam a linha 7. Acento de minuscula vai na linha 2. */
static const unsigned char FONT_UP[26][8] = {
 {0,0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, /*A*/
 {0,0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}, /*B*/
 {0,0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, /*C*/
 {0,0x1C,0x12,0x11,0x11,0x11,0x12,0x1C}, /*D*/
 {0,0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, /*E*/
 {0,0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}, /*F*/
 {0,0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, /*G*/
 {0,0x11,0x11,0x11,0x1F,0x11,0x11,0x11}, /*H*/
 {0,0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, /*I*/
 {0,0x07,0x02,0x02,0x02,0x12,0x12,0x0C}, /*J*/
 {0,0x11,0x12,0x14,0x18,0x14,0x12,0x11}, /*K*/
 {0,0x10,0x10,0x10,0x10,0x10,0x10,0x1F}, /*L*/
 {0,0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, /*M*/
 {0,0x11,0x19,0x15,0x13,0x11,0x11,0x11}, /*N*/
 {0,0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, /*O*/
 {0,0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}, /*P*/
 {0,0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, /*Q*/
 {0,0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}, /*R*/
 {0,0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, /*S*/
 {0,0x1F,0x04,0x04,0x04,0x04,0x04,0x04}, /*T*/
 {0,0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, /*U*/
 {0,0x11,0x11,0x11,0x11,0x11,0x0A,0x04}, /*V*/
 {0,0x11,0x11,0x11,0x15,0x15,0x1B,0x11}, /*W*/
 {0,0x11,0x0A,0x04,0x04,0x04,0x0A,0x11}, /*X*/
 {0,0x11,0x0A,0x04,0x04,0x04,0x04,0x04}, /*Y*/
 {0,0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}, /*Z*/
};
static const unsigned char FONT_LO[26][8] = {
 {0,0,0,0x0E,0x01,0x0F,0x11,0x0F},       /*a*/
 {0,0x10,0x10,0x1E,0x11,0x11,0x11,0x1E}, /*b*/
 {0,0,0,0x0E,0x11,0x10,0x11,0x0E},       /*c*/
 {0,0x01,0x01,0x0F,0x11,0x11,0x11,0x0F}, /*d*/
 {0,0,0,0x0E,0x11,0x1F,0x10,0x0E},       /*e*/
 {0,0x06,0x08,0x1E,0x08,0x08,0x08,0x08}, /*f*/
 {0,0,0,0x0F,0x11,0x11,0x0F,0x0E},       /*g*/
 {0,0x10,0x10,0x1E,0x11,0x11,0x11,0x11}, /*h*/
 {0,0x04,0,0x0C,0x04,0x04,0x04,0x0E},    /*i*/
 {0,0x02,0,0x06,0x02,0x02,0x12,0x0C},    /*j*/
 {0,0x10,0x10,0x12,0x14,0x18,0x14,0x12}, /*k*/
 {0,0x0C,0x04,0x04,0x04,0x04,0x04,0x0E}, /*l*/
 {0,0,0,0x1A,0x15,0x15,0x11,0x11},       /*m*/
 {0,0,0,0x1E,0x11,0x11,0x11,0x11},       /*n*/
 {0,0,0,0x0E,0x11,0x11,0x11,0x0E},       /*o*/
 {0,0,0,0x1E,0x11,0x11,0x1E,0x10},       /*p*/
 {0,0,0,0x0F,0x11,0x11,0x0F,0x01},       /*q*/
 {0,0,0,0x16,0x19,0x10,0x10,0x10},       /*r*/
 {0,0,0,0x0F,0x10,0x0E,0x01,0x1E},       /*s*/
 {0,0x08,0x08,0x1E,0x08,0x08,0x09,0x06}, /*t*/
 {0,0,0,0x11,0x11,0x11,0x13,0x0D},       /*u*/
 {0,0,0,0x11,0x11,0x11,0x0A,0x04},       /*v*/
 {0,0,0,0x11,0x11,0x15,0x15,0x0A},       /*w*/
 {0,0,0,0x11,0x0A,0x04,0x0A,0x11},       /*x*/
 {0,0,0,0x11,0x11,0x0F,0x01,0x0E},       /*y*/
 {0,0,0,0x1F,0x02,0x04,0x08,0x1F},       /*z*/
};
static const unsigned char FONT_DIG[10][8] = {
 {0,0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, /*0*/
 {0,0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}, /*1*/
 {0,0x0E,0x11,0x01,0x06,0x08,0x10,0x1F}, /*2*/
 {0,0x1F,0x02,0x04,0x02,0x01,0x11,0x0E}, /*3*/
 {0,0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, /*4*/
 {0,0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}, /*5*/
 {0,0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, /*6*/
 {0,0x1F,0x01,0x02,0x04,0x08,0x08,0x08}, /*7*/
 {0,0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, /*8*/
 {0,0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}, /*9*/
};
static const unsigned char FONT_PUNCT[][8] = {
 {0,0,0,0,0,0,0,0},                /* espaco */
 {0,0x04,0x04,0x04,0x04,0x04,0,0x04},/*!*/
 {0,0x0E,0x11,0x01,0x06,0x04,0,0x04},/*?*/
 {0,0,0,0,0,0,0x0C,0x0C},          /*.*/
 {0,0,0,0,0,0x0C,0x04,0x08},       /*,*/
 {0,0,0x0C,0x0C,0,0x0C,0x0C,0},    /*:*/
 {0,0,0x0C,0x0C,0,0x0C,0x04,0x08}, /*;*/
 {0,0x04,0x04,0x08,0,0,0,0},       /*'*/
 {0,0,0,0,0x0E,0,0,0},             /*-*/
 {0,0,0x04,0x04,0x0E,0x04,0x04,0}, /*+*/
 {0,0x01,0x02,0x02,0x04,0x08,0x08,0x10},/*/*/
 {0,0x02,0x04,0x08,0x08,0x08,0x04,0x02},/*(*/
 {0,0x08,0x04,0x02,0x02,0x02,0x04,0x08},/*)*/
 {0,0x19,0x1A,0x02,0x04,0x08,0x0B,0x13},/*%*/
 {0,0,0,0x1F,0,0x1F,0,0},          /*=*/
 {0,0x02,0x04,0x08,0x10,0x08,0x04,0x02},/*<*/
 {0,0x08,0x04,0x02,0x01,0x02,0x04,0x08},/*>*/
 {0,0x04,0x0A,0x11,0,0,0,0},       /*^*/
 {0,0,0,0,0,0,0,0x1F},             /*_*/
 {0,0x0A,0x0A,0x0A,0,0,0,0},       /*"*/
 {0,0x0E,0x11,0x1F,0x11,0x11,0,0}, /*& aprox*/
 {0,0x0E,0x11,0x17,0x15,0x10,0x0E,0},/*@ aprox*/
 {0,0x0A,0x0A,0x1F,0x0A,0x1F,0x0A,0x0A},/*#*/
 {0,0x04,0x15,0x0E,0x15,0x04,0,0}, /* */
 {0,0x0E,0x10,0x10,0x10,0x10,0x0E,0},/*[*/
 {0,0x0E,0x02,0x02,0x02,0x02,0x0E,0},/*]*/
 {0,0x04,0x04,0x04,0x04,0x04,0x04,0x04},/*|*/
 {0,0x10,0x08,0x08,0x04,0x02,0x02,0x01},/*\*/
 {0,0,0x08,0x15,0x02,0,0,0},       /*~*/
 {0,0x04,0x04,0x02,0,0,0,0},       /*`*/
 {0,0x04,0x1F,0x14,0x0E,0x05,0x1F,0x04},/*$*/
};
static const char *FONT_PUNCT_CHARS = " !?.,:;'-+/()% =<>^_\"&@#*[]|\\~`$";

static int utf8_next(const char **s) {
    const unsigned char *u = (const unsigned char *)*s;
    int cp;
    if (!u || !*u) return 0;
    if (*u < 0x80) { *s += 1; return *u; }
    if ((*u & 0xE0) == 0xC0 && (u[1] & 0xC0) == 0x80) {
        cp = ((*u & 0x1F) << 6) | (u[1] & 0x3F); *s += 2; return cp;
    }
    if ((*u & 0xF0) == 0xE0 && (u[1] & 0xC0) == 0x80 && (u[2] & 0xC0) == 0x80) {
        cp = ((*u & 0x0F) << 12) | ((u[1] & 0x3F) << 6) | (u[2] & 0x3F);
        *s += 3; return cp;
    }
    *s += 1; return '?';
}
/* glifo de um codepoint; acentos PT viram base + marca */
static void glyph_for(int cp, unsigned char out[8]) {
    int accent = 0, cedilla = 0, lower = 0, ordinal = 0;
    switch (cp) {
    case 0xC0: cp='A'; accent=0x10; break; case 0xE0: cp='a'; accent=0x10; break;
    case 0xC1: cp='A'; accent=0x01; break; case 0xE1: cp='a'; accent=0x01; break;
    case 0xC2: cp='A'; accent=0x0A; break; case 0xE2: cp='a'; accent=0x0A; break;
    case 0xC3: cp='A'; accent=0x15; break; case 0xE3: cp='a'; accent=0x15; break;
    case 0xC8: cp='E'; accent=0x10; break; case 0xE8: cp='e'; accent=0x10; break;
    case 0xC9: cp='E'; accent=0x01; break; case 0xE9: cp='e'; accent=0x01; break;
    case 0xCA: cp='E'; accent=0x0A; break; case 0xEA: cp='e'; accent=0x0A; break;
    case 0xCC: cp='I'; accent=0x10; break; case 0xEC: cp='i'; accent=0x10; break;
    case 0xCD: cp='I'; accent=0x01; break; case 0xED: cp='i'; accent=0x01; break;
    case 0xCE: cp='I'; accent=0x0A; break; case 0xEE: cp='i'; accent=0x0A; break;
    case 0xD2: cp='O'; accent=0x10; break; case 0xF2: cp='o'; accent=0x10; break;
    case 0xD3: cp='O'; accent=0x01; break; case 0xF3: cp='o'; accent=0x01; break;
    case 0xD4: cp='O'; accent=0x0A; break; case 0xF4: cp='o'; accent=0x0A; break;
    case 0xD5: cp='O'; accent=0x15; break; case 0xF5: cp='o'; accent=0x15; break;
    case 0xD9: cp='U'; accent=0x10; break; case 0xF9: cp='u'; accent=0x10; break;
    case 0xDA: cp='U'; accent=0x01; break; case 0xFA: cp='u'; accent=0x01; break;
    case 0xDB: cp='U'; accent=0x0A; break; case 0xFB: cp='u'; accent=0x0A; break;
    case 0xC7: cp='C'; cedilla=1; break;   case 0xE7: cp='c'; cedilla=1; break;
    case 0xBA: cp='o'; ordinal=1; break;   /* º */
    case 0xAA: cp='a'; ordinal=1; break;   /* ª */
    case 0x2013: case 0x2014: cp='-'; break;
    case 0x201C: case 0x201D: cp='"'; break;
    case 0x2018: case 0x2019: cp='\''; break;
    case 0x2026: cp='.'; break;
    case 0x00B7: cp='.'; break;
    default: break;
    }
    if (cp >= 'A' && cp <= 'Z') memcpy(out, FONT_UP[cp - 'A'], 8);
    else if (cp >= 'a' && cp <= 'z') { memcpy(out, FONT_LO[cp - 'a'], 8); lower = 1; }
    else if (cp >= '0' && cp <= '9') memcpy(out, FONT_DIG[cp - '0'], 8);
    else {
        const char *p = (cp > 0 && cp < 128) ? strchr(FONT_PUNCT_CHARS, cp) : NULL;
        if (p) memcpy(out, FONT_PUNCT[p - FONT_PUNCT_CHARS], 8);
        else memcpy(out, FONT_PUNCT[2], 8); /* ? */
    }
    if (ordinal) { /* letrinha elevada */
        unsigned char src[8]; int r;
        memcpy(src, out, 8); memset(out, 0, 8);
        for (r = 0; r < 5; r++) out[r] = src[r + 3];
        out[5] = 0x0E;
    }
    if (accent) out[lower ? 2 : 0] = (unsigned char)accent;
    if (cedilla) out[7] = lower ? 0x0A : 0x0E;
}

int render_text_w(const char *s, int scale) {
    int n = 0, best = 0; const char *p = s; int cp;
    if (!s) return 0;
    if (scale < 1) scale = 1;
    while ((cp = utf8_next(&p)) != 0) {
        if (cp == '\n') { if (n > best) best = n; n = 0; }
        else n++;
    }
    if (n > best) best = n;
    return best ? best * 6 * scale - scale : 0;
}
static void text_adv_draw(int x, int y, const char *s, unsigned int c,
                          int scale, int adv) {
    const char *p = s; int cp, cx = x;
    if (!s) return;
    if (scale < 1) scale = 1;
    while ((cp = utf8_next(&p)) != 0) {
        unsigned char gl[8]; int r, col;
        if (cp == '\n') { cx = x; y += 9 * scale; continue; }
        glyph_for(cp, gl);
        for (r = 0; r < 8; r++)
            for (col = 0; col < 5; col++)
                if (gl[r] & (0x10 >> col))
                    rect(cx + col * scale, y + r * scale, scale, scale, c);
        cx += adv * scale;
    }
}
void render_text(int x, int y, const char *s, unsigned int c, int scale) {
    text_adv_draw(x, y, s, c, scale, 6);
}
static int text_cond_w(const char *s) {
    const char *p = s; int n = 0;
    if (!s) return 0;
    while (utf8_next(&p)) n++;
    return n ? n * 5 - 1 : 0;
}
static void text_cond(int x, int y, const char *s, unsigned int c) {
    text_adv_draw(x, y, s, c, 1, 5);
}
static void text_cond_c(int cx, int y, const char *s, unsigned int c) {
    text_cond(cx - text_cond_w(s) / 2, y, s, c);
}
static void text_c(int cx, int y, const char *s, unsigned int c, int scale) {
    render_text(cx - render_text_w(s, scale) / 2, y, s, c, scale);
}
static void text_shadow(int x, int y, const char *s, unsigned int c, int scale) {
    render_text(x + scale, y + scale, s, COL_SHADOW, scale);
    render_text(x, y, s, c, scale);
}
static void text_c_shadow(int cx, int y, const char *s, unsigned int c, int scale) {
    text_shadow(cx - render_text_w(s, scale) / 2, y, s, c, scale);
}
static void text_fit_c(int cx, int y, const char *s, unsigned int c, int max_w) {
    if (render_text_w(s, 1) <= max_w) text_c(cx, y, s, c, 1);
    else text_cond_c(cx, y, s, c);
}
static void text_outlined_c(int cx, int y, const char *s, unsigned int c,
                            unsigned int edge, int scale) {
    int dx, dy, x = cx - render_text_w(s, scale) / 2;
    for (dy = -1; dy <= 1; dy++) for (dx = -1; dx <= 1; dx++)
        if (dx || dy) render_text(x + dx * scale, y + dy * scale, s, edge, scale);
    render_text(x, y, s, c, scale);
}
/* texto com quebra por palavras; devolve nº de linhas desenhadas */
static int text_wrap(int x, int y, int max_w, const char *s, unsigned int c,
                     int scale, int line_h, int max_lines) {
    char linebuf[160]; int lines = 0;
    const char *p = s;
    if (!s) return 0;
    while (*p && lines < max_lines) {
        int len = 0; linebuf[0] = 0;
        while (*p == ' ') p++;
        if (!*p) break;
        for (;;) {
            const char *w = p; int wl = 0;
            while (w[wl] && w[wl] != ' ' && w[wl] != '\n') wl++;
            if (wl == 0) break;
            {
                char trial[160];
                snprintf(trial, sizeof trial, "%.100s%s%.*s", linebuf,
                         len ? " " : "", wl, w);
                if (len && render_text_w(trial, scale) > max_w) break;
                snprintf(linebuf, sizeof linebuf, "%s", trial);
                len = (int)strlen(linebuf);
                p = w + wl;
                while (*p == ' ') p++;
                if (*p == '\n') { p++; break; }
                if (!*p) break;
            }
        }
        if (len == 0) { /* palavra maior que a largura: corta */
            int n = 0;
            while (p[n] && p[n] != ' ' && n < 90) {
                char t[96]; snprintf(t, sizeof t, "%.*s", n + 1, p);
                if (render_text_w(t, scale) > max_w) break;
                n++;
            }
            if (n == 0) n = 1;
            snprintf(linebuf, sizeof linebuf, "%.*s", n, p);
            p += n;
        }
        render_text(x, y + lines * line_h, linebuf, c, scale);
        lines++;
    }
    return lines;
}

/* fonte micro 3x4 (rodape de objetivo, 116..119) */
static const char *MICRO_CHARS = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 .,;:!?-+/()%'";
static const char *const MICRO[] = {
 "010101111101","110101110110","011100100011","110101101110","111110100111",
 "111110100100","011100101011","101111101101","111010010111","001001101010",
 "101110101101","100100100111","101111101101","101111111101","010101101010",
 "110101110100","010101010001","110101110101","011100010110","111010010010",
 "101101101111","101101101010","101101111101","101010010101","101010010010",
 "111001010111","111101101111","010110010111","110001010111","110001001110",
 "101111001001","111110001110","011110101010","111001010010","010101010101",
 "010101011110","000000000000","000000000010","000000010100","000010000010",
 "000010000100","010010000010","110001000010","000111000000","000010111010",
 "001001010100","001010010001","100010010100","101001010100","010010000000",
};
static int micro_cp(int cp) { /* acento -> base maiuscula */
    if (cp >= 'a' && cp <= 'z') return cp - 32;
    if (cp >= 0xC0 && cp <= 0xC5) return 'A';
    if (cp >= 0xE0 && cp <= 0xE5) return 'A';
    if (cp == 0xC7 || cp == 0xE7) return 'C';
    if (cp >= 0xC8 && cp <= 0xCB) return 'E';
    if (cp >= 0xE8 && cp <= 0xEB) return 'E';
    if (cp >= 0xCC && cp <= 0xCF) return 'I';
    if (cp >= 0xEC && cp <= 0xEF) return 'I';
    if (cp >= 0xD2 && cp <= 0xD6) return 'O';
    if (cp >= 0xF2 && cp <= 0xF6) return 'O';
    if (cp >= 0xD9 && cp <= 0xDC) return 'U';
    if (cp >= 0xF9 && cp <= 0xFC) return 'U';
    return cp;
}
static void micro_text(int x, int y, const char *s, unsigned int c, int max_chars) {
    const char *p = s; int cp, n = 0;
    if (!s) return;
    while ((cp = utf8_next(&p)) != 0 && n < max_chars) {
        const char *k; int r, col;
        cp = micro_cp(cp);
        k = (cp > 0 && cp < 128) ? strchr(MICRO_CHARS, cp) : NULL;
        if (k) {
            const char *gl = MICRO[k - MICRO_CHARS];
            for (r = 0; r < 4; r++) for (col = 0; col < 3; col++)
                if (gl[r * 3 + col] == '1') px(x + col, y + r, c);
        }
        x += 4; n++;
    }
}
static int micro_len(const char *s) {
    const char *p = s; int n = 0;
    if (!s) return 0;
    while (utf8_next(&p)) n++;
    return n;
}

/* ================================================================= sprites */
/* Paleta compartilhada por letra (sprites sao mapas de caracteres).
 * '.' = transparente. Contorno de 1px gerado pela silhueta. */
static int pal_hero_skin; /* 1 = pele/cabelo viram os da Sofia */
static unsigned int pal(char ch) {
    if (pal_hero_skin) {
        if (ch == 'E') return COL_HERO_SKIN_L;
        if (ch == 'F') return COL_HERO_SKIN_D;
        if (ch == 's') return COL_HERO_SKIN;
        /* cabelo castanho comprido (franja + tranca), mais escuro
         * que o chapeu marrom do avo p/ nao confundir os dois */
        if (ch == '3') return C(146,88,50);
        if (ch == '4') return C(110,62,36);
        if (ch == '5') return C(78,44,26);
    }
    switch (ch) {
    case 'k': return COL_OUTLINE;
    case 'w': return COL_WHITE;
    case 's': return COL_SKIN;
    case 'S': return C(201,138,90);
    case 'e': return C(30,30,40);
    case 'g': return C(79,174,95);
    case 'G': return C(47,125,79);
    case 'l': return C(181,228,140);
    case 't': return C(138,90,48);
    case 'T': return C(107,68,35);
    case 'a': return C(247,237,210);
    case 'A': return C(201,168,106);
    case 'r': return C(217,79,92);
    case 'R': return COL_RED_D;
    case 'f': return C(242,167,187);
    case 'o': return C(242,166,90);
    case 'O': return C(201,111,53);
    case 'y': return C(255,210,63);
    case 'Y': return COL_GOLD_D;
    case 'x': return C(255,240,180);
    case 'b': return C(90,169,230);
    case 'B': return C(46,95,158);
    case 'c': return C(168,224,240);
    case 'C': return C(26,122,140);
    case 'p': return C(183,156,224);
    case 'P': return C(125,91,166);
    case 'm': return C(207,212,220);
    case 'M': return C(141,148,166);
    case 'n': return C(230,235,255);
    case 'd': return C(61,68,104);
    case 'D': return C(29,43,83);
    case 'h': return C(87,201,138);
    case 'H': return C(31,99,92);
    case 'u': return C(138,154,72);
    case 'v': return C(91,42,138);
    case 'z': return C(191,234,255);
    case 'q': return C(232,106,146);
    case 'j': return C(90,169,230);
    case 'i': return C(255,233,138);
    case 'E': return C(255,224,189); /* pele clara */
    case 'F': return C(244,177,131); /* pele sombra */
    case '3': return C(246,196,83); /* cabelo claro */
    case '4': return C(217,154,53);  /* cabelo */
    case '5': return C(184,119,36);  /* cabelo sombra */
    case '6': return C(116,220,126); /* verde claro */
    case '7': return C(47,174,78);  /* verde tunica */
    case '8': return C(28,122,56);   /* verde sombra */
    case '9': return C(20,83,42);    /* verde profundo */
    case 'U': return C(110,69,37);   /* marrom medio */
    case 'V': return C(74,46,26);    /* marrom profundo */
    case 'J': return C(23,58,46);   /* iris azul */
    case 'K': return C(61,43,43);    /* contorno suave interno */
    case 'N': return C(46,58,103);   /* marinho */
    case 'Q': return C(42,157,110);  /* teal */
    case 'W': return C(217,199,242); /* lavanda */
    case 'X': return C(255,163,181); /* rosa claro */
    case 'Z': return C(143,168,200); /* azul-aco */
    case '1': return C(242,139,130); /* vermelho claro */
    case '2': return C(158,43,63);   /* vermelho profundo */
    default:  return C(255,0,255);
    }
}
static int spr_w(const char *const *rows, int n) {
    int i, w = 0;
    for (i = 0; i < n; i++) { int l = (int)strlen(rows[i]); if (l > w) w = l; }
    return w;
}
/* desenha mapa; flip=1 espelha; outline!=0 gera contorno de silhueta;
 * tint_c!=0 substitui todas as cores (flash de dano); dither=1 xadrez */
static void spr(int x, int y, const char *const *rows, int n, int flip,
                unsigned int outline, unsigned int tint_c, int dither) {
    int r, c, w = spr_w(rows, n), pass;
    for (pass = outline ? 0 : 1; pass < 2; pass++) {
        static const int OX[4] = {1,-1,0,0}, OY[4] = {0,0,1,-1};
        int dirs = pass == 0 ? 4 : 1;
        int d;
        for (d = 0; d < dirs; d++)
        for (r = 0; r < n; r++) {
            const char *row = rows[r];
            for (c = 0; row[c]; c++) {
                int X, Y;
                if (row[c] == '.') continue;
                X = x + (flip ? (w - 1 - c) : c);
                Y = y + r;
                if (pass == 0) px(X + OX[d], Y + OY[d], outline);
                else {
                    if (dither && ((X + Y) & 1)) continue;
                    px(X, Y, tint_c ? tint_c : pal(row[c]));
                }
            }
        }
    }
}
static void spr_c(int cx, int cy, const char *const *rows, int n, int flip,
                  unsigned int outline, unsigned int tint_c) {
    spr(cx - spr_w(rows, n) / 2, cy - n / 2, rows, n, flip, outline, tint_c, 0);
}
/* heroi fora do gameplay (titulo/final/creditos): mesma pele parda
 * meio clara, sem tocar na paleta dos NPCs */
static void spr_hero_c(int cx, int cy, const char *const *rows, int n,
                       int flip, unsigned int outline, unsigned int tint_c) {
    pal_hero_skin = 1; spr_c(cx, cy, rows, n, flip, outline, tint_c);
    pal_hero_skin = 0;
}
/* sombra eliptica sob entidade */
static void shadow_ellipse(int cx, int cy, int rx) {
    int x;
    for (x = -rx; x <= rx; x++) {
        int yy = (rx - abs(x)) > rx / 2 ? 1 : 0;
        unsigned int under = getpx(cx + x, cy);
        px(cx + x, cy, shade(under, 2, 3));
        if (yy) px(cx + x, cy + 1, shade(getpx(cx + x, cy + 1), 3, 4));
    }
}

/* estrelinhas girando sobre a cabeca de quem esta tonto (bumerangue) */
static void draw_stun_stars(int cx, int cy) {
    int i;
    for (i = 0; i < 3; i++) {
        double a = i * 2.094 + g.frame * 0.22;
        int X = cx + (int)(cos(a) * 8);
        int Y = cy + (int)(sin(a) * 3);
        px(X, Y, COL_WHITE);
        px(X - 1, Y, COL_GOLD); px(X + 1, Y, COL_GOLD);
        px(X, Y - 1, COL_GOLD_L); px(X, Y + 1, COL_GOLD_D);
    }
}

/* --------------------------------------------------------------- icones */
static const char *const HEART_MAP[] = {
    ".rr..rr.", "rwwrrrrr", "rwrrrrrr", "rrrrrrrr",
    ".rrrrrr.", "..rrrr..", "...rr...",
};
static void draw_heart(int x, int y, int fill /*0 vazio 1 metade 2 cheio*/) {
    int r, c;
    for (r = 0; r < 7; r++) for (c = 0; c < 8; c++) {
        char ch = HEART_MAP[r][c];
        unsigned int col;
        if (ch == '.') continue;
        if (fill == 2) col = pal(ch);
        else if (fill == 1) col = c < 4 ? pal(ch) : C(74,64,84);
        else col = C(58,52,72);
        px(x + c, y + r, col);
    }
    /* contorno */
    for (r = 0; r < 7; r++) for (c = 0; c < 8; c++) {
        if (HEART_MAP[r][c] == '.') continue;
        if (r == 0 || HEART_MAP[r-1][c] == '.') px(x + c, y + r - 1, COL_OUTLINE);
        if (r == 6 || HEART_MAP[r+1][c] == '.') px(x + c, y + r + 1, COL_OUTLINE);
        if (c == 0 || HEART_MAP[r][c-1] == '.') px(x + c - 1, y + r, COL_OUTLINE);
        if (c == 7 || HEART_MAP[r][c+1] == '.') px(x + c + 1, y + r, COL_OUTLINE);
    }
}
static void draw_heart_small(int x, int y, int fill) {
    static const char *const MAP[] = {
        ".rr.rr.", "rwrrrrr", "rrrrrrr", ".rrrrr.", "..rrr..", "...r...",
    };
    int r, c;
    for (r = 0; r < 6; r++) for (c = 0; c < 7; c++) {
        char ch = MAP[r][c];
        if (ch == '.') continue;
        px(x + c, y + r, fill == 2 ? pal(ch) :
           fill == 1 ? (c < 3 ? pal(ch) : C(74,64,84)) : C(58,52,72));
    }
}
static void draw_rupee(int cx, int cy, unsigned int main_c, unsigned int dark_c) {
    static const char *const MAP[] = {
        "..kk..", ".kwwk.", "kwmmmk", "kmmmmk", ".kmmk.", "..kk..",
    };
    int r, c;
    for (r = 0; r < 6; r++) for (c = 0; c < 6; c++) {
        char ch = MAP[r][c];
        if (ch == '.') continue;
        px(cx - 3 + c, cy - 3 + r,
           ch == 'k' ? COL_OUTLINE : ch == 'w' ? COL_WHITE :
           (c >= 4 ? dark_c : main_c));
    }
}
static void draw_key_icon(int cx, int cy) {
    ring(cx - 2, cy - 2, 2, COL_GOLD);
    px(cx - 2, cy - 2, COL_GOLD_L);
    line(cx - 1, cy - 1, cx + 4, cy + 4, COL_GOLD);
    line(cx + 2, cy + 2, cx + 4, cy + 2, COL_GOLD_D);
    line(cx + 4, cy + 4, cx + 4, cy + 2, COL_GOLD_D);
    px(cx - 3, cy - 3, COL_WHITE);
}
static const char *const CRYSTAL_MAP[] = {
    "....cc....", "...cwwc...", "...cwcc...", "..cwcccc..",
    ".cwccCCCc.", "cwccCCCCcc", ".ccCCCCc..", "..cCCCc...",
    "...cCc....", "....c.....",
};
static void draw_crystal(int cx, int cy, int scale, unsigned int main_c) {
    int r, c;
    for (r = 0; r < 10; r++) for (c = 0; c < 10; c++) {
        char ch = CRYSTAL_MAP[r][c];
        unsigned int col;
        if (ch == '.') continue;
        col = ch == 'w' ? COL_WHITE : ch == 'C' ? shade(main_c, 3, 5) : main_c;
        rect(cx - 5 * scale + c * scale, cy - 4 * scale + r * scale,
             scale, scale, col);
    }
    if (scale >= 2) { /* brilho cruzado */
        int t = (g.frame / 10) % 4;
        if (t < 2) {
            int bx = cx - 3 * scale, by = cy - 2 * scale;
            px(bx, by, COL_WHITE); px(bx - 1, by, COL_CYAN);
            px(bx + 1, by, COL_CYAN); px(bx, by - 1, COL_CYAN);
            px(bx, by + 1, COL_CYAN);
        }
    }
}
static void draw_fragment_icon(int cx, int cy, int got) {
    unsigned int main_c = got ? COL_CYAN : C(70,74,96);
    draw_crystal(cx, cy, 1, main_c);
    if (!got) { px(cx, cy, C(50,54,76)); }
}
/* itens usaveis: 0 bumerangue 1 arco 2 bomba 3 pocao */
static const char *const ITEM_MAPS[ITEM_COUNT][10] = {
    { "rr........rr", "rtt......ttr", ".ttt....ttt.", "..ttt..ttt..",
      "...ttxttt...", "....tttt....", ".....tt.....", "............",
      "............", "............" },
    { ".....tt.....", "....tt.w....", "...tt...w...", "..tt....w...",
      ".tt.....w...", ".tt.....w...", "..tt....w...", "...tt...w...",
      "....tt..w...", ".....tt....." },
    { ".....yy.....", "....y..y....", "...kkkkkk...", "..kmmmmmmk..",
      ".kmwwmmmmmk.", ".kmwmmmmmmk.", ".kmmmmmmmmk.", "..kmmmmmmk..",
      "...kkkkkk...", "............" },
    { ".....tt.....", ".....tt.....", "....kwwk....", "...kwrrrk...",
      "..kwrrrrrk..", "..krrrrRrk..", "..krrrrrrk..", "..krrrrrrk..",
      "...kkkkkk...", "............" },
    /* gancho de corrente */
    { "....mmmm....", "...mm..mm...", "..mm....mm..", "..mm....mm..",
      "...mmmmmm...", ".....mm.....", "....m..m....", "...m....m...",
      "..m......m..", ".mm......mm." },
    /* capa do vento */
    { "...bbbbbb...", "..bbbbbbbb..", ".bbjjjjjjbb.", ".bjjjjjjjjb.",
      ".bjjwwjjjjb.", "bbjjjjjjjjbb", "bbjjjjjjjjbb", ".bjjjjjjjjb.",
      ".bbjjjjjjbb.", "..b..bb..b.." },
    /* martelo */
    { "..mmmmmmmm..", ".mnnmmmmmmM.", ".mnnmmmmmmM.", "..mmmmmmmm..",
      ".....tt.....", ".....tt.....", ".....tt.....", ".....tt.....",
      "....tttt....", "............" },
    /* lanterna */
    { ".....kk.....", "....kwwk....", "...kkkkkk...", "...kyyyyk...",
      "...kywwyk...", "...kyyyyk...", "...kyyyyk...", "...kkkkkk...",
      "....kkkk....", "............" },
    /* botas de gelo */
    { "..bb....bb..", "..bb....bb..", "..bb....bb..", "..bb....bb..",
      ".bbb....bbb.", "bbbb....bbbb", "zzzz....zzzz", ".zz......zz.",
      "............", "............" },
    /* capa da invisibilidade: azul-violeta translucida (furos no
     * tecido = da p/ ver atraves), fecho dourado, barra ondulada;
     * bem diferente da capa do vento (azul solida) */
    { "....vvvv....", "..vvWWWWvv..", ".vWppppppWv.", ".vp.pyyp.pv.",
      ".vppppppppv.", "vp.pppppp.pv", "vp.pp..pp.pv", ".vpp.pp.ppv.",
      ".vv.p..p.vv.", "..v..vv..v.." },
};
static void draw_item_icon_lit(int cx, int cy, int item, int scale, int lit, int sparkle) {
    int r, c;
    if (item < 0 || item >= ITEM_COUNT) return;
    if (lit && item == ITEM_LANTERN) { /* halo quente */
        int hx, hy;
        for (hy = -7*scale; hy <= 7*scale; hy++)
            for (hx = -7*scale; hx <= 7*scale; hx++)
                if (hx*hx+hy*hy <= 49*scale*scale && ((hx+hy)&1)==0)
                    px(cx+hx, cy+hy, mix(getpx(cx+hx,cy+hy), COL_GOLD, 1, 4));
    }
    for (r = 0; r < 10; r++) for (c = 0; c < 12; c++) {
        char ch = ITEM_MAPS[item][r][c];
        if (ch == '.') continue;
        /* nao obtido: silhueta escura/apagada, sem revelar onde esta */
        rect(cx - 6 * scale + c * scale, cy - 5 * scale + r * scale,
             scale, scale, lit ? pal(ch) : C(40,45,66));
    }
    if (lit && item == ITEM_INVIS_CAPE) { /* cintilancia fantasma */
        int tw = (g.frame / 8) & 1;
        px(cx - 6 * scale, cy - 4 * scale, tw ? COL_WHITE : COL_INVIS);
        px(cx + 6 * scale, cy - 2 * scale, tw ? COL_INVIS : COL_WHITE);
        px(cx + 5 * scale, cy + 4 * scale, COL_INVIS);
        px(cx - 5 * scale, cy + 5 * scale, tw ? COL_INVIS : C(191,234,255));
    }
    if (lit && sparkle && scale == 1) { /* brilho de item ja conseguido */
        px(cx - 5, cy - 5, COL_GOLD_L);
        px(cx + 5, cy - 4, COL_WHITE);
    }
}
static void draw_item_icon(int cx, int cy, int item, int scale) {
    draw_item_icon_lit(cx, cy, item, scale, 1, 0);
}
/* poderes: 0 giro 1 pedra 2 luz 3 mare 4 reflexo */
static void draw_power_icon(int cx, int cy, int power, int scale, int lit) {
    unsigned int a, b;
    int s = scale;
    switch (power) {
    case 0: /* giro: redemoinho */
        a = lit ? COL_CYAN : C(48,52,70); b = lit ? COL_WHITE : C(34,38,54);
        ring(cx, cy, 3 * s, a); ring(cx, cy, 1 * s + (s > 1), b);
        px(cx + 3 * s, cy - 1, b); px(cx - 3 * s, cy + 1, b);
        px(cx, cy, b);
        break;
    case 1: /* pedra: rocha rachada */
        a = lit ? C(170,150,120) : C(50,48,46); b = lit ? C(110,92,68) : C(34,33,32);
        ellipse(cx, cy + s, 4 * s, 3 * s, a);
        ellipse(cx - s, cy - s, 3 * s, 2 * s, tint(a, 1, 5));
        line(cx - 2 * s, cy - 2 * s, cx, cy, b);
        line(cx, cy, cx - s, cy + 3 * s, b);
        line(cx, cy, cx + 3 * s, cy + s, b);
        px(cx - 2 * s, cy - 2 * s, lit ? COL_WHITE : b);
        break;
    case 2: /* luz: lamina radiante */
        a = lit ? COL_GOLD : C(54,50,40); b = lit ? COL_WHITE : C(38,37,34);
        line(cx - 3 * s, cy + 3 * s, cx + 3 * s, cy - 3 * s, b);
        line(cx - 3 * s, cy + 2 * s, cx + 2 * s, cy - 3 * s, a);
        line(cx - 2 * s, cy + 3 * s, cx - 3 * s, cy + 2 * s, lit ? COL_GOLD_D : b);
        px(cx + 3 * s, cy - 3 * s, b);
        px(cx - 3 * s, cy - 3 * s, a); px(cx + 3 * s, cy + 1, a);
        px(cx + 1, cy - 3 * s, a);
        break;
    case 3: /* mare: onda */
        a = lit ? C(64,180,224) : C(40,48,58); b = lit ? COL_WHITE : C(48,54,66);
        {
            int i;
            for (i = -4 * s; i <= 4 * s; i++) {
                int yy = (int)(sin(i * 0.9 / s) * 1.6 * s);
                px(cx + i, cy + yy, a); px(cx + i, cy + yy + s, shade(a, 3, 4));
                if (i % (3 * s) == 0) px(cx + i, cy + yy - s, b);
            }
        }
        break;
    case 5: /* mares: ancora + onda */
        a = lit ? C(41,173,255) : C(40,48,58); b = lit ? COL_GOLD : C(44,42,36);
        ring(cx, cy - 3*s, 1*s + (s>1), b);
        line(cx, cy - 2*s, cx, cy + 3*s, b);
        line(cx - 3*s, cy - s, cx + 3*s, cy - s, b);
        line(cx - 3*s, cy + s, cx - 3*s, cy + 3*s, b);
        line(cx + 3*s, cy + s, cx + 3*s, cy + 3*s, b);
        line(cx - 3*s, cy + 3*s, cx + 3*s, cy + 3*s, b);
        px(cx - 4*s, cy + 4*s, a); px(cx + 4*s, cy + 4*s, a); px(cx, cy + 4*s, a);
        break;
    case 6: /* vidro: losango facetado */
        a = lit ? C(191,234,255) : C(50,55,64); b = lit ? COL_WHITE : C(38,41,50);
        line(cx, cy - 4*s, cx + 3*s, cy, a); line(cx + 3*s, cy, cx, cy + 4*s, a);
        line(cx, cy + 4*s, cx - 3*s, cy, a); line(cx - 3*s, cy, cx, cy - 4*s, a);
        line(cx - 3*s, cy, cx + 3*s, cy, b); line(cx, cy - 4*s, cx, cy + 4*s, b);
        px(cx - s, cy - 2*s, lit ? COL_WHITE : a);
        break;
    case 7: /* eclipse: sol atras da lua */
        a = lit ? COL_GOLD : C(54,50,40); b = lit ? C(29,43,83) : C(30,33,46);
        disc(cx, cy, 4*s, a);
        disc(cx + s, cy - s, 3*s, b);
        px(cx - 4*s, cy - 4*s, a); px(cx + 4*s, cy + 4*s, a);
        px(cx - 4*s, cy + 3*s, lit ? COL_CYAN : b);
        break;
    case 8: /* vento calmo: redemoinho suave com folha */
        a = lit ? C(168,240,200) : C(44,52,50); b = lit ? COL_WHITE : C(36,42,42);
        { int i; for (i = 0; i < 3; i++) {
            int yy = cy - 2*s + i*2*s;
            line(cx - 4*s, yy, cx + 2*s, yy, a);
            px(cx + 3*s, yy - s, a); px(cx + 4*s, yy, b);
        } }
        ellipse(cx + 2*s, cy - 3*s, 2*s, s, lit ? C(96,220,120) : a);
        px(cx + 3*s, cy - 4*s, b);
        break;
    case 9: /* luz da alvorada: sol nascendo sobre a colina */
        a = lit ? COL_GOLD : C(54,50,40); b = lit ? COL_GOLD_L : C(40,38,34);
        disc(cx, cy + s, 3*s, a);
        disc(cx, cy + s, 2*s, b);
        line(cx - 5*s, cy + 3*s, cx + 5*s, cy + 3*s, lit ? C(96,190,96) : C(40,48,42));
        line(cx - 4*s, cy + 4*s, cx + 4*s, cy + 4*s, lit ? C(64,150,80) : C(34,40,38));
        px(cx, cy - 4*s, b); px(cx - 4*s, cy - 2*s, b); px(cx + 4*s, cy - 2*s, b);
        px(cx - 5*s, cy + s, a); px(cx + 5*s, cy + s, a);
        break;
    case 10: /* passo de cristal: pegada facetada */
        a = lit ? C(159,232,255) : C(44,52,60); b = lit ? COL_WHITE : C(36,42,50);
        line(cx, cy - 4*s, cx + 3*s, cy, a); line(cx + 3*s, cy, cx, cy + 4*s, a);
        line(cx, cy + 4*s, cx - 3*s, cy, a); line(cx - 3*s, cy, cx, cy - 4*s, a);
        px(cx - 4*s, cy + 3*s, b); px(cx + 4*s, cy + 3*s, b);
        px(cx, cy, b);
        break;
    case 11: /* aurora eterna: coracao com sol */
        a = lit ? C(245,150,190) : C(54,44,50); b = lit ? COL_GOLD_L : C(44,40,36);
        ellipse(cx - 2*s, cy - s, 2*s, 2*s, a);
        ellipse(cx + 2*s, cy - s, 2*s, 2*s, a);
        line(cx - 3*s, cy, cx, cy + 4*s, a);
        line(cx + 3*s, cy, cx, cy + 4*s, a);
        px(cx, cy - 4*s, b); px(cx - 4*s, cy - 3*s, b); px(cx + 4*s, cy - 3*s, b);
        break;
    default: /* reflexo: espelho */
        a = lit ? C(200,232,248) : C(50,55,64); b = lit ? COL_GOLD : C(44,42,36);
        ellipse(cx, cy, 3 * s, 4 * s, b);
        ellipse(cx, cy, 2 * s + (s > 1), 3 * s + (s > 1), a);
        line(cx - s, cy + 2 * s, cx + s, cy - 2 * s, lit ? COL_WHITE : a);
        px(cx, cy - 4 * s - 1, b);
        break;
    }
}

/* ============================================================ cenario base */
/* amanhecer: ceu, estrelas, lua, sol, montanhas, castelo, vila, pradaria */
static void draw_dawn(int horizon, int with_logo_space) {
    int x, y, i;
    static const unsigned int SKY[5] = {
        C(14,20,58), C(34,46,104), C(84,70,132), C(196,110,104), C(248,172,92)
    };
    for (y = 0; y < horizon; y++) {
        int seg = y * 4 / (horizon > 0 ? horizon : 1);
        int t = (y * 4) % (horizon > 0 ? horizon : 1);
        unsigned int c = seg >= 4 ? SKY[4] : mix(SKY[seg], SKY[seg + 1], t, horizon);
        rect(0, y, LW, 1, c);
        /* dithering entre faixas */
        if ((y & 1) == 0 && seg < 4)
            for (x = (y & 2); x < LW; x += 4)
                px(x, y, mix(c, SKY[seg + 1], 1, 3));
    }
    /* estrelas cintilando (so no alto) */
    for (i = 0; i < 56; i++) {
        int sx = irnd(i, 7, 31, LW), sy = irnd(i, 13, 47, horizon * 2 / 3);
        if (with_logo_space && sy < 36 && sx > 18 && sx < 142) continue;
        if (((g.frame / 18) + i) % 3) {
            px(sx, sy, i % 5 ? COL_WHITE : COL_CYAN);
            if (i % 9 == 0) { px(sx - 1, sy, C(160,170,220)); px(sx + 1, sy, C(160,170,220)); }
        }
    }
    /* lua crescente */
    for (y = -7; y <= 7; y++) for (x = -7; x <= 7; x++)
        if (x * x + y * y <= 49 && (x - 4) * (x - 4) + (y - 1) * (y - 1) > 34)
            px(148 + x, 13 + y, C(242,238,204));
    px(144, 8, C(255,252,230));
    /* sol nascendo + halo */
    for (y = -16; y <= 4; y++) for (x = -22; x <= 22; x++) {
        int d = x * x + y * y * 2;
        if (d < 484 && ((x + y) & 1) == 0)
            px(80 + x, horizon - 4 + y,
               mix(getpx(80 + x, horizon - 4 + y), C(255,196,110), 1, 3));
    }
    disc(80, horizon - 2, 11, C(255,214,120));
    disc(80, horizon - 2, 8, C(255,236,170));
    rect(0, horizon - 1, LW, 1, C(255,224,150));
    /* montanhas em duas camadas */
    for (x = 0; x < LW; x++) {
        int h1 = 10 + (int)(7 * sin(x * 0.09 + 1.0)) + (int)(4 * sin(x * 0.027));
        int h2 = 6 + (int)(5 * sin(x * 0.13 + 4.0)) + (int)(3 * sin(x * 0.041 + 2.0));
        rect(x, horizon - h1, 1, h1, C(62,70,118));
        if ((x & 1) == 0) px(x, horizon - h1, C(96,104,152));
        rect(x, horizon - h2, 1, h2, C(44,52,92));
        px(x, horizon - h2, C(74,84,128));
    }
    /* castelo a esquerda (silhueta com janelas acesas) */
    {
        unsigned int cc = C(30,34,62), cl = C(255,200,96);
        rect(7, horizon - 24, 22, 24, cc);
        rect(4, horizon - 31, 8, 31, cc); rect(24, horizon - 31, 8, 31, cc);
        rect(14, horizon - 36, 8, 14, cc);
        rect(3, horizon - 34, 10, 3, cc); rect(23, horizon - 34, 10, 3, cc);
        rect(13, horizon - 39, 10, 3, cc);
        px(7, horizon - 37, cc); px(28, horizon - 37, cc); px(17, horizon - 42, cc);
        /* bandeirinha */
        line(18, horizon - 42, 18, horizon - 47, cc);
        rect(18, horizon - 47, 5, 3, COL_RED);
        px(22, horizon - 46, COL_RED_D);
        px(7, horizon - 26, cl); px(28, horizon - 26, cl);
        px(17, horizon - 32, cl); px(11, horizon - 16, cl);
        px(24, horizon - 12, cl);
        if ((g.frame / 30) % 2) px(17, horizon - 20, cl);
        rect(15, horizon - 9, 6, 9, C(14,16,34));
        px(17, horizon - 9, cc); px(18, horizon - 9, cc);
    }
    /* vilarejo a direita */
    {
        int bx[3] = {118, 136, 104}, bw[3] = {16, 13, 12}, bh[3] = {11, 9, 8};
        for (i = 0; i < 3; i++) {
            int X = bx[i], W = bw[i], H = bh[i], r;
            rect(X, horizon - H, W, H, C(238,222,190));
            rect(X, horizon - H, 1, H, C(198,170,128));
            for (r = 0; r < 5; r++)
                rect(X - 2 + r, horizon - H - 5 + r, W + 4 - 2 * r, 1,
                     r & 1 ? C(176,62,48) : C(204,80,56));
            rect(X + W / 2 - 2, horizon - 6, 4, 6, C(120,78,44));
            px(X + 2, horizon - H + 3, C(255,200,96));
            px(X + W - 3, horizon - H + 3, C(255,200,96));
            /* fumaca da chamine */
            if (i == 0) {
                int ph = (g.frame / 12) % 4;
                px(X + W - 4, horizon - H - 7 - ph, C(220,216,224));
                px(X + W - 3 + ph / 2, horizon - H - 9 - ph, C(200,196,210));
            }
        }
    }
    /* pradaria dourada */
    rect(0, horizon, LW, LH - horizon, C(216,172,72));
    for (y = horizon; y < LH; y++) {
        unsigned int c = mix(C(228,186,84), C(168,124,44),
                             y - horizon, LH - horizon > 0 ? LH - horizon : 1);
        rect(0, y, LW, 1, c);
    }
    for (i = 0; i < 260; i++) {
        int gx = irnd(i, 3, 71, LW), gy = horizon + irnd(i, 5, 97, LH - horizon);
        px(gx, gy, i % 3 ? C(188,142,52) : C(112,168,76));
        if (i % 17 == 0) px(gx, gy - 1, C(255,240,180));
    }
    /* caminho de terra ate o castelo */
    for (y = horizon; y < LH; y++) {
        int wdt = 3 + (y - horizon) / 3;
        int cxp = 44 - (y - horizon) / 4;
        rect(cxp - wdt / 2, y, wdt, 1, C(196,152,96));
        if ((y & 1) == 0) px(cxp, y, C(172,128,76));
    }
}
/* arvore cenario (titulo/historia) */
static const char *const TREE_MAP[] = {
    ".....gggggg.....",
    "...ggllllllgg...",
    "..gllggggggggGg.",
    ".ggggggggggggGGg",
    ".gggggggggggGGGg",
    "gGgggggggggGGGGg",
    "gGGgggggggGGGGGg",
    ".gGGGGgggGGGGGg.",
    "..gGGGGGGGGGG...",
    "......tttt......",
    "......tTTt......",
    ".....ttTTtt.....",
};
static void draw_tree_scene(int x, int y) {
    shadow_ellipse(x + 8, y + 12, 7);
    spr(x, y, TREE_MAP, 12, 0, COL_OUTLINE, 0, 0);
    px(x + 4, y + 5, COL_RED); px(x + 11, y + 4, COL_RED);
    px(x + 8, y + 7, C(255,140,60));
}

/* ============================================================ personagens */
/* Sofia (14x18): menina crianca corajosa, magra, pernas CURTAS,
 * pele parda meio clara, CHAPEU DE COWBOY marrom do avo: aba larga
 * curvada, copa com vinco, faixa com fivela. Cabelo CASTANHO
 * COMPRIDO sob o chapeu: franja, cortinas dos lados e TRANCA com
 * lacinho vermelho (ombro de frente, costas de costas, atras de
 * perfil), cilios/bochechas, olhar de heroina determinada.
 * Tunica/cinto/escudo/botas como antes. Menor que os adultos. */
#define HERO_H 18
#define HERO_W 14
static const char *const HERO_DOWN_A[] = {
    ".....tttt.....",
    "....tttttt....",
    "....tTttTt....",
    "...tttttttt...",
    "...VVVyyVVV...",
    "tUUUUUUUUUUUUt",
    ".VVUUUUUUUUVfr",
    ".s34KK343KK4s.",
    "3s3KJwEEwJK3s3",
    "5s4fEFEVEEf353",
    ".4s776aa677535",
    ".5s77777777353",
    "..s87777788535",
    "....UUyyUU.35r",
    "...8888888r3r.",
    "....aA..Aa....",
    "...UUU..UUU...",
    "...VVV..VVV...",
};
static const char *const HERO_DOWN_B[] = {
    ".....tttt.....",
    "....tttttt....",
    "....tTttTt....",
    "...tttttttt...",
    "...VVVyyVVV...",
    "tUUUUUUUUUUUUt",
    ".VVUUUUUUUUVfr",
    ".s34KK343KK4s.",
    "3s3KJwEEwJK3s3",
    "5s4fEFEVEEf353",
    ".4s776aa677535",
    ".5s77777777353",
    "..s87777788535",
    "....UUyyUU.35r",
    "...8888888r3r.",
    "...aA...UUU...",
    "..UUU...VVV...",
    "..VVV.........",
};
static const char *const HERO_DOWN_C[] = {
    ".....tttt.....",
    "....tttttt....",
    "....tTttTt....",
    "...tttttttt...",
    "...VVVyyVVV...",
    "tUUUUUUUUUUUUt",
    ".VVUUUUUUUUVfr",
    ".s34KK343KK4s.",
    "3s3KJwEEwJK3s3",
    "5s4fEFEVEEf353",
    ".4s776aa677535",
    ".5s77777777353",
    "..s87777788535",
    "....UUyyUU.35r",
    "...8888888r3r.",
    ".....aAAa.....",
    "....UUUUUU....",
    "....VVVVVV....",
};
/* passo alternado: perna oposta a do quadro B */
static const char *const HERO_DOWN_D[] = {
    ".....tttt.....",
    "....tttttt....",
    "....tTttTt....",
    "...tttttttt...",
    "...VVVyyVVV...",
    "tUUUUUUUUUUUUt",
    ".VVUUUUUUUUVfr",
    ".s34KK343KK4s.",
    "3s3KJwEEwJK3s3",
    "5s4fEFEVEEf353",
    ".4s776aa677535",
    ".5s77777777353",
    "..s87777788535",
    "....UUyyUU.35r",
    "...8888888r3r.",
    "...UUU...Aa...",
    "...VVV...UUU..",
    ".........VVV..",
};
static const char *const HERO_UP_A[] = {
    ".....tttt.....",
    "....tttttt....",
    "....tTttTt....",
    "...tttttttt...",
    "...VVVyyVVV...",
    "tUUUUUUUUUUUUt",
    ".VVUUUUUUUUVfr",
    ".s3333333333s.",
    "4sF433333334s4",
    "54533333333545",
    ".4s77353577s4.",
    ".5s775353nm85.",
    "..s7m3535m88s.",
    "....U5353U....",
    "...88r35r88...",
    "....aA..Aa....",
    "...UUU..UUU...",
    "...VVV..VVV...",
};
static const char *const HERO_UP_B[] = {
    ".....tttt.....",
    "....tttttt....",
    "....tTttTt....",
    "...tttttttt...",
    "...VVVyyVVV...",
    "tUUUUUUUUUUUUt",
    ".VVUUUUUUUUVfr",
    ".s3333333333s.",
    "4sF433333334s4",
    "54533333333545",
    ".4s77353577s4.",
    ".5s775353nm85.",
    "..s7m3535m88s.",
    "....U5353U....",
    "...88r35r88...",
    "...aA...UUU...",
    "..UUU...VVV...",
    "..VVV.........",
};
static const char *const HERO_UP_C[] = {
    ".....tttt.....",
    "....tttttt....",
    "....tTttTt....",
    "...tttttttt...",
    "...VVVyyVVV...",
    "tUUUUUUUUUUUUt",
    ".VVUUUUUUUUVfr",
    ".s3333333333s.",
    "4sF433333334s4",
    "54533333333545",
    ".4s77353577s4.",
    ".5s775353nm85.",
    "..s7m3535m88s.",
    "....U5353U....",
    "...88r35r88...",
    ".....aAAa.....",
    "....UUUUUU....",
    "....VVVVVV....",
};
/* passo alternado: perna oposta a do quadro B */
static const char *const HERO_UP_D[] = {
    ".....tttt.....",
    "....tttttt....",
    "....tTttTt....",
    "...tttttttt...",
    "...VVVyyVVV...",
    "tUUUUUUUUUUUUt",
    ".VVUUUUUUUUVfr",
    ".s3333333333s.",
    "4sF433333334s4",
    "54533333333545",
    ".4s77353577s4.",
    ".5s775353nm85.",
    "..s7m3535m88s.",
    "....U5353U....",
    "...88r35r88...",
    "...UUU...Aa...",
    "...VVV...UUU..",
    ".........VVV..",
};
static const char *const HERO_SIDE_A[] = {
    ".....tttt.....",
    "....tttttt....",
    "....tTttTt....",
    "...tttttttt...",
    "...VVVyyVVV...",
    "tUUUUUUUUUUUUt",
    ".frUUUUUUUUVV.",
    "..3334343K43..",
    "35333EEEJwKs..",
    "53433EfEEVF...",
    "35.76aa778s...",
    "53.76aa778s...",
    "3558777778s...",
    "53r.UUyyUU....",
    ".5r8888888....",
    ".r..aA.Aa.....",
    "...UUU.UUU....",
    "...VVV.VVV....",
};
static const char *const HERO_SIDE_B[] = {
    ".....tttt.....",
    "....tttttt....",
    "....tTttTt....",
    "...tttttttt...",
    "...VVVyyVVV...",
    "tUUUUUUUUUUUUt",
    ".frUUUUUUUUVV.",
    "..3334343K43..",
    "35333EEEJwKs..",
    "53433EfEEVF...",
    "35.76aa778s...",
    "53.76aa778s...",
    "3558777778s...",
    "53r.UUyyUU....",
    ".5r8888888....",
    ".r.UUU...Aa...",
    "...VVV...UUU..",
    ".........VVV..",
};
static const char *const HERO_SIDE_C[] = {
    ".....tttt.....",
    "....tttttt....",
    "....tTttTt....",
    "...tttttttt...",
    "...VVVyyVVV...",
    "tUUUUUUUUUUUUt",
    ".frUUUUUUUUVV.",
    "..3334343K43..",
    "35333EEEJwKs..",
    "53433EfEEVF...",
    "35.76aa778s...",
    "53.76aa778s...",
    "3558777778s...",
    "53r.UUyyUU....",
    ".5r8888888....",
    ".r...aAAa.....",
    "....UUUUUU....",
    "....VVVVVV....",
};
/* passo alternado: perna oposta a do quadro B */
static const char *const HERO_SIDE_D[] = {
    ".....tttt.....",
    "....tttttt....",
    "....tTttTt....",
    "...tttttttt...",
    "...VVVyyVVV...",
    "tUUUUUUUUUUUUt",
    ".frUUUUUUUUVV.",
    "..3334343K43..",
    "35333EEEJwKs..",
    "53433EfEEVF...",
    "35.76aa778s...",
    "53.76aa778s...",
    "3558777778s...",
    "53r.UUyyUU....",
    ".5r8888888....",
    ".r.aA...UUU...",
    "..UUU...VVV...",
    "..VVV.........",
};
/* escudo (7x8): prata ou dourado (reforcado) */
static void draw_shield(int cx, int cy, int level) { /*0 normal 1 aco/dourado 2 espelhado*/
    static const char *const MAP[] = {
        ".kkkkkkk.", "kmmmmmmmk", "kmnnnnnmk", "kmnynynmk",
        "kmnyyynmk", "kmmynymmk", ".kmmmmmk.", ".kmmmmmk.",
        "..kmmmk..", "...kkk...",
    };
    int r, c;
    for (r = 0; r < 10; r++) for (c = 0; c < 9; c++) {
        char ch = MAP[r][c];
        unsigned int col;
        if (ch == '.') continue;
        if (ch == 'k') col = COL_OUTLINE;
        else if (level >= 2) /* espelhado: prata/ciano reflexivo */
            col = ch == 'n' ? COL_WHITE : ch == 'y' ? COL_CYAN : C(168,216,240);
        else if (level == 1) /* reforcado: friso dourado, gema verde */
            col = ch == 'n' ? C(29,78,158) : ch == 'y' ? C(0,228,54) : COL_GOLD;
        else /* normal web: campo azul, friso prata, losango dourado */
            col = ch == 'n' ? C(42,99,196) : ch == 'y' ? COL_GOLD : C(201,212,242);
        px(cx - 4 + c, cy - 5 + r, col);
    }
    px(cx - 2, cy - 3, COL_WHITE);
    if (level >= 2) { int gx = cx - 3 + ((g.frame / 3) % 7);
        line(gx, cy + 3, gx - 2, cy - 3, COL_WHITE); }
}
/* espada: lamina GROSSA de aco claro (5px c/ contorno), fio branco
 * brilhante, sulco central, ponta afilada, guarda dourada larga com
 * gema, cabo enrolado. len maior = Espada Longa proporcional. */
static void draw_blade_w(int cx, int cy, double ang, int len, unsigned int glow, int thick) {
    int i, k;
    double ca = cos(ang), sa = sin(ang);
    double nx = -sa, ny = ca;
    int hx = cx + (int)(ca * 5), hy = cy + (int)(sa * 5);
    int glint = 6 + (g.frame * 2) % (len > 8 ? len - 6 : 1);
    for (i = 5; i <= len; i++) {
        int X = cx + (int)(ca * i), Y = cy + (int)(sa * i);
        /* grossa no golpe (7px c/ contorno), afilando so na ponta */
        int half = thick ? (i >= len - 2 ? 1 : i >= len - 5 ? 2 : 3)
                         : (i >= len - 1 ? 1 : 2);
        for (k = -half; k <= half; k++) {
            unsigned int col;
            int X2 = X + (int)(nx * k + (nx * k > 0 ? 0.5 : -0.5));
            int Y2 = Y + (int)(ny * k + (ny * k > 0 ? 0.5 : -0.5));
            if (k == -half || k == half) col = C(38,48,84);       /* contorno */
            else if (k == 0) col = i == glint ? COL_WHITE : C(240,248,255);
            else if (k == -1) col = C(220,238,255);               /* fio */
            else if (k < 0) col = C(196,220,248);                 /* luz */
            else if (k == 1) col = C(170,198,232);
            else col = C(140,168,208);                            /* sombra */
            px(X2, Y2, col);
        }
        if (glow && i % 3 == 0) {
            px(X + (int)(nx * 3), Y + (int)(ny * 3), glow);
            px(X - (int)(nx * 3), Y - (int)(ny * 3), glow);
        }
        if (i == glint) { /* faisca correndo pela lamina */
            px(X, Y - 3, COL_WHITE); px(X, Y + 3, COL_GOLD_L);
            px(X - 3, Y, COL_WHITE); px(X + 3, Y, COL_GOLD_L);
        }
    }
    /* ponta */
    px(cx + (int)(ca * (len + 1)), cy + (int)(sa * (len + 1)), COL_WHITE);
    px(cx + (int)(ca * (len + 2)), cy + (int)(sa * (len + 2)), C(220,238,255));
    /* guarda dourada larga, pontas curvadas p/ frente, gema vermelha */
    for (k = -4; k <= 4; k++) {
        int gx = hx + (int)(nx * k + (nx * k > 0 ? 0.5 : -0.5));
        int gy = hy + (int)(ny * k + (ny * k > 0 ? 0.5 : -0.5));
        int curve = (k == -4 || k == 4) ? 2 : (k == -3 || k == 3) ? 1 : 0;
        gx += (int)(ca * curve); gy += (int)(sa * curve);
        px(gx, gy, k == 0 ? COL_RED : COL_GOLD);
        px(gx - (int)ca, gy - (int)sa, k == 0 ? COL_RED_D : COL_GOLD_D);
        if (k == -4 || k == 4) px(gx, gy, COL_GOLD_L);
    }
    /* cabo enrolado + pomo dourado */
    line(cx, cy, hx, hy, C(96,60,32));
    px(cx + (int)(ca * 2), cy + (int)(sa * 2), C(150,100,55));
    px(cx + (int)(ca * 3) + (int)nx, cy + (int)(sa * 3) + (int)ny, C(150,100,55));
    disc(cx, cy, 1, COL_GOLD); px(cx, cy, COL_GOLD_L);
}
static void draw_blade(int cx, int cy, double ang, int len, unsigned int glow) {
    draw_blade_w(cx, cy, ang, len, glow, 0);
}

/* bumerangue de verdade: duas asas de madeira em V (curvas), pontas
 * pintadas de vermelho, girando no voo. Pequeno e reconhecivel. */
static void draw_boomerang_v(int cx, int cy, double ang) {
    int wing, i;
    for (wing = 0; wing < 2; wing++) {
        double a = ang + wing * 2.0;            /* abertura do V ~115 graus */
        for (i = 0; i <= 6; i++) {
            double bend = i * i * 0.012;        /* asa levemente curva */
            double aa = a + (wing ? -bend : bend);
            int X = cx + (int)(cos(aa) * i);
            int Y = cy + (int)(sin(aa) * i * 0.92);
            unsigned int col = i >= 5 ? COL_RED :      /* ponta pintada */
                               i == 0 ? C(160,105,55) : C(190,130,70);
            disc(X, Y, 1, COL_OUTLINE);
            px(X, Y, col);
            if (i >= 2 && i <= 4) px(X, Y - 1, C(225,170,105)); /* luz */
        }
    }
    px(cx, cy, C(160,105,55));
}
/* arco de corte: leque em camadas com rastro que apaga, borda externa
 * branca brilhante, miolo azul/dourado em dither e faiscas na ponta */
static void draw_slash_arc(int cx, int cy, double base_ang, double sweep,
                           unsigned int col, int r_out) {
    int i, r;
    /* SEM achatamento vertical: o arco tem o MESMO raio nas 4
     * direcoes (antes sin*0.88 encolhia o golpe p/ cima/baixo). */
    for (i = 0; i <= 26; i++) {
        double a = base_ang + sweep * i / 26.0;
        int age = 26 - i;                 /* 0 = borda viva do corte */
        for (r = 8; r <= r_out; r++) {
            int X = cx + (int)(cos(a) * r), Y = cy + (int)(sin(a) * r);
            if (r >= r_out - 1) {         /* fio externo brilhante, grosso */
                if (age < 22) px(X, Y, age < 7 ? COL_WHITE : col);
            } else if (r >= r_out - 6) {  /* corpo do leque */
                if (age < 13 || ((X + Y + age) & 1) == 0)
                    px(X, Y, age < 6 ? tint(col, 1, 2) : col);
            } else if (r >= 12) {         /* rastro interno apagando */
                if (((X + Y) & (age < 14 ? 1 : 3)) == 0)
                    px(X, Y, shade(col, 2, 3));
            } else if (((X - Y) & 3) == 0) {
                px(X, Y, shade(col, 1, 2));
            }
        }
        /* faiscas soltando da ponta do arco */
        if (i % 4 == 2 && age < 20) {
            int X = cx + (int)(cos(a) * (r_out + 1));
            int Y = cy + (int)(sin(a) * (r_out + 1));
            px(X, Y, COL_WHITE);
            px(X + (i & 1 ? 1 : -1), Y - 1, COL_GOLD_L);
            px(X, Y + 1, col);
        }
    }
}
/* faiscas de impacto: estrela no ponto atingido, igual nas 4 direcoes */
static void draw_impact_sparks(int cx, int cy, int rad, unsigned int col) {
    int i;
    for (i = 0; i < 8; i++) {
        double a = i * 0.785 + 0.39;
        int X = cx + (int)(cos(a) * rad), Y = cy + (int)(sin(a) * rad);
        line(cx + (int)(cos(a) * (rad / 3)), cy + (int)(sin(a) * (rad / 3)),
             X, Y, i & 1 ? COL_GOLD_L : COL_WHITE);
        px(X, Y, col);
    }
    px(cx, cy, COL_WHITE);
}
static double dir_angle(int dir) { /* 0 baixo 1 cima 2 esq 3 dir */
    switch (dir) {
    case 1: return -1.5708;
    case 2: return 3.1416;
    case 3: return 0.0;
    default: return 1.5708;
    }
}

/* sprite em faixas: cada linha desloca xoff[r] (balanco do chapeu,
 * inclinacao do tronco no ataque/dash/empurrao, tremor de dano) */
static void spr_bands(int x, int y, const char *const *rows, int n, int flip,
                      unsigned int outline, unsigned int tint_c, int dither,
                      const int *xoff, int clip_rows) {
    int r, c, w = spr_w(rows, n), pass;
    pal_hero_skin = 1; /* spr_bands so desenha a Sofia */
    if (clip_rows <= 0 || clip_rows > n) clip_rows = n;
    for (pass = outline ? 0 : 1; pass < 2; pass++) {
        static const int OX[4] = {1,-1,0,0}, OY[4] = {0,0,1,-1};
        int dirs = pass == 0 ? 4 : 1, d;
        for (d = 0; d < dirs; d++)
        for (r = 0; r < clip_rows; r++) {
            const char *row = rows[r];
            for (c = 0; row[c]; c++) {
                int X, Y;
                if (row[c] == '.') continue;
                X = x + (flip ? (w - 1 - c) : c) + xoff[r];
                Y = y + r;
                if (pass == 0) px(X + OX[d], Y + OY[d], outline);
                else {
                    if (dither && ((X + Y) & 1)) continue;
                    px(X, Y, tint_c ? tint_c : pal(row[c]));
                }
            }
        }
    }
    pal_hero_skin = 0;
}
/* braco: manga verde + maozinha, ligando ombro a empunhadura.
 * skin/skin_l explicitos: heroi pardo meio claro, NPCs como antes. */
static void draw_arm_skin(int sx, int sy, int hx, int hy,
                          unsigned int skin, unsigned int skin_l) {
    int i, steps = 8;
    for (i = 0; i <= steps; i++) {
        int X = sx + (hx - sx) * i / steps;
        int Y = sy + (hy - sy) * i / steps;
        unsigned int col = i < 3 ? C(87,179,104) : skin;
        px(X, Y - 1, COL_OUT_SOFT); px(X, Y + 1, COL_OUT_SOFT);
        px(X - 1, Y, COL_OUT_SOFT); px(X + 1, Y, COL_OUT_SOFT);
        px(X, Y, col);
        if (i < 3) px(X, Y, C(47,125,79));
    }
    disc(hx, hy, 1, skin); px(hx, hy, skin_l);
}
static void draw_arm(int sx, int sy, int hx, int hy) { /* NPCs */
    draw_arm_skin(sx, sy, hx, hy, COL_SKIN, C(255,220,190));
}
static void draw_hero_arm(int sx, int sy, int hx, int hy) {
    draw_arm_skin(sx, sy, hx, hy, COL_HERO_SKIN, COL_HERO_SKIN_L);
}
static int hero_in_water;
static char grid_at(int tx, int ty);
static int hero_ghost; /* piscar de invencibilidade em xadrez */
static void draw_hero(int cx, int cy, int dir, int moving, int frame,
                      int tint_flash) {
    const char *const *map;
    int flip = 0, bob = 0, r, xoff[HERO_H];
    int phase = (frame / 5) & 3;             /* ciclo de andar 4 quadros */
    int sway = phase == 0 ? -1 : phase == 2 ? 1 : 0;
    int lean_x = 0, crouch = 0;
    int spin_dir = dir;
    for (r = 0; r < HERO_H; r++) xoff[r] = 0;
    if (g.spin_t > 0) {                       /* corpo rodando no giro */
        static const int SD[4] = {0, 3, 1, 2};
        spin_dir = SD[(g.frame / 3) & 3];
        bob = ((g.frame / 3) & 1) ? -1 : 0;
    }
    /* andar: passo B / passagem C / passo D (perna oposta) / C.
     * Antes era A/C/B/C simetrico: nao dava p/ ler a passada. */
    switch (spin_dir) {
    case 1:  map = !moving ? HERO_UP_A :
                 phase == 0 ? HERO_UP_B : phase == 2 ? HERO_UP_D : HERO_UP_C;
             break;
    case 2:  map = !moving ? HERO_SIDE_A :
                 phase == 0 ? HERO_SIDE_B : phase == 2 ? HERO_SIDE_D : HERO_SIDE_C;
             flip = 1; break;
    case 3:  map = !moving ? HERO_SIDE_A :
                 phase == 0 ? HERO_SIDE_B : phase == 2 ? HERO_SIDE_D : HERO_SIDE_C;
             break;
    default: map = !moving ? HERO_DOWN_A :
                 phase == 0 ? HERO_DOWN_B : phase == 2 ? HERO_DOWN_D : HERO_DOWN_C;
             break;
    }
    /* golpe: pes plantados em base larga (corpo inteiro no ataque) */
    if (g.atk_t > 0 && g.spin_t <= 0 && g.roll_t <= 0)
        map = dir == 1 ? HERO_UP_B : (dir == 2 || dir == 3) ? HERO_SIDE_B
                                                           : HERO_DOWN_B;
    if (moving && g.spin_t <= 0) {
        bob = (phase & 1) ? -1 : 0;           /* sobe na passagem, desce no passo */
        for (r = 0; r < 3; r++) xoff[r] = sway;        /* copa do chapeu */
        for (r = 3; r < 7; r++) xoff[r] = sway;        /* aba acompanha */
        if (phase == 1 || phase == 3) xoff[0] = xoff[1] = sway ? sway : 1;
        for (r = 7; r < 10; r++) xoff[r] = sway / 2;   /* cabeca */
        for (r = 10; r < 15; r++) xoff[r] = -sway;     /* tronco contra-balanca */
    } else if (g.spin_t <= 0) {
        bob = ((g.frame / 26) & 1) ? 0 : -1;  /* idle respirando */
        if (((g.frame / 52) & 1)) xoff[0] = xoff[1] = 1; /* aba do chapeu */
    }
    /* ataque DESCENDENTE (v10): levanta a espada acima da cabeca
     * (corpo estica, bob sobe) e desce cortando (tronco inclina
     * p/ frente e agacha um pouco no fim do golpe) */
    if (g.atk_t > 0) {
        /* Golpe de cima p/ baixo com o CORPO INTEIRO, mesma amplitude
         * nas 4 direcoes (p/ cima nao encolhe): ergue esticando e
         * torcendo p/ tras, desce girando o tronco atraves do corte
         * e agacha no impacto. s = sentido do giro do arco. */
        double p = (12 - g.atk_t) / 12.0;
        int sgn = (dir == 0 || dir == 3) ? 1 : -1;
        if (p < 0.25) {                 /* erguendo acima da cabeca */
            bob -= 2;                   /* corpo estica p/ cima */
            crouch = 0;
            for (r = 0; r < 12; r++)
                xoff[r] += -sgn * (12 - r) / 5;   /* tronco torce p/ tras */
            xoff[0] += -sgn; xoff[1] += -sgn;     /* chapeu atrasa */
        } else {                        /* descendo o arco */
            double amt = sin((p - 0.25) / 0.75 * 3.1416);
            int twist = (int)(amt * 2.0 + 0.5);   /* 0..2 */
            if (dir == 3) lean_x = twist;
            else if (dir == 2) lean_x = -twist;
            for (r = 0; r < 15; r++)
                xoff[r] += sgn * twist * (12 - r) / 6
                         + lean_x * (12 - r) / 12;
            for (r = 15; r < HERO_H; r++) xoff[r] += -sgn * (twist > 0);
            bob += 1 + (twist > 1);     /* desce junto, igual p/ cima */
            crouch = 1;
        }
    }
    /* rolamento (R): corpo enrola girando, chapeu acompanha atras */
    if (g.roll_t > 0) {
        static const int RD[4] = {0, 3, 1, 2};
        int rp = ((16 - g.roll_t) / 2) & 3;  /* giro do corpo */
        spin_dir = RD[rp & 3];
        if (g.roll_vx < -20) spin_dir = RD[(4 - rp) & 3];
        bob = (rp == 1 || rp == 2) ? -2 : 1;
        crouch = (rp == 0 || rp == 3) ? 2 : 0;
        for (r = 0; r < 7; r++) xoff[r] += (g.roll_vx > 20) ? -2 :
                                           (g.roll_vx < -20) ? 2 : 0;
    }
    /* defendendo (L): corpo firmado atras do escudo */
    if (g.defending) {
        crouch = 1;
        for (r = 0; r < 12; r++) xoff[r] += (dir == 3) ? -1 :
                                            (dir == 2) ? 1 : 0;
    }
    /* carga do giro: agacha, treme de esforco, inclina p/ tras */
    if (g.charge_t > 0) {
        crouch = 1;
        for (r = 0; r < 12; r++)
            xoff[r] += ((g.frame & 1) ? 1 : -1) * (g.charge_t > 24 ? 1 : 0);
    }
    /* dash: corpo inclinado p/ frente da corrida */
    if (g.dash_t > 0) {
        int dxn = g.dash_vx > 20 ? 1 : g.dash_vx < -20 ? -1 : 0;
        for (r = 0; r < HERO_H; r++) xoff[r] += dxn * (HERO_H - r) / 6;
        bob = -1;
    }
    /* empurrando caixa: inclinado, bracos p/ frente, esforco ritmado */
    if (g.push_t > 0) {
        int push_bob = ((g.frame / 7) & 1) ? 1 : 0;
        if (dir == 3) for (r = 0; r < 13; r++) xoff[r] += 2 - r / 7;
        if (dir == 2) for (r = 0; r < 13; r++) xoff[r] -= 2 - r / 7;
        bob += push_bob;
        crouch = dir == 0 ? 1 : 0;
    }
    /* dano: tremor e recuo */
    if (g.hurt_t > 0)
        for (r = 0; r < HERO_H; r++) xoff[r] += (g.frame & 1) ? 1 : -1;
    /* comemoracao na faixinha do bau: pulinho */
    if (g.mode == MODE_REWARD && g.reward_power >= 100 && g.mode_t < 24)
        bob -= (g.mode_t / 6) & 1 ? 2 : 0;
    if (g.roll_t > 0) {                 /* sprite gira junto */
        switch (spin_dir) {
        case 1: map = HERO_UP_A; flip = 0; break;
        case 2: map = HERO_SIDE_B; flip = 1; break;
        case 3: map = HERO_SIDE_B; flip = 0; break;
        default: map = HERO_DOWN_B; flip = 0; break;
        }
    }
    shadow_ellipse(cx, cy + 7, 7);
    /* poeira leve nos pes a cada passada (quadros de passo) */
    if (moving && !hero_in_water && !tint_flash && g.roll_t <= 0 &&
        g.dash_t <= 0 && (phase == 0 || phase == 2)) {
        static const int FDX2[4] = {0, 0, -1, 1}, FDY2[4] = {1, -1, 0, 0};
        int foot = phase == 0 ? -1 : 1;
        int fx = cx + foot * 4 - FDX2[dir] * 5;
        int fy = cy + 7 - FDY2[dir] * 3;
        int k;
        for (k = 0; k < 4; k++) {
            int X = fx + (k - 1) * 2 + ((frame / 5 + k) & 1);
            int Y = fy - (k == 1 || k == 2 ? 1 : 0);
            px(X, Y, mix(getpx(X, Y), C(226,210,178), 2, 3));
            if (k < 2) px(X, Y + 1, mix(getpx(X, Y + 1), C(190,170,140), 1, 3));
        }
    }
    /* capa do vento atras do heroi, ondulando (rastro no dash) */
    if (g.has_item[ITEM_CAPE] && !tint_flash) {
        int fl = ((frame / 5) & 1), back = dir == 2 ? 1 : dir == 3 ? -1 : 0;
        int cw = g.dash_t > 0 ? 8 : 5, i2;
        for (i2 = 0; i2 < cw; i2++) {
            int yy = cy - 2 + bob + i2;
            int ext = 3 + (i2 > 3 ? 1 : 0) + (g.dash_t > 0 ? i2 / 2 : 0);
            if (back) rect(back > 0 ? cx + 3 : cx - 3 - ext, yy, ext, 1,
                           i2 & 1 ? C(29,78,158) : C(41,173,255));
            else rect(cx - ext + fl, yy, ext * 2 - fl, 1,
                      i2 & 1 ? C(29,78,158) : C(41,173,255));
        }
        px(cx - 4 + fl, cy + 3 + bob, COL_CYAN); px(cx + 4 - fl, cy + 3 + bob, COL_CYAN);
    }
    /* capa da invisibilidade vestida (selecionada): violeta em
     * xadrez translucido atras; ativa, o fantasma de draw_player
     * mistura o heroi inteiro (chapeu incluso) com o fundo */
    if (g.has_item[ITEM_INVIS_CAPE] && g.selected == ITEM_INVIS_CAPE &&
        !tint_flash) {
        int fl = ((frame / 5) & 1), back = dir == 2 ? 1 : dir == 3 ? -1 : 0;
        int i2, j2;
        for (i2 = 0; i2 < 7; i2++) {
            int yy = cy - 3 + bob + i2;
            int ext = 4 + (i2 > 3 ? 1 : 0);
            int x0 = back > 0 ? cx + 3 : back < 0 ? cx - 3 - ext
                                                  : cx - ext + fl;
            int x1 = back ? x0 + ext : cx + ext - fl;
            for (j2 = x0; j2 < x1; j2++)
                if (((j2 + yy) & 1) == 0)
                    px(j2, yy, i2 & 1 ? COL_INVIS_D : COL_INVIS);
        }
        px(cx - 4 + fl, cy + 4 + bob, COL_WHITE);
        px(cx + 4 - fl, cy + 4 + bob, COL_INVIS);
    }
    if (g.roll_t > 0) {
        /* encolhido rolando: sprite comprimido + poeira atras */
        int rp = ((16 - g.roll_t) / 2) & 3;
        int clip = (rp == 1 || rp == 2) ? 13 : 15;
        int back = g.roll_vx > 20 ? -1 : g.roll_vx < -20 ? 1 : 0;
        int backy = g.roll_vy > 20 ? -1 : g.roll_vy < -20 ? 1 : 0;
        int k;
        for (k = 0; k < 5; k++) {
            int dxp = cx + back * (7 + k * 3) + ((k & 1) ? 2 : -2);
            int dyp = cy + 4 + backy * (4 + k * 2) - (k & 1);
            disc(dxp, dyp, k < 2 ? 2 : 1, k & 1 ? C(216,200,168) : C(190,170,140));
        }
        spr_bands(cx - 7, cy - 8 + bob, map, HERO_H, flip, COL_OUT_SOFT,
                  tint_flash ? COL_WHITE : 0, hero_ghost, xoff, clip);
    } else {
        spr_bands(cx - 7, cy - 11 + bob + crouch, map, HERO_H, flip, COL_OUT_SOFT,
                  tint_flash ? COL_WHITE : 0, hero_ghost, xoff,
                  hero_in_water ? 15 : HERO_H);
    }
    /* expressao (v9): base determinada; sorriso so comemorando,
     * esforco no dano/carga/empurrao. Sprite 14x18 em cx-7:
     * olhos de frente nas colunas 4-5 e 8-9 (linha 8), boca na
     * linha 9; de perfil, olho nas colunas 8-9 (espelhado). */
    if (!tint_flash && !hero_ghost && spin_dir != 1) {
        int fy = cy - 11 + bob + crouch;
        int celebrating = (g.mode == MODE_REWARD);
        int effort = (g.hurt_t > 0 || g.charge_t > 0 || g.push_t > 0 || g.atk_t > 0);
        if (spin_dir == 0) {
            int mx = cx + xoff[9];
            if (celebrating) {          /* sorrisinho de vitoria */
                rect(mx - 1, fy + 9, 3, 1, COL_HERO_SKIN_L);
                px(mx - 1, fy + 9, C(74,46,26)); px(mx, fy + 10, C(74,46,26));
                px(mx + 1, fy + 9, C(74,46,26));
            } else if (effort) {        /* dentes cerrados */
                rect(mx - 1, fy + 9, 3, 1, COL_WHITE);
                px(mx, fy + 9, C(74,46,26));
                if (g.hurt_t > 0) {     /* olhos apertados de dor */
                    rect(cx - 3 + xoff[8], fy + 8, 2, 1, C(61,43,43));
                    rect(cx + 1 + xoff[8], fy + 8, 2, 1, C(61,43,43));
                }
            }
        } else {                        /* perfil */
            int sgn = spin_dir == 3 ? 1 : -1;
            int mx = cx + sgn * 2 + xoff[9];
            if (celebrating) {
                px(mx, fy + 9, COL_HERO_SKIN_L);
                px(mx - sgn, fy + 9, C(74,46,26));
                px(mx, fy + 8, C(74,46,26));
            } else if (effort) {
                px(mx, fy + 9, COL_WHITE);
                if (g.hurt_t > 0) {
                    int ex = spin_dir == 3 ? cx + 1 + xoff[8] : cx - 2 + xoff[8];
                    rect(ex, fy + 8, 2, 1, C(61,43,43));
                }
            }
        }
    }
    /* idle piscando (olhinhos fecham de vez em quando) */
    if (!moving && !tint_flash && !hero_ghost && g.atk_t <= 0 &&
        g.spin_t <= 0 && g.hurt_t <= 0 && (g.frame % 190) > 182) {
        int ey = cy - 11 + bob + crouch + 8;
        if (spin_dir == 0) {
            rect(cx - 3, ey, 2, 1, C(90,60,40));
            rect(cx + 1, ey, 2, 1, C(90,60,40));
        } else if (spin_dir == 2 || spin_dir == 3) {
            int ex = spin_dir == 3 ? cx + 1 : cx - 2;
            rect(ex, ey, 2, 1, C(90,60,40));
        }
    }
    /* agua rasa: ondinhas em volta das perninhas */
    if (hero_in_water && !tint_flash) {
        int rr = 5 + ((g.frame / 9) & 1) * 2;
        ring(cx, cy + 6, rr, C(191,234,255));
        px(cx - rr - 2, cy + 6, COL_WHITE); px(cx + rr + 2, cy + 6, COL_WHITE);
    }
    /* bracos empurrando a caixa */
    if (g.push_t > 0 && !tint_flash && !hero_ghost) {
        int fx = dir == 3 ? 9 : dir == 2 ? -9 : 0;
        int fy = dir == 0 ? 7 : dir == 1 ? -7 : 1;
        draw_hero_arm(cx - 4, cy + 1 + bob, cx + fx - 3, cy + fy + bob);
        draw_hero_arm(cx + 4, cy + 1 + bob, cx + fx + 3, cy + fy + bob);
    }
    /* botas de gelo: cano ciano + laminas */
    if (g.has_item[ITEM_ICE_BOOTS] && !tint_flash && !hero_ghost &&
        !hero_in_water) {
        rect(cx - 3, cy + 4 + bob, 2, 3, C(90,169,230));
        rect(cx + 1, cy + 4 + bob, 2, 3, C(90,169,230));
        rect(cx - 4, cy + 7 + bob, 4, 1, COL_WHITE);
        rect(cx + 1, cy + 7 + bob, 4, 1, COL_WHITE);
        if (((frame / 8) & 1)) px(cx - 4, cy + 5 + bob, COL_CYAN);
    }
    /* Pele de Vidro pronta: brilho facetado sutil */
    if ((g.powers & 64) && g.glass_cd == 0 && !tint_flash &&
        ((g.frame / 14) % 3) == 0) {
        px(cx - 8, cy - 6, COL_WHITE); px(cx + 8, cy - 2, C(191,234,255));
        px(cx + 7, cy + 4, COL_WHITE); px(cx - 8, cy + 2, C(191,234,255));
    }
    /* defendendo (L): escudo levantado NA FRENTE, com arco de guarda */
    if (g.defending && !tint_flash && !hero_ghost) {
        static const int FDX[4] = {0, 0, -1, 1}, FDY[4] = {1, -1, 0, 0};
        int sx = cx + FDX[dir] * 8, sy = cy + FDY[dir] * 5 + bob;
        int lvl = g.shield_level > (g.shield_reinforced?1:0) ? g.shield_level : (g.shield_reinforced?1:0);
        draw_hero_arm(cx - 3, cy + 1 + bob, sx - 2, sy + 2);
        draw_hero_arm(cx + 3, cy + 1 + bob, sx + 2, sy + 2);
        draw_shield(sx, sy, lvl);
        /* brilho de guarda nas bordas do escudo */
        px(sx - 5, sy - 4, COL_WHITE); px(sx + 5, sy - 4, COL_WHITE);
        px(sx - 5, sy + 3, C(191,234,255)); px(sx + 5, sy + 3, C(191,234,255));
        if ((g.frame / 10) & 1) px(sx, sy - 7, COL_GOLD_L);
    }
    /* bracos balancando ao andar, opostos as pernas (passo marcado) */
    if (moving && !tint_flash && !hero_ghost && g.atk_t <= 0 &&
        g.spin_t <= 0 && g.roll_t <= 0 && !g.defending &&
        g.push_t <= 0 && g.charge_t <= 0 && g.dash_t <= 0) {
        int swing = phase == 0 ? 3 : phase == 2 ? -3 : 0;
        if (dir == 0 || dir == 1) {
            draw_hero_arm(cx - 4, cy + bob, cx - 8, cy + 4 + bob + swing);
            draw_hero_arm(cx + 4, cy + bob, cx + 8, cy + 4 + bob - swing);
        } else {
            int sgn = dir == 3 ? 1 : -1;
            draw_hero_arm(cx - sgn * 2, cy + bob,
                          cx - sgn * 6 + swing * sgn, cy + 4 + bob);
            draw_hero_arm(cx + sgn * 2, cy + bob,
                          cx + sgn * 6 - swing * sgn, cy + 5 + bob);
        }
    }
    /* escudo na lateral (some durante o corte p/ o braco aparecer) */
    if (!tint_flash && !hero_ghost && g.atk_t <= 0 && g.spin_t <= 0 &&
        !g.defending && g.roll_t <= 0) {
        int sx = cx, sy = cy + 1 + bob;
        if (spin_dir == 0) { sx = cx - 8; sy = cy + 2 + bob; }
        if (spin_dir == 1) { sx = cx + 8; sy = cy + 1 + bob; }
        if (spin_dir == 2) { sx = cx - 9; }
        if (spin_dir == 3) { sx = cx + 9; }
        draw_shield(sx, sy, g.shield_level > (g.shield_reinforced?1:0) ? g.shield_level : (g.shield_reinforced?1:0));
    }
}
static void draw_hook_chain(int cx, int cy) {
    int hx, hy, i, steps;
    if (g.hook_t <= 0) return;
    hx = (int)(g.hook_x + 0.5f); hy = (int)(g.hook_y + 0.5f);
    steps = 24;
    for (i = 0; i <= steps; i++) { /* corrente: elos alternados */
        int X = cx + (hx - cx) * i / steps, Y = cy + (hy - cy) * i / steps;
        px(X, Y, i & 1 ? C(194,195,199) : C(90,96,120));
        if ((i & 3) == 0) px(X, Y - 1, COL_WHITE);
    }
    /* garra presa/aberta */
    disc(hx, hy, 2, C(194,195,199)); px(hx, hy, COL_GOLD);
    line(hx, hy, hx - 4, hy - 3, C(230,235,255));
    line(hx, hy, hx + 4, hy - 3, C(230,235,255));
    line(hx, hy, hx - 4, hy + 3, C(150,160,182));
    line(hx, hy, hx + 4, hy + 3, C(150,160,182));
    if ((g.frame / 6) & 1) px(hx, hy - 4, COL_WHITE);
}
static void draw_player(void) {
    int cx = (int)(g.px + 0.5f), cy = (int)(g.py + 0.5f);
    int i, blade_len = g.sword_level > 0 ? 22 : 17;
    /* rastro do dash (Capa do Vento): fantasmas atras */
    if (g.dash_t > 0) {
        for (i = 3; i >= 1; i--) {
            int gx = cx - (int)(g.dash_vx * i * 2.2f);
            int gy = cy - (int)(g.dash_vy * i * 2.2f);
            spr(gx - 7, gy - 11, g.pdir == 2 ? HERO_SIDE_A : g.pdir == 3 ? HERO_SIDE_A : g.pdir == 1 ? HERO_UP_A : HERO_DOWN_A, HERO_H,
                g.pdir == 2, 0, i == 1 ? C(126,214,255) : C(41,120,190), 1);
            line(gx - (int)g.dash_vx * 4, gy - 4, gx, gy - 4, COL_WHITE);
        }
    }
    /* agua rasa: perninhas na agua, respingo andando */
    {
        int tx = cx / TILE, ty = (cy - PLAY_Y) / TILE;
        hero_in_water = grid_at(tx, ty) == '~';
        if (g.pmoving && hero_in_water && ((g.frame / 6) & 1)) {
            px(cx - 5, cy + 6, COL_WHITE); px(cx + 5, cy + 6, C(191,234,255));
            px(cx - 2, cy + 7, C(126,214,255)); px(cx + 2, cy + 7, COL_WHITE);
        }
    }
    draw_hook_chain(cx, cy);
    /* piscando na invencibilidade */
    hero_ghost = (g.invuln_t > 0 && g.hurt_t <= 0 && ((g.frame / 3) & 1));
    /* carga do giro: faiscas convergindo + brilho crescente */
    if (g.charge_t > 0) {
        int rad = 13 - (g.charge_t > 24 ? 6 : g.charge_t / 4);
        for (i = 0; i < 8; i++) {
            double a = i * 0.785 + g.frame * 0.25;
            int X = cx + (int)(cos(a) * rad), Y = cy + (int)(sin(a) * rad * 0.8);
            px(X, Y, i & 1 ? COL_GOLD : COL_WHITE);
            if (g.charge_t > 20) px(X, Y - 1, COL_CYAN);
        }
        if ((g.frame & 3) == 0) ring(cx, cy, rad - 3, C(255,232,150));
    }
    /* Capa da Invisibilidade ativa: fotografa o fundo, desenha o
     * heroi e mistura os pixels alterados de volta (translucido/
     * fantasma, chapeu/escudo/capa inclusos), contorno tenue
     * azul-violeta e brilhos orbitando. A lamina do golpe e
     * desenhada depois, solida, p/ o ataque continuar legivel. */
    {
        enum { GW = 37, GH = 31 };
        unsigned int snap[GW * GH];
        unsigned char changed[GW * GH];
        int gx0 = cx - GW / 2, gy0 = cy - 19, xx, yy;
        int invis = g.invis_t > 0;
        if (invis)
            for (yy = 0; yy < GH; yy++)
                for (xx = 0; xx < GW; xx++)
                    snap[yy * GW + xx] = getpx(gx0 + xx, gy0 + yy);
        draw_hero(cx, cy, g.pdir, g.pmoving, g.panim ? g.panim : g.frame,
                  g.hurt_t > 0);
        if (invis) {
            /* perto de acabar: pulsa mais solido (aviso) */
            int num = (g.invis_t <= 45 && ((g.frame / 4) & 1)) ? 4 : 3;
            for (yy = 0; yy < GH; yy++)
                for (xx = 0; xx < GW; xx++) {
                    int X = gx0 + xx, Y = gy0 + yy;
                    unsigned int now = getpx(X, Y);
                    changed[yy * GW + xx] = now != snap[yy * GW + xx];
                    if (changed[yy * GW + xx] &&
                        (unsigned)X < LW && (unsigned)Y < LH)
                        fb[Y * LW + X] = mix(snap[yy * GW + xx],
                                             mix(now, COL_INVIS, 1, 4),
                                             num, 5);
                }
            for (yy = 0; yy < GH; yy++)       /* contorno tenue */
                for (xx = 0; xx < GW; xx++) {
                    int X = gx0 + xx, Y = gy0 + yy;
                    if (changed[yy * GW + xx] || ((X + Y) & 1)) continue;
                    if ((xx > 0 && changed[yy * GW + xx - 1]) ||
                        (xx < GW - 1 && changed[yy * GW + xx + 1]) ||
                        (yy > 0 && changed[(yy - 1) * GW + xx]) ||
                        (yy < GH - 1 && changed[(yy + 1) * GW + xx]))
                        px(X, Y, mix(snap[yy * GW + xx], COL_INVIS, 2, 3));
                }
            for (i = 0; i < 6; i++) {         /* brilhos fantasma */
                double a = i * 1.047 + g.frame * 0.09;
                int X = cx + (int)(cos(a) * 11);
                int Y = cy - 4 + (int)(sin(a) * 9);
                px(X, Y, i & 1 ? COL_WHITE : COL_INVIS);
                if ((g.frame / 6 + i) & 1) px(X, Y - 1, COL_INVIS);
            }
            ellipse(cx, cy + 8, 7, 2, mix(getpx(cx, cy + 8), COL_INVIS, 1, 3));
        }
    }
    if (g.charge_t > 0 && g.spin_t <= 0 && g.atk_t <= 0) {
        double ba = -1.5708 - (g.pdir == 2 ? -0.5 : 0.5); /* erguida p/ giro */
        int hx5 = cx + (int)(cos(ba) * 5), hy5 = cy - 12;
        draw_hero_arm(cx + 3, cy - 2, hx5, hy5);
        draw_blade_w(hx5, hy5, ba, blade_len - 2, COL_GOLD_L, 1);
    }
    /* Golpe de cima p/ baixo (v13): ergue a espada ACIMA da cabeca
     * torcendo o tronco e desce um arco GRANDE e legivel, com o
     * MESMO tamanho nas 4 direcoes. O arco e definido a partir da
     * direcao encarada: comeca atras/acima (base - s*2.65) e termina
     * passando da frente (base + s*0.95) = varredura de 3.6 rad
     * identica p/ baixo/cima/esq/dir (antes p/ cima varria so
     * 0.7 rad e ainda achatava no eixo y: quase nao se via).
     * p 0..0.25 erguendo, 0.25..0.78 descendo, resto recuperando. */
    if (g.atk_t > 0) {
        static const int FDX[4] = {0, 0, -1, 1}, FDY[4] = {1, -1, 0, 0};
        double p = (12 - g.atk_t) / 12.0;       /* 0 -> 1 */
        int sgn = (g.pdir == 0 || g.pdir == 3) ? 1 : -1;
        double base = dir_angle(g.pdir);
        double a_start = base - sgn * 2.65;
        double a_end = base + sgn * 0.95;
        double a, chop = 0;
        int side = (g.pdir == 0 || g.pdir == 1) ? 4 : 0;
        int ohx = cx - FDX[g.pdir] * 3 + side, ohy = cy - 16; /* mao no alto */
        int fhx = cx + FDX[g.pdir] * 8 + side,
            fhy = cy - 1 + FDY[g.pdir] * 8;                   /* mao embaixo */
        int hx3, hy3;
        unsigned int col = g.secret_blade ? COL_CYAN : C(110,196,244);
        if (g.powers & 4) col = COL_GOLD_L;      /* Lamina de Luz */
        if (p < 0.25) {                          /* erguendo */
            double t = p / 0.25;
            a = a_start - sgn * 0.35 * (1.0 - t); /* arma o golpe p/ tras */
            hx3 = cx + side + (int)((ohx - cx - side) * t);
            hy3 = cy + 1 + (int)((ohy - cy - 1) * t);
            /* brilho na lamina erguida: anuncia o golpe */
            if (p > 0.08) {
                int tx2 = hx3 + (int)(cos(a) * (blade_len + 2));
                int ty2 = hy3 + (int)(sin(a) * (blade_len + 2));
                px(tx2, ty2, COL_WHITE); px(tx2 - 1, ty2, col);
                px(tx2 + 1, ty2, col); px(tx2, ty2 - 1, COL_GOLD_L);
            }
        } else if (p < 0.78) {                   /* descendo */
            double t = (p - 0.25) / 0.53;
            chop = t * t * (3.0 - 2.0 * t);     /* acelera p/ baixo */
            a = a_start + (a_end - a_start) * chop;
            hx3 = ohx + (int)((fhx - ohx) * chop);
            hy3 = ohy + (int)((fhy - ohy) * chop);
        } else {                                 /* recuperando */
            double t = (p - 0.78) / 0.22;
            chop = 1.0;
            a = a_end + (base - a_end) * t * 0.5;
            hx3 = fhx; hy3 = fhy + (int)(t * 2);
        }
        if (g.selected == ITEM_HAMMER && g.has_item[ITEM_HAMMER]) {
            /* martelada descendente: mesmo arco grande nas 4 direcoes */
            int hx2 = hx3 + (int)(cos(a) * 11), hy2 = hy3 + (int)(sin(a) * 11);
            if (chop > 0.02)
                draw_slash_arc(cx, cy - 3, a_start, a - a_start,
                               C(255,200,120), 19);
            draw_hero_arm(cx + 3, cy + 1, hx3, hy3);
            line(hx3, hy3, hx2, hy2, C(107,68,35));
            line(hx3 + 1, hy3, hx2 + 1, hy2, C(74,46,26));
            rect(hx2 - 5, hy2 - 4, 11, 8, C(194,195,199));
            rect(hx2 - 5, hy2 - 4, 11, 2, COL_WHITE);
            frame_rect(hx2 - 5, hy2 - 4, 11, 8, COL_OUTLINE);
            px(hx2, hy2, COL_GOLD);
            if (p > 0.62 && p < 0.95)
                draw_impact_sparks(hx2, hy2, 7, COL_GOLD_L);
        } else {
            int shx = cx + (g.pdir == 3 ? 3 : g.pdir == 2 ? -3 : 4);
            if (chop > 0.02)   /* rastro luminoso do alto ate a lamina */
                draw_slash_arc(cx, cy - 3, a_start, a - a_start, col,
                               blade_len + 6);
            draw_hero_arm(shx, cy - 2, hx3, hy3);
            draw_blade_w(hx3, hy3, a, blade_len + 2,
                         g.secret_blade ? COL_CYAN : COL_GOLD_L, 1);
            /* faiscas de impacto na frente, no fim da descida */
            if (p > 0.60 && p < 0.95) {
                int ix = cx + FDX[g.pdir] * 15;
                int iy = cy - 3 + FDY[g.pdir] * 15;
                int rad = 4 + (int)((p - 0.60) * 14.0);
                draw_impact_sparks(ix, iy, rad, col);
            }
        }
    }
    if (g.selected == ITEM_LANTERN && g.has_item[ITEM_LANTERN]) {
        int lx = cx + (g.pdir == 2 ? -8 : 8), ly = cy + 2;
        int hx, hy;
        for (hy = -16; hy <= 16; hy++) for (hx = -16; hx <= 16; hx++)
            if (hx*hx+hy*hy <= 256 && ((hx+hy)&1)==0)
                px(lx+hx, ly+hy, mix(getpx(lx+hx,ly+hy), COL_GOLD, 1, 5));
        draw_item_icon(lx, ly, ITEM_LANTERN, 1);
    }
    /* giro 360: anel luminoso duplo girando, com faiscas.
     * Coracoes todos cheios: Giro da Aurora ampliado - anel dourado
     * bem maior (combina com a Lamina de Luz), raios e particulas;
     * o raio desenhado acompanha o alcance maior da logica. */
    if (g.spin_t > 0) {
        double a = g.frame * 0.85;
        int k, full = g.max_hp_half > 0 && g.hp_half >= g.max_hp_half;
        int big = full && (g.powers & 4); /* + Lamina de Luz */
        int rx = big ? 30 : full ? 26 : 18, ry = big ? 26 : full ? 23 : 16;
        int rx2 = big ? 23 : full ? 20 : 14, ry2 = big ? 20 : full ? 17 : 12;
        if (full) { /* halo dourado pulsante atras do anel */
            int hx, hy;
            for (hy = -ry; hy <= ry; hy++) for (hx = -rx; hx <= rx; hx++) {
                int d = hx * hx * ry * ry + hy * hy * rx * rx;
                if (d <= rx * rx * ry * ry && d > (rx - 7) * (rx - 7) * ry * ry &&
                    ((hx + hy + g.frame) & 3) == 0)
                    px(cx + hx, cy + hy,
                       mix(getpx(cx + hx, cy + hy), COL_GOLD, 1, 3));
            }
        }
        for (k = 0; k < 44; k++) {
            double aa = a - k * 0.14;
            int X = cx + (int)(cos(aa) * rx), Y = cy + (int)(sin(aa) * ry);
            int X2 = cx + (int)(cos(aa) * rx2), Y2 = cy + (int)(sin(aa) * ry2);
            if (full) {
                px(X, Y, k < 7 ? COL_WHITE : k < 22 ? COL_GOLD_L : COL_GOLD_D);
                px(X + 1, Y, k < 16 ? COL_GOLD : C(201,147,10));
                px(X, Y + 1, k < 12 ? COL_GOLD : C(176,128,32));
                px(X - 1, Y + 1, k < 10 ? COL_GOLD_L : COL_GOLD);
                if (k < 24) px(X, Y - 1, k < 7 ? COL_WHITE : C(255,240,180));
                if (k < 34) px(X2, Y2, k < 7 ? COL_WHITE : COL_GOLD);
                if (k % 6 == 3) { /* raiozinho de sol no anel */
                    int X3 = cx + (int)(cos(aa) * (rx + 4));
                    int Y3 = cy + (int)(sin(aa) * (ry + 4));
                    line(X, Y, X3, Y3, COL_GOLD_L);
                    px(X3, Y3, COL_WHITE);
                }
                if (k % 5 == 2) { /* particulas douradas escapando */
                    int pr = rx + 3 + ((g.frame + k) % 5);
                    px(cx + (int)(cos(aa - 0.3) * pr),
                       cy + (int)(sin(aa - 0.3) * (ry + 3)), COL_GOLD_L);
                    px(cx + (int)(cos(aa + 0.2) * (rx - 5)),
                       cy + (int)(sin(aa + 0.2) * (ry - 5)), COL_WHITE);
                }
            } else {
                px(X, Y, k < 7 ? COL_WHITE : k < 22 ? COL_CYAN : C(70,140,190));
                px(X, Y + 1, k < 12 ? C(190,230,255) : C(50,100,150));
                if (k < 20) px(X, Y - 1, k < 7 ? COL_WHITE : C(150,220,255));
                if (k < 30) px(X2, Y2, k < 7 ? COL_GOLD_L : C(150,220,255));
                if (k % 9 == 4) { /* faisca no anel */
                    px(X + 2, Y - 2, COL_WHITE); px(X - 2, Y + 2, COL_GOLD_L);
                }
            }
        }
        { int hx4 = cx + (int)(cos(a) * 6), hy4 = cy + (int)(sin(a) * 5);
          draw_hero_arm(cx, cy + 1, hx4, hy4);
          draw_blade_w(hx4, hy4, a, blade_len - 2 + (full ? 5 : 0),
                       full ? COL_GOLD_L : COL_CYAN, 1); }
    }
}

/* NPCs adultos (16x20): maiores que a Sofia crianca em altura
 * e largura, cabeca equilibrada, olhos com brilho, roupa detalhada. */
#define NPC_H 20
#define NPC_W 16
static const char *const NPCMAP_LINA[] = {
    "....mmmwwmmm....",
    "..mmwwwwwwwwmm..",
    ".mwwwwwwwwwwwwm.",
    ".wwwsssssssswww.",
    ".wwssKwssKwssww.",
    ".wwssJJssJJssww.",
    "..wffssFFssffw..",
    "..wwsssrrsssww..",
    "...wwssssssww...",
    "..wwPPsyysPPww..",
    ".wwwPPPPPPPPwww.",
    ".wwPPaaaaaaPPww.",
    ".ssPPaAAAAaPPss.",
    ".wwPPaaaaaaPPww.",
    "..wPPPPaaPPPPw..",
    "...PPPPPPPPPP...",
    "..pppPPPPPPppp..",
    "....ss....ss....",
    "....ss....ss....",
    "...VVVV..VVVV...",
};
static const char *const NPCMAP_TOMAS[] = {
    ".....ZZMMZZ.....",
    "....ZZMMMMZZ....",
    ".ZZZMMMMMMMMZZZ.",
    "ZZMddddddddddMZZ",
    "....ssssssss....",
    "....mKwssKwm....",
    "....sJJssJJs....",
    "....ffssFFssf...",
    "...mmmmmmmmmm...",
    "...mwwmmmmwwm...",
    "..bbmmmmmmmmbb..",
    ".bbbBaaddaaBbb..",
    ".bbbBaaaaaaBbb..",
    ".ssbBaaaaaaBbss.",
    "..bbBaaddaaBbb..",
    "..bbBaaaaaaBbb..",
    "...BaaaaaaaaB...",
    "....dddd.dddd...",
    "....dddd.dddd...",
    "...VVVVV.VVVVV..",
};
static const char *const NPCMAP_MARINA[] = {
    "....33oooo33....",
    "...33oooooo33...",
    "..3ooOOOOOOoo3..",
    "..44ssssssss44..",
    "..44sKwssKws44..",
    "..44sJJssJJs44..",
    "..44ffssFFss44..",
    "..44sssrrsss44..",
    "...44ssssss44...",
    "..44wwssssww44..",
    "..44oooooooo44..",
    ".oooOooooooOooo.",
    ".ssoOwwwwwwOoss.",
    "..ooOooooooOoo..",
    "...ooOooOOooOoo.",
    "..oooOooooOooo..",
    "..wwwwwwwwwwww..",
    "....ss....ss....",
    "....ww....ww....",
    "...OOOO..OOOO...",
};
static const char *const NPCMAP_BIA[] = {
    "....111rr111....",
    "...11rrrrrr11...",
    "..1rr222222rr1..",
    "..ttSSSSSSSStt..",
    "..ttSKwSSKwStt..",
    "..ttSJJSSJJStt..",
    "..ttfFSSSSFFtt..",
    "..ttSSSwwSSStt..",
    "...ttSSSSStt....",
    "..ttOOSSSSOOtt..",
    ".tttOOUUUUOOttt.",
    ".oooOUUUUUUoooo.",
    ".UUUOUttttUOUUU.",
    "..ooOUyAAyUoo...",
    "..ooOUUUUUUoo...",
    "...UUUUUUUUUU...",
    "....dddd.dddd...",
    "....VVVV.VVVV...",
    "...VVVVV.VVVVV..",
    "...TTTTT.TTTTT..",
};
static const char *const NPCMAP_RUI[] = {
    ".....334433.....",
    "....33QQQQ33....",
    ".33344444444333.",
    "3345555555555433",
    "....SSSSSSSS....",
    "....SKwSSKwS....",
    "....SJJSSJJS....",
    "....FFSSFFS.....",
    "....SSwwwwSS....",
    ".....SSSSSS.....",
    "....QQSSSSQQ....",
    ".QQQwwwwwwwwQQQ.",
    ".QQQCCCCCCCCQQQ.",
    ".SSQwwwwwwwwQSS.",
    ".SSQCCCCCCCCQSS.",
    "..QQwwwKKwwwQQ..",
    "...tttttttttt...",
    "....tttt.tttt...",
    "....aaaa.aaaa...",
    "...TYT....TYT...",
};
static const char *const NPCMAP_SORA[] = {
    "....nnwwwwnn....",
    "...nwwwwwwwwn...",
    "..nwwwmmmmwwwn..",
    "..wwssssssssww..",
    "..wwsKwssKwsww..",
    "..wwsPPssPPsww..",
    "..wwffssFFssww..",
    "..wwsssrrsssww..",
    "...wwssssssww...",
    "..wwvvvvzzvvww..",
    ".wwwvvvvvvvvwww.",
    ".wwvvyvvvvvyvvw.",
    ".ssvvvyyyyvvvss.",
    "..wwPvvvvvvPww..",
    "..wvvvvvvvvvvw..",
    "...vvvyyyyvvv...",
    "...vvPvvvvPvv...",
    "..vvPvvvvvvPvv..",
    "..vvyvvyvvyvv...",
    "....vv....vv....",
};
static const char *const NPCMAP_OTTO[] = {
    ".....778877.....",
    "....77888877....",
    "...7888rr8887...",
    "..7788yrry8887..",
    "..vv8KKssKK8vv..",
    "..TTsKwssKwsTT..",
    "..TTseesseesTT..",
    "..TTffssFFssTT..",
    "...VVVVVVVVVV...",
    "....ssVVVVss....",
    "..8888syys888...",
    ".88778888887788.",
    ".88877888877888.",
    ".ss88yyyyyy88ss.",
    "..8888888888Ayy.",
    "..8888888888AAA.",
    "...8888888888...",
    "....aaaa.aaaa...",
    "....yyyy.yyyy...",
    "..VVVVV..VVVVV..",
};
static void draw_npc_sprite(int cx, int cy, int npc) {
    const char *const *map = npc == NPC_LINA ? NPCMAP_LINA :
                             npc == NPC_TOMAS ? NPCMAP_TOMAS :
                             npc == NPC_BIA ? NPCMAP_BIA :
                             npc == NPC_RUI ? NPCMAP_RUI :
                             npc == NPC_SORA ? NPCMAP_SORA :
                             npc == NPC_OTTO ? NPCMAP_OTTO : NPCMAP_MARINA;
    int ph = npc * 37;
    int talking = g.mode == MODE_DIALOG;
    int bob = talking ? ((g.frame / 7 + ph) & 1) ? 0 : -1
                      : ((g.frame / 24 + ph) & 1) ? 0 : -1;
    shadow_ellipse(cx, cy + 8, 7);
    spr(cx - 8, cy - 12 + bob, map, NPC_H, 0, COL_OUT_SOFT, 0, 0);
    /* piscando */
    if (((g.frame + ph) % 210) > 202) {
        rect(cx - 3, cy - 7 + bob, 2, 2, COL_SKIN);
        rect(cx + 1, cy - 7 + bob, 2, 2, COL_SKIN);
        rect(cx - 3, cy - 6 + bob, 2, 1, C(90,60,40));
        rect(cx + 1, cy - 6 + bob, 2, 1, C(90,60,40));
    }
    /* gesto ao falar: bracinho gesticulando + boquinha mexendo */
    if (talking) {
        int wave = (int)(sin(g.frame * 0.35 + ph) * 3);
        draw_arm(cx + 6, cy + 1 + bob, cx + 10, cy - 3 + wave + bob);
        if ((g.frame / 6) & 1) rect(cx - 1, cy - 5 + bob, 2, 1, C(160,70,80));
    }
    if (npc == NPC_BIA) { /* martelo sobe e desce trabalhando */
        int swing = (int)(sin(g.frame * 0.14) * 4);
        line(cx + 6, cy + 1 + bob, cx + 10, cy - 6 + swing + bob, C(107,68,35));
        rect(cx + 7, cy - 10 + swing + bob, 7, 5, C(194,195,199));
        frame_rect(cx + 7, cy - 10 + swing + bob, 7, 5, COL_OUTLINE);
        if (swing > 3) { px(cx + 14, cy + 1 + bob, COL_GOLD_L);
                         px(cx + 12, cy - 2 + bob, COL_WHITE); }
    }
    if (npc == NPC_RUI) { /* vara balancando, boia na ondinhas */
        int sway2 = (int)(sin(g.frame * 0.09) * 2);
        line(cx + 7, cy + 3 + bob, cx + 13 + sway2, cy - 10 + bob, C(138,90,48));
        line(cx + 13 + sway2, cy - 10 + bob, cx + 13, cy - 2 + bob, COL_WHITE);
        px(cx + 13, cy - 1 + bob, COL_RED); px(cx + 13, cy + bob, COL_WHITE);
        if (((g.frame / 12) & 1)) { px(cx + 10, cy + 2 + bob, C(126,214,255));
                                    px(cx + 16, cy + 2 + bob, C(126,214,255)); }
    }
    if (npc == NPC_SORA) { /* cajado com cristal pulsando */
        line(cx + 8, cy + 8 + bob, cx + 8, cy - 8 + bob, C(107,68,35));
        /* crescente dourado no topo do cajado */
        disc(cx + 8, cy - 11 + bob, 4, COL_GOLD);
        disc(cx + 10, cy - 12 + bob, 3, getpx(cx + 10, cy - 12 + bob));
        if (((g.frame / 14) & 1)) px(cx + 4, cy - 15 + bob, COL_WHITE);
    }
    if (npc == NPC_MARINA) { /* vara de pescar com boia vermelha */
        int sway4 = (int)(sin(g.frame * 0.09 + 1.0) * 2);
        line(cx + 7, cy + 3 + bob, cx + 14 + sway4, cy - 11 + bob, C(138,90,48));
        line(cx + 14 + sway4, cy - 11 + bob, cx + 14, cy - 3 + bob, COL_WHITE);
        px(cx + 14, cy - 2 + bob, COL_RED); px(cx + 14, cy - 1 + bob, COL_WHITE);
    }
    if (npc == NPC_OTTO) { /* saco de rupias balancando */
        int sway3 = (int)(sin(g.frame * 0.11) * 1.5);
        ellipse(cx - 8 + sway3, cy + 4 + bob, 4, 5, C(201,147,10));
        px(cx - 8 + sway3, cy + bob, COL_GOLD_L);
        draw_rupee(cx - 8 + sway3, cy + 5 + bob, C(0,228,54), C(30,143,70));
    }
}
static void draw_npc(void) {
    const RoomDef *rd = &ROOMS[g.room];
    int tx, ty, best = 9999, bx = 8, by = 3, cx, cy, bob;
    if (rd->npc == NPC_NONE) return;
    /* posicao: tile de chao mais perto de (8,3), longe das portas */
    for (ty = 1; ty < GRID_H - 1; ty++)
        for (tx = 1; tx < GRID_W - 1; tx++) {
            char ch = rd->grid[ty][tx];
            int d;
            if (ch != '.' && ch != ',') continue;
            d = abs(tx - 8) * 2 + abs(ty - 3) * 3;
            if (d < best) { best = d; bx = tx; by = ty; }
        }
    cx = bx * TILE + 5; cy = PLAY_Y + by * TILE + 5;
    if (g.room == R_VILA) { /* Dona Lina tambem mora na vila */
        int lx = 5 * TILE + 5, ly = PLAY_Y + 6 * TILE + 5;
        int lb = (int)(sin(g.frame * 0.12 + 2.0) * 1.5);
        draw_npc_sprite(lx, ly, NPC_LINA);
        rect(lx + 6, ly - 21 + lb, 9, 9, COL_WHITE);
        frame_rect(lx + 6, ly - 21 + lb, 9, 9, COL_OUTLINE);
        px(lx + 7, ly - 12 + lb, COL_WHITE); px(lx + 7, ly - 11 + lb, COL_OUTLINE);
        rect(lx + 10, ly - 19 + lb, 2, 4, COL_RED);
        rect(lx + 10, ly - 14 + lb, 2, 2, COL_RED);
    }
    draw_npc_sprite(cx, cy, rd->npc);
    /* balaozinho: "!" (conversa) ou rupia (loja) */
    bob = (int)(sin(g.frame * 0.12) * 1.5);
    rect(cx + 6, cy - 21 + bob, 9, 9, COL_WHITE);
    frame_rect(cx + 6, cy - 21 + bob, 9, 9, COL_OUTLINE);
    px(cx + 7, cy - 12 + bob, COL_WHITE); px(cx + 7, cy - 11 + bob, COL_OUTLINE);
    if (rd->npc == NPC_LINA || rd->npc == NPC_SORA || rd->npc == NPC_RUI) {
        rect(cx + 10, cy - 19 + bob, 2, 4, COL_RED);
        rect(cx + 10, cy - 14 + bob, 2, 2, COL_RED);
    } else if (rd->npc == NPC_BIA) {
        draw_item_icon(cx + 10, cy - 16 + bob, ITEM_HAMMER, 1);
    } else {
        draw_rupee(cx + 10, cy - 16 + bob, C(87,179,104), C(47,125,79));
    }
}

/* ================================================================ inimigos */
/* Inimigos estilo web: formas arredondadas, luz no topo, cores da web
 * (octorok vermelho, leever cacto, morcego roxo, mago magenta). */
static const char *const ENMAP_OCTOROK[] = {
    ".......1........",
    "....1111111.....",
    "..111111111X1...",
    ".rrKrrrrrrrrKr..",
    ".rrwKKrrrwKKrr..",
    ".rreerrrreerrr..",
    "rrreerrrreerrXr.",
    ".rXrrrrfrrrrrr..",
    ".rrrrff2ffrrrr..",
    ".rrrff222ffrrr..",
    "..222ff2ff222...",
    "....222f222.....",
    "..r2.r22.r2.r2..",
    "..22.22..22.22..",
};
static const char *const ENMAP_LEEVER[] = {
    "......fff.......",
    ".....ffyff......",
    "....66fff6x.....",
    "...6x66f6666....",
    "..77777777777...",
    "..7we7777we77...",
    "..7ee7777ee7x...",
    ".77ee7777ee777..",
    "..7x777777777...",
    "..77777777777...",
    "..777wwwww7x7...",
    "...88wxw8w88....",
    "....8888888.....",
    ".88.88.888.88...",
};
static const char *const ENMAP_BAT_A[] = {
    "v....P.......P....v.",
    "pvv...P.....P...vvp.",
    "pppvv.fPPpPPf.vvppp.",
    "pppppvPpppppPvppppp.",
    "PPPPPPwyPPwyPPPPPPP.",
    "PPPPPPyyPPyyPPPPPPP.",
    "vvvvvPyyPPyyPPvvvvv.",
    "..vvvvPPPPPPPvvvv...",
    "...v..PPw22wP..v....",
    ".......vvvvv........",
    ".........v..........",
    ".......v...v........",
};
static const char *const ENMAP_BAT_B[] = {
    ".....P.......P......",
    "......P.....P.......",
    "......fPPpPPf.......",
    "v.....PpppppP.....v.",
    "PvvvvPwyPPwyPPvvvvP.",
    "PPvvvvyyPPyyPvvvvPP.",
    "PPPvvPyyPPyyPPvvPPP.",
    "PPPvvvPPPPPPPvvvPPP.",
    "PPvv..PPw22wP..vvPP.",
    "vv.....vvvvv.....vv.",
    ".........v..........",
    ".......v...v........",
};
static const char *const ENMAP_ARCHER[] = {
    ".......w........",
    ".RRRRRRRRRRRRR..",
    ".RRRRRRRRRRRRR..",
    "..aaaaaaaaaaa...",
    ".aawraaaawraRa..",
    "..arraaaarra2...",
    "..arraaaarraa...",
    "....AAAKAAA.....",
    ".....K.K.K......",
    ".....K.K.K......",
    "......aaa.......",
    "..a...aaa...a...",
    "..aaaa...aaaa...",
    "..aAA.aaa.AAa...",
    ".a.aaaAAAaaa.a..",
    ".a.AA.aaa.AA.a..",
    "...aaaAAAaaa....",
    "...AUUUUUUUA....",
    "....UUUUUUU.....",
    "....aa...aa.....",
};
static const char *const ENMAP_SLIME[] = {
    "................",
    ".......6........",
    "....6666666.....",
    "..66666666666...",
    ".777w777777777..",
    ".7wwwww7777777..",
    ".77we7777we777..",
    "777ee7777ee7777.",
    ".77ee7777ee777..",
    ".88l8822288888..",
    ".888888fl88888..",
    "..88888888888...",
};
static const char *const ENMAP_SLIME_MINI[] = {
    "............",
    ".....6......",
    "..w666666...",
    "wwwww77777..",
    ".7we77we77..",
    "77ee77ee777.",
    ".7ee222e77..",
    ".8888f8888..",
    "..8888888...",
};
static const char *const ENMAP_SPIDER[] = {
    "..................",
    ".N......N......N..",
    "N.vv..NNNNN..vv.N.",
    "N...vrNrNrNrv...N.",
    "ddv.NwrNNwrNN.vdd.",
    "d..vdrrNNrrNdv..dd",
    "d...drrNNrrdd...d.",
    "ddvvddddNddddvvdd.",
    "d..dddwRqRwddd..dd",
    "d...dddRRRddd...d.",
    "ddvvddRRRRRddvvdd.",
    "D...DDDDDDDDD...DD",
    "D....DDDDDDD....D.",
    "D.......D.......D.",
};
static const char *const ENMAP_MAGE[] = {
    ".......f........",
    ".......f........",
    "......RRR.......",
    "......RRRR......",
    ".....RRyRRR.....",
    "....RRyRyRR.....",
    "....RRRyRRRR....",
    "...2222222222...",
    ".222222D222222..",
    ".2222DDDDD2222..",
    "....wyDDwyD.....",
    "...DyyDDyyDD....",
    "..R.yyDqyyD..R..",
    ".RRR.DDyDD..RRR.",
    ".RRR..qyq...RRR.",
    "RRRRRRRyRR.RRRRR",
    ".RRR.RRyRRR.RRR.",
    ".RRRRRRyRRRRRRR.",
    "..RRRRRyRRRRRR..",
    "..RRRRRRRRRRRR..",
};

/* ---- expansao v13: porco-espinho, sapo, caranguejo, fantasma ---- */
static unsigned int ecol(unsigned int flash, unsigned int c) {
    return flash ? flash : c;
}
static void draw_en_porco(const Enemy *e, int cx, int cy, unsigned int flash, int dither) {
    int i, rolled = (e->state == 2 && e->stun_t <= 0); /* 1 telegrafo, 2 enrolado, 3 desenrolando */
    shadow_ellipse(cx, cy + 7, rolled ? 8 : 9);
    if (rolled) {
        /* bola de espinhos rolando: espinhos giram com o frame */
        double base = g.frame * 0.45 * (e->vx < 0 ? -1 : 1);
        for (i = 0; i < 14; i++) {
            double a = base + i * 0.449;
            int x1 = cx + (int)(cos(a) * 6), y1 = cy + (int)(sin(a) * 6);
            int x2 = cx + (int)(cos(a) * 10), y2 = cy + (int)(sin(a) * 10);
            line(x1, y1, x2, y2, ecol(flash, C(110,69,37)));
            px(x2, y2, ecol(flash, C(247,237,210)));
        }
        disc(cx, cy, 7, ecol(flash, C(138,90,48)));
        disc(cx - 2, cy - 2, 4, ecol(flash, C(170,120,70)));
        for (i = 0; i < 8; i++) { /* listras dos espinhos na bola */
            double a = base + i * 0.785;
            px(cx + (int)(cos(a) * 5), cy + (int)(sin(a) * 5),
               ecol(flash, C(247,237,210)));
        }
        if (!flash) { /* poeira do rolamento */
            int dir = e->vx < 0 ? 1 : -1;
            px(cx + dir * 11, cy + 6, C(216,200,168));
            px(cx + dir * 13, cy + 4 - ((g.frame / 4) & 1), C(190,170,140));
        }
        return;
    }
    /* corpo com espinhos eriçados (mais altos no telegrafo de rolar) */
    {
        int puff = e->state == 1 ? 3 : e->state == 3 ? 1 : 0;
        int step = (g.frame / 6 + e->t) & 1;
        for (i = 0; i < 16; i++) {
            double a = -2.9 + i * 0.19; /* leque superior/lateral */
            int x1 = cx + (int)(cos(a) * 7), y1 = cy - 1 + (int)(sin(a) * 5);
            int x2 = cx + (int)(cos(a) * (10 + puff));
            int y2 = cy - 1 + (int)(sin(a) * (8 + puff));
            line(x1, y1, x2, y2, ecol(flash, i & 1 ? C(110,69,37) : C(74,46,26)));
            px(x2, y2, ecol(flash, C(247,237,210)));
        }
        ellipse(cx, cy + 1, 9, 6, ecol(flash, COL_OUT_SOFT));
        ellipse(cx, cy, 8, 5, ecol(flash, C(138,90,48)));
        ellipse(cx, cy - 2, 6, 3, ecol(flash, C(170,120,70)));
        if (!dither || ((cx + cy) & 1) == 0) {
            /* focinho claro na frente, nariz rosado, olhinhos */
            int fx = cx + (e->dir == 2 ? -6 : e->dir == 3 ? 6 : 0);
            ellipse(fx, cy + 2, 4, 3, ecol(flash, C(232,196,150)));
            px(fx + (e->dir == 2 ? -3 : e->dir == 3 ? 3 : 0), cy + 2,
               ecol(flash, C(217,79,92)));
            if (!flash) {
                px(cx - 3, cy - 1, COL_OUTLINE); px(cx + 3, cy - 1, COL_OUTLINE);
                px(cx - 3, cy - 2, COL_WHITE); px(cx + 3, cy - 2, COL_WHITE);
                if (puff) { px(cx - 4, cy - 3, COL_OUTLINE);
                            px(cx + 4, cy - 3, COL_OUTLINE); }
            }
            /* pezinhos alternando */
            rect(cx - 6, cy + 6 + (step ? 0 : 1), 3, 2, ecol(flash, C(74,46,26)));
            rect(cx + 4, cy + 6 + (step ? 1 : 0), 3, 2, ecol(flash, C(74,46,26)));
        }
    }
}
static void draw_en_sapo(const Enemy *e, int cx, int cy, unsigned int flash, int dither) {
    /* pulo: sobe e amassa ao pousar; bochechas inflam p/ cuspir */
    /* 0 sentado, 1 agachado (telegrafo do pulo), 2 pulando em arco,
     * 3 pausa, 4 telegrafo do cuspe */
    int hop = e->state == 2 ? 4 + (int)(sin(g.frame * 0.30) * 3) : 0;
    int squash = (e->state == 1 || e->state == 3) ? 1 : 0;
    int spit = (e->state == 4) ? 1 : 0;
    int cheek = spit ? 3 + ((g.frame / 5) & 1) : 1;
    shadow_ellipse(cx, cy + 7, 8 - hop / 2);
    cy -= hop;
    /* pernas traseiras dobradas */
    ellipse(cx - 8, cy + 4, 4, 3 - squash, ecol(flash, C(47,174,78)));
    ellipse(cx + 8, cy + 4, 4, 3 - squash, ecol(flash, C(47,174,78)));
    px(cx - 11, cy + 6, ecol(flash, C(116,220,126)));
    px(cx + 11, cy + 6, ecol(flash, C(116,220,126)));
    ellipse(cx, cy + 1, 9, 6 - squash, ecol(flash, COL_OUT_SOFT));
    ellipse(cx, cy, 8, 5 - squash, ecol(flash, C(74,199,96)));
    ellipse(cx, cy - 2, 6, 3, ecol(flash, C(116,220,126)));
    ellipse(cx, cy + 3, 5, 3 - squash, ecol(flash, C(240,248,200))); /* barriga */
    /* manchas nas costas */
    if (!flash) { px(cx - 5, cy - 2, C(47,174,78)); px(cx + 6, cy - 1, C(47,174,78));
                  px(cx + 2, cy - 4, C(47,174,78)); }
    /* bochechas de cuspe */
    disc(cx - 7, cy + 2, cheek, ecol(flash, C(168,240,170)));
    disc(cx + 7, cy + 2, cheek, ecol(flash, C(168,240,170)));
    if (spit && !flash) {
        px(cx - 8, cy + 1, COL_WHITE); px(cx + 6, cy + 1, COL_WHITE);
        ellipse(cx, cy + 3, 2, 1, C(126,37,83)); /* boca aberta */
        if ((g.frame / 6) & 1) px(cx, cy + 1, C(126,214,255));
    } else if (!flash) {
        line(cx - 3, cy + 3, cx + 3, cy + 3, C(28,122,56));
    }
    /* olhos esbugalhados no topo */
    disc(cx - 4, cy - 6, 3, ecol(flash, COL_OUT_SOFT));
    disc(cx + 4, cy - 6, 3, ecol(flash, COL_OUT_SOFT));
    disc(cx - 4, cy - 6, 2, ecol(flash, COL_WHITE));
    disc(cx + 4, cy - 6, 2, ecol(flash, COL_WHITE));
    if (!flash) {
        int lx = e->dir == 2 ? -1 : e->dir == 3 ? 1 : 0;
        int ly = e->dir == 1 ? -1 : 0;
        px(cx - 4 + lx, cy - 6 + ly, COL_OUTLINE);
        px(cx + 4 + lx, cy - 6 + ly, COL_OUTLINE);
        if (e->stun_t > 0) { /* olhos em espiral simplificados */
            px(cx - 5, cy - 7, COL_OUTLINE); px(cx + 5, cy - 5, COL_OUTLINE);
        }
    }
    (void)dither;
}
static void draw_en_caranguejo(const Enemy *e, int cx, int cy, unsigned int flash, int dither) {
    int i, step = (g.frame / 5 + e->t) & 1;
    int side = e->dir == 2 ? -1 : 1; /* concha/escudo na frente (dir) */
    int fdx = e->dir == 2 ? -1 : e->dir == 3 ? 1 : 0;
    int fdy = e->dir == 1 ? -1 : e->dir == 0 ? 1 : 0;
    shadow_ellipse(cx, cy + 7, 10);
    /* perninhas articuladas mexendo */
    for (i = 0; i < 3; i++) {
        int ly = cy + 2 + i * 2, lift = ((i + step) & 1) ? 1 : 0;
        line(cx - 7, ly, cx - 12, ly + 2 - lift, ecol(flash, C(201,90,30)));
        line(cx - 12, ly + 2 - lift, cx - 13, ly + 5 - lift, ecol(flash, C(158,64,24)));
        line(cx + 7, ly, cx + 12, ly + 2 - (1 - lift), ecol(flash, C(201,90,30)));
        line(cx + 12, ly + 2 - (1 - lift), cx + 13, ly + 5 - (1 - lift),
             ecol(flash, C(158,64,24)));
    }
    /* garra livre (a outra segura a concha); sobe no telegrafo */
    {
        int gx = cx - side * 11, gy = cy - 2 + (step ? -1 : 1) -
                 (e->state == 1 ? 4 : 0);
        disc(gx, gy, 4, ecol(flash, C(242,120,50)));
        disc(gx - side * 2, gy - 3, 2, ecol(flash, C(255,163,80)));
        px(gx - side * 3, gy - 1, ecol(flash, C(158,64,24)));
        if (!flash) px(gx - 1, gy - 2, COL_WHITE);
    }
    ellipse(cx, cy + 1, 10, 6, ecol(flash, COL_OUT_SOFT));
    ellipse(cx, cy, 9, 5, ecol(flash, C(232,106,50)));
    ellipse(cx, cy - 2, 7, 3, ecol(flash, C(255,150,80)));
    if (!flash) { /* segmentacao da carapaca */
        line(cx - 5, cy - 3, cx - 5, cy + 3, C(201,90,30));
        line(cx, cy - 4, cx, cy + 4, C(201,90,30));
        line(cx + 5, cy - 3, cx + 5, cy + 3, C(201,90,30));
        px(cx - 3, cy - 3, COL_WHITE);
    }
    /* olhos em hastes */
    line(cx - 3, cy - 4, cx - 4, cy - 8, ecol(flash, C(201,90,30)));
    line(cx + 3, cy - 4, cx + 4, cy - 8, ecol(flash, C(201,90,30)));
    disc(cx - 4, cy - 9, 2, ecol(flash, COL_WHITE));
    disc(cx + 4, cy - 9, 2, ecol(flash, COL_WHITE));
    if (!flash) { px(cx - 4 + side, cy - 9, COL_OUTLINE);
                  px(cx + 4 + side, cy - 9, COL_OUTLINE); }
    if (e->state == 3 && !flash) { /* costas expostas: ponto fraco */
        disc(cx - fdx * 4, cy - 2 - fdy * 2, 3, C(255,220,150));
        px(cx - fdx * 4, cy - 2 - fdy * 2, COL_RED);
        if ((g.frame / 6) & 1) ring(cx - fdx * 4, cy - 2 - fdy * 2, 5, COL_GOLD_L);
    }
    /* concha-escudo na frente: espiral clara que bloqueia
     * (abaixa nas costas expostas, avanca na investida) */
    {
        int sx = cx + fdx * (e->state == 2 ? 12 : 10);
        int sy = cy + 1 + fdy * 7 + (e->state == 3 ? 3 : 0);
        disc(sx, sy, 7, ecol(flash, COL_OUT_SOFT));
        disc(sx, sy, 6, ecol(flash, C(248,220,190)));
        disc(sx, sy, 4, ecol(flash, C(248,190,160)));
        ring(sx, sy, 3, ecol(flash, C(217,140,110)));
        disc(sx, sy, 1, ecol(flash, C(190,100,80)));
        if (!flash) {
            px(sx - 3, sy - 4, COL_WHITE); px(sx + 2, sy - 5, COL_WHITE);
            /* brilho varrendo a concha */
            if (((g.frame / 14) + e->t) % 4 == 0)
                line(sx - 4, sy + 3, sx + 1, sy - 4, COL_WHITE);
        }
    }
    (void)dither;
}
static void draw_en_fantasma(const Enemy *e, int cx, int cy, unsigned int flash, int dither) {
    /* some e reaparece: ciclo de transparencia (state 1 = sumido) */
    int cyc = (g.frame + (int)(e->home_x) * 3 + e->t) % 260;
    int alpha; /* 0 invisivel .. 3 solido */
    int bob = (int)(sin(g.frame * 0.09 + e->t) * 2);
    int x, y;
    /* 0 visivel, 1 sumindo (pisca), 2 escondido, 3 materializando */
    if (flash) alpha = 3;
    else if (e->state == 2) alpha = 0;
    else if (e->state == 1) alpha = ((g.frame / 4) & 1) ? 1 : 2;
    else if (e->state == 3) alpha = ((g.frame / 6) & 1) ? 2 : 3;
    else if (cyc < 200) alpha = 3;
    else if (cyc < 230) alpha = 2;
    else alpha = 3;
    shadow_ellipse(cx, cy + 9, alpha ? 7 : 5);
    cy += bob;
    if (alpha == 0 && !flash) {
        /* so olhinhos e um fio de neblina denunciam onde esta */
        if ((g.frame / 10) & 1) {
            px(cx - 3, cy - 2, C(180,160,255)); px(cx + 3, cy - 2, C(180,160,255));
        }
        px(cx - 5 + ((g.frame / 8) % 3), cy + 7, mix(getpx(cx, cy + 7), COL_INVIS, 1, 3));
        px(cx + 4 - ((g.frame / 8) % 3), cy + 8, mix(getpx(cx, cy + 8), COL_INVIS, 1, 3));
        return;
    }
    for (y = -9; y <= 9; y++) for (x = -8; x <= 8; x++) {
        int inside;
        unsigned int base, under;
        if (y < 0) inside = (x * x * 81 + y * y * 64 <= 64 * 81 / 1) &&
                           (x * x + y * y * 1 <= 72);
        else inside = abs(x) <= 8 - (y > 6 ? (y - 6) : 0);
        if (y >= 7) { /* barra ondulada */
            int wave = ((x + 8 + ((g.frame / 7) & 1)) % 4);
            if (wave == 0 && y > 7) inside = 0;
            if (wave == 2 && y == 9) inside = 0;
        }
        if (!inside) continue;
        if (alpha == 1 && ((x + y) & 1)) continue;
        if (dither && ((cx + x + cy + y) & 1)) continue;
        base = flash ? flash : (x < -3 ? C(230,238,255) :
               x > 4 ? C(168,180,240) : C(205,215,252));
        under = getpx(cx + x, cy + y);
        px(cx + x, cy + y, alpha >= 3 ? base :
           mix(under, base, alpha, 3));
    }
    if (!flash) {
        /* bracinhos flutuando */
        int aw = (int)(sin(g.frame * 0.14 + e->t) * 2);
        ellipse(cx - 9, cy + 1 + aw, 3, 2, mix(getpx(cx - 9, cy + 1), C(205,215,252), alpha, 3));
        ellipse(cx + 9, cy + 1 - aw, 3, 2, mix(getpx(cx + 9, cy + 1), C(205,215,252), alpha, 3));
        /* rosto: olhos fundos e boquinha de assombro */
        ellipse(cx - 3, cy - 3, 1, 2, C(29,43,83));
        ellipse(cx + 3, cy - 3, 1, 2, C(29,43,83));
        px(cx - 3, cy - 4, COL_WHITE); px(cx + 3, cy - 4, COL_WHITE);
        ellipse(cx, cy + 2, 1, 2, C(61,68,130));
        px(cx - 6, cy + 1, C(248,190,220)); px(cx + 6, cy + 1, C(248,190,220));
        if (alpha == 2 && ((g.frame / 9) & 1)) { /* faiscas ao reaparecer */
            px(cx - 9, cy - 6, COL_INVIS); px(cx + 9, cy - 4, COL_WHITE);
            px(cx + 7, cy + 7, COL_INVIS);
        }
    }
}
/* v16: inimigos das Cavernas de Cristal */
static void draw_en_cristalino(const Enemy *e, int cx, int cy, unsigned int flash, int dither) {
    int step = (g.frame / 10) & 1;
    unsigned int body = flash ? flash : C(120,170,220);
    unsigned int dark = flash ? flash : C(70,110,170);
    unsigned int lite = flash ? flash : C(200,240,255);
    shadow_ellipse(cx, cy + 8, 8);
    if (e->state == 1 && ((g.frame / 4) & 1)) body = lite; /* telegrafo */
    /* pernas curtas de pedra */
    rect(cx - 6, cy + 4, 4, 4 - step, dark);
    rect(cx + 3, cy + 4, 4, 3 + step, dark);
    /* corpo facetado */
    ellipse(cx, cy, 8, 7, body);
    ellipse(cx - 2, cy - 3, 5, 4, lite);
    line(cx - 7, cy + 2, cx, cy - 6, dark);
    line(cx + 7, cy + 2, cx, cy - 6, dark);
    line(cx, cy - 6, cx, cy + 6, dark);
    /* cristais nas costas/ombros */
    line(cx - 8, cy - 2, cx - 11, cy - 9, lite);
    line(cx - 6, cy - 4, cx - 11, cy - 9, body);
    line(cx + 8, cy - 2, cx + 11, cy - 9, lite);
    line(cx + 6, cy - 4, cx + 11, cy - 9, body);
    line(cx, cy - 7, cx, cy - 12, lite);
    /* bracos */
    ellipse(cx - 9, cy + 3, 3, 4, dark);
    ellipse(cx + 9, cy + 3, 3, 4, dark);
    if (!flash) {
        if (e->state == 3) {        /* tonto: olhos em espiral */
            px(cx - 3, cy - 1, COL_OUTLINE); px(cx - 2, cy, COL_OUTLINE);
            px(cx + 3, cy - 1, COL_OUTLINE); px(cx + 2, cy, COL_OUTLINE);
            draw_stun_stars(cx, cy - 14);
        } else {
            px(cx - 3, cy - 1, C(20,40,80)); px(cx + 3, cy - 1, C(20,40,80));
            px(cx - 3, cy - 2, COL_WHITE); px(cx + 3, cy - 2, COL_WHITE);
        }
        line(cx - 2, cy + 4, cx + 2, cy + 4, dark);
    }
    (void)dither;
}
static void draw_en_vagalume(const Enemy *e, int cx, int cy, unsigned int flash, int dither) {
    int bob = (int)(sin(g.frame * 0.16 + e->t) * 2);
    int glow = ((g.frame / 8) & 1) || e->state == 1;
    shadow_ellipse(cx, cy + 9, 5);
    cy += bob - 3;
    if (glow && !flash) disc(cx, cy + 3, 6, mix(getpx(cx, cy + 3), C(255,226,138), 1, 3));
    /* asinhas */
    ellipse(cx - 6, cy - 3 - ((g.frame / 3) & 1), 4, 2,
            flash ? flash : C(220,245,255));
    ellipse(cx + 6, cy - 3 - (((g.frame / 3) + 1) & 1), 4, 2,
            flash ? flash : C(220,245,255));
    /* corpinho + cabeca */
    ellipse(cx, cy + 2, 4, 5, flash ? flash : C(90,80,60));
    disc(cx, cy - 4, 3, flash ? flash : C(70,60,45));
    /* abdomen luminoso */
    disc(cx, cy + 5, glow ? 3 : 2, flash ? flash : C(255,226,138));
    if (!flash) {
        px(cx - 1, cy - 5, COL_WHITE); px(cx + 1, cy - 5, COL_WHITE);
        line(cx - 2, cy - 7, cx - 4, cy - 10, C(70,60,45));
        line(cx + 2, cy - 7, cx + 4, cy - 10, C(70,60,45));
        px(cx - 4, cy - 10, C(255,226,138)); px(cx + 4, cy - 10, C(255,226,138));
    }
    (void)dither;
}
static void draw_en_escorpiao(const Enemy *e, int cx, int cy, unsigned int flash, int dither) {
    int step = (g.frame / 6) & 1;
    int tail_up = e->state == 1 ? 4 : 0;
    unsigned int body = flash ? flash : C(150,110,190);
    unsigned int dark = flash ? flash : C(100,70,140);
    unsigned int lite = flash ? flash : C(210,190,245);
    shadow_ellipse(cx, cy + 7, 8);
    /* perninhas */
    { int i; for (i = 0; i < 3; i++) {
        line(cx - 4 + i * 3, cy + 3, cx - 8 + i * 3, cy + 7 - ((i + step) & 1), dark);
        line(cx + 4 - i * 3, cy + 3, cx + 8 - i * 3, cy + 7 - ((i + step + 1) & 1), dark);
    } }
    /* cauda curvada com ferrao de cristal */
    line(cx + 6, cy, cx + 11, cy - 4 - tail_up, dark);
    line(cx + 11, cy - 4 - tail_up, cx + 9, cy - 10 - tail_up, dark);
    line(cx + 9, cy - 10 - tail_up, cx + 5, cy - 12 - tail_up, lite);
    px(cx + 5, cy - 12 - tail_up, flash ? flash : C(255,120,160));
    /* corpo segmentado */
    ellipse(cx, cy + 1, 8, 5, body);
    ellipse(cx - 2, cy - 1, 5, 3, lite);
    line(cx - 3, cy - 3, cx - 3, cy + 5, dark);
    line(cx + 1, cy - 4, cx + 1, cy + 5, dark);
    /* pincas */
    ellipse(cx - 10, cy - 1, 3, 3, dark);
    ellipse(cx - 12, cy - 4, 2, 2, body);
    ellipse(cx - 12, cy + 2, 2, 2, body);
    if (!flash) {
        px(cx - 6, cy - 2, C(30,20,50)); px(cx - 4, cy - 2, C(30,20,50));
        if (e->state == 1 && ((g.frame / 4) & 1))
            px(cx + 5, cy - 13 - tail_up, COL_WHITE);
    }
    (void)dither;
}
static void draw_enemy(const Enemy *e) {
    int cx = (int)(e->x + 0.5f), cy = (int)(e->y + 0.5f);
    unsigned int flash = e->hurt_t > 0 ? COL_WHITE : 0;
    if (e->hurt_t > 0) cx += (g.frame & 1) ? 1 : -1;   /* tremor do golpe */
    if (e->stun_t > 0) cx += (int)(sin(g.frame * 0.3) * 1.5); /* tonto balancando */
    int flip = e->dir == 2;
    int dither = e->spawn_grace > 0;
    if (!e->alive) return;
    /* wave: inimigo NASCENDO (state==9, t contando p/ baixo a partir
     * de ~45). Nao desenha o inimigo ainda: circulo de aviso no chao
     * + poeira subindo; no fim, silhueta translucida emergindo. */
    if (e->state == ENEMY_STATE_SPAWNING) {
        int remain = e->t < 0 ? 0 : e->t > ENEMY_SPAWN_TELEGRAPH_FRAMES
                     ? ENEMY_SPAWN_TELEGRAPH_FRAMES : e->t;
        int prog = ENEMY_SPAWN_TELEGRAPH_FRAMES - remain;              /* 0..45 */
        int pulse = (g.frame / 4) & 1;
        int i;
        shadow_ellipse(cx, cy + 6, 7);
        /* circulo de aviso (elipse no chao, encolhendo ao nascer) */
        {
            int rx = 11 - prog / 6, ry = 5 - prog / 15;
            for (i = 0; i < 28; i++) {
                double a = i * 0.224;
                int X = cx + (int)(cos(a) * rx);
                int Y = cy + 6 + (int)(sin(a) * ry);
                px(X, Y, pulse ? COL_RED : C(255,140,80));
                if (i % 7 == 0) px(X, Y - 1, COL_WHITE);
            }
            ring(cx, cy + 6, 3 + pulse, C(255,180,100));
            px(cx, cy + 6, COL_WHITE);
        }
        /* poeira girando e subindo, mais densa perto do nascimento */
        for (i = 0; i < 7; i++) {
            double a = i * 0.898 + g.frame * 0.16;
            int rad = 8 - prog / 8;
            int X = cx + (int)(cos(a) * rad);
            int Y = cy + 5 - (int)((g.frame / 3 + i * 2) % (4 + prog / 6));
            unsigned int dc = i & 1 ? C(216,200,168) : C(190,170,140);
            px(X, Y, mix(getpx(X, Y), dc, 2, 3));
            if (prog > 22) px(X, Y - 1, mix(getpx(X, Y - 1), dc, 1, 2));
        }
        /* silhueta translucida subindo no fim do telegraph */
        if (prog > 28) {
            int hgt = (prog - 28) * 12 / 17; /* 0..12 */
            int yy, xx;
            for (yy = 0; yy < hgt; yy++)
                for (xx = -6; xx <= 6; xx++) {
                    int wdt = yy < 3 ? 4 : 6; /* cabeca + corpo generico */
                    int X = cx + xx, Y = cy + 5 - yy;
                    if (abs(xx) > wdt || ((X + Y) & 1)) continue;
                    px(X, Y, mix(getpx(X, Y),
                        e->type == EN_PORCO_ESPINHO ? C(138,90,48) :
                        e->type == EN_SAPO ? C(47,174,78) :
                        e->type == EN_CARANGUEJO ? C(232,106,50) :
                        e->type == EN_FANTASMA ? COL_INVIS : COL_INVIS_D, 1, 2));
                }
            px(cx - 2, cy + 5 - hgt, COL_RED);
            px(cx + 2, cy + 5 - hgt, COL_RED); /* olhinhos surgindo */
        }
        return;
    }
    switch (e->type) {
    case EN_OCTOROK: {
        int bob = ((g.frame / 8 + e->t) & 1);
        shadow_ellipse(cx, cy + 6, 7);
        spr(cx - 8, cy - 8 + bob, ENMAP_OCTOROK, 14, flip, COL_OUT_SOFT, flash, dither);
        /* tromba na direcao olhada */
        if (!flash) {
            int tx = cx, ty = cy + 1 + bob;
            if (e->dir == 3) tx = cx + 7; else if (e->dir == 2) tx = cx - 7;
            else if (e->dir == 1) ty = cy - 5; else ty = cy + 6;
            disc(tx, ty, ((g.frame / 9) & 1) ? 3 : 2, C(242,167,187));
            disc(tx, ty, 1, C(158,43,63));
            /* pezinhos alternando */
            px(cx - 5, cy + 6 + bob, C(150,90,40));
            px(cx + 4, cy + 6 + (bob ? 0 : 1), C(150,90,40));
            px(tx - 1, ty - 1, C(255,190,120));
        }
        break; }
    case EN_LEEVER: {
        /* emerge/afunda ciclicamente */
        int ph = (e->t / 6) % 8;
        int sink = ph < 2 ? 4 : ph < 4 ? 2 : ph < 6 ? 0 : 2;
        ellipse(cx, cy + 6, 8, 2, C(150,110,70));
        px(cx - 4, cy + 4, C(120,84,50)); px(cx + 3, cy + 5, C(120,84,50));
        if (sink < 4)
            spr(cx - 8, cy - 8 + sink, ENMAP_LEEVER, 14 - sink, flip,
                COL_OUT_SOFT, flash, dither);
        break; }
    case EN_BAT: {
        int flap = (g.frame / 5 + e->t) & 1;
        int bob = (int)(sin(g.frame * 0.3 + e->t) * 2);
        shadow_ellipse(cx, cy + 7, 5);
        spr(cx - 10, cy - 6 + bob, flap ? ENMAP_BAT_A : ENMAP_BAT_B,
            12, flip, COL_OUT_SOFT, flash, dither);
        break; }
    case EN_ARCHER: {
        int step = ((g.frame / 8) & 1);
        shadow_ellipse(cx, cy + 8, 6);
        spr(cx - 8, cy - 12 + step, ENMAP_ARCHER, 20, flip, COL_OUT_SOFT, flash, dither);
        if (!flash) { /* arco puxando a corda */
            int ax = cx + (flip ? -10 : 10) + ((g.frame / 16) & 1) * (flip ? 1 : -1);
            line(ax, cy - 7, ax + (flip ? -3 : 3), cy, C(140,92,48));
            line(ax + (flip ? -3 : 3), cy, ax, cy + 7, C(140,92,48));
            line(ax, cy - 7, ax, cy + 7, COL_WHITE);
            px(ax + (flip ? -4 : 4), cy, C(190,150,96));
        }
        break; }
    case EN_SLIME: case EN_MINI_SLIME: {
        int sq = ((g.frame / 7 + e->t) & 1);
        int w = e->type == EN_MINI_SLIME ? 10 : 14;
        shadow_ellipse(cx, cy + 5, w / 2 + sq); /* amassa e estica */
        if (e->type == EN_MINI_SLIME)
            spr(cx - 6, cy - 5 + sq, ENMAP_SLIME_MINI, 9, 0, COL_OUT_SOFT, flash, dither);
        else
            spr(cx - 8, cy - 7 + sq, ENMAP_SLIME, 12, 0, COL_OUT_SOFT, flash, dither);
        break; }
    case EN_SPIDER: {
        int sc = ((g.frame / 4 + e->t) & 1);
        shadow_ellipse(cx, cy + 5, 7);
        spr(cx - 9 + (sc ? 1 : -1), cy - 7 + sc, ENMAP_SPIDER, 14, flip, COL_OUT_SOFT, flash, dither);
        if (!flash) { /* patinhas mexendo */
            px(cx - 9, cy + 3 + (sc ? 0 : 1), COL_OUTLINE);
            px(cx + 8, cy + 3 + (sc ? 1 : 0), COL_OUTLINE);
        }
        if (!flash) { px(cx - 3, cy - 2 + sc, COL_RED); px(cx + 2, cy - 2 + sc, COL_RED); }
        break; }
    case EN_MAGE: {
        int bob = (int)(sin(g.frame * 0.15 + e->t) * 1.5);
        shadow_ellipse(cx, cy + 8, 6);
        spr(cx - 8, cy - 12 + bob, ENMAP_MAGE, 20, flip, COL_OUT_SOFT, flash, dither);
        if (!flash) { /* orbe orbitando a mao */
            int ox = cx + (flip ? -10 : 10) + (int)(cos(g.frame * 0.18) * 2);
            int oy = cy + 1 + bob + (int)(sin(g.frame * 0.18) * 2);
            disc(ox, oy, 3, C(164,100,224));
            px(ox - 1, oy - 1, COL_WHITE);
            if ((g.frame / 6) & 1) px(ox, oy - 4, COL_CYAN);
        }
        break; }
    case EN_PORCO_ESPINHO: draw_en_porco(e, cx, cy, flash, dither); break;
    case EN_SAPO: draw_en_sapo(e, cx, cy, flash, dither); break;
    case EN_CARANGUEJO: draw_en_caranguejo(e, cx, cy, flash, dither); break;
    case EN_FANTASMA: draw_en_fantasma(e, cx, cy, flash, dither); break;
    case EN_CRISTALINO: draw_en_cristalino(e, cx, cy, flash, dither); break;
    case EN_VAGALUME: draw_en_vagalume(e, cx, cy, flash, dither); break;
    case EN_ESCORPIAO: draw_en_escorpiao(e, cx, cy, flash, dither); break;
    default: break;
    }
    if (e->stun_t > 0) draw_stun_stars(cx, cy - 13);
}

/* ================================================================== chefes */
/* Chefes estilo web, desenhados 1:1 (sem escala irregular). */
static const char *const BOSS_ALDAN_MAP[] = {
    "...............r................",
    "...............r................",
    "..Z...........r1r...........Z...",
    "..Znn.........rnrr........nnZ...",
    "..Z..n.....nnnnnnnnn.....n..Z...",
    ".Z.Z..nn..nnnnnnnnnnn..nn..Z.Z..",
    ".Z..ZZ..nnnnnnnnnnnnnnn..ZZ..Z..",
    "......ZZnnnnnnnnnnnnnnnZZ.......",
    "........nnnnnnnnnnnnnnn.........",
    "........nDDDDDDDDDDDDDn.........",
    ".......nnDwyDDDDDDwyDDnn........",
    "........nDyyDDDDDDyyDDn.........",
    "........nDyyDDDDDDyyDDn.........",
    "........mmmmmmMMMmmmmmm.........",
    ".....Z...MMMMMMmMMMMMM....Z.....",
    "..ZZZZZZZ.ZmmmmmmmmmZZ.ZZZZZZZ..",
    ".ZZZZyZZZZmmmmmmmmmmmmZZZZyZZZZ.",
    ".ZZZZZZZZZmmmmmmmmmmmmZZZZZZZZZ.",
    "ZZZZZZZZZZZmmmmymmmmmZZZZZZZZZZZ",
    ".ZZZZZZZZZmmmmmymmmmmmZZZZZZZZZ.",
    ".ZZZZZZZZZmmmmyyymmmmmZZZZZZZZZ.",
    "..ZZZZZZZmmmmmyrymmmmmmZZZZZZZ..",
    "...RRZmmmmmmmyyyyymmmmmmmmZRR...",
    "...RRRmmmmmmyyyyyyymmmmmmRRRR...",
    "..RRRRmmmmmmmmmmmmmmmmmmmRRRRR..",
    "..RRRRMMMMMMMMMMMMMMMMMMMRRRRR..",
    "..RRRRRMMMMMMMMMMMMMMMMMRRRRRR..",
    "..RRRRRRUUUUUUyyyUUUUUU.RRRRRR..",
    ".RRRRRRRUUUUUUyyyUUUUUU.RRRRRRR.",
    ".RRRRRRRZZZMZZZMZZZMZZZRRRRRRRR.",
    ".RRRRRRRZZZ.ZZZMZZZ.ZZZRRRRRRRR.",
    ".RRRRRRRZZZ.ZZZ.ZZZ.ZZZRRRRRRRR.",
    "RRRRRRRRRMMMMM....MMMMMRRRRRRRRR",
    ".........MMMMM....MMMMM.........",
};
static const char *const BOSS_GOLEM_MAP[] = {
    "................................",
    "...............m................",
    "............mmmmmmm.............",
    "..........mmmmmmmmmmm...........",
    ".........mmmmmmmmmmmmm..........",
    ".........mmmmmmdmmmmmm..........",
    ".........mmwymmmdwymmm..........",
    "........mmmyymmmdyymmmm.........",
    ".......mmmmyymmmmdymmmmm........",
    ".......mmmmmmmmmmmmmmmmm........",
    "...M.7MMMmmmmmmmmmmmmmMMM7.M....",
    ".MMMMMMMMMmmdddddddmmMMMMMMMMM..",
    "MMM6MMMMMMMMdddddddMMMMMMMM6MMM.",
    "MMMMMMMMMMMMMMMmMMMMMMdMMMMMMMM.",
    "MMMMMMMMdMMMMMMcMMMMMMMdMMMMMMMM",
    "MMMMMMMMMdMMMMMcMMMMMMMdMMMMMMMM",
    "MMMMMMMMMdMMMMcccMMMMMMMdMMMMMMM",
    "MMMMMMMMMMdMMcccccMMMMMMMMMMMMMM",
    "MMMMMMMMMMMMMccwccMMMMMMMMMMMMMM",
    "MMMMMMMMMMMMcccccccMMMMMMMMMMMMM",
    "MMdMMMMMMMMbbbbbbbbbMMMMMMMMdMMM",
    "ddddddMMMMMMMbbbbbMMMMMMMddddddd",
    "dddddddMMMdMMMbbbMMMMMMMdddddddd",
    "dddddddddddddddbdddddddddddddddd",
    "dddddddddddddddddddddddddddddddd",
    "dddddddddddddddddddddddddddddddd",
    "ddddddd..ddddddddddddd.ddddddddd",
    "ddddddd..dddddddddddddd.dddddddd",
    "ddddddd..ddddd.d..ddddd.dddddddd",
    "dddddd...ddddd....ddddd..ddddddd",
};
static const char *const BOSS_ELIO_MAP[] = {
    ".............p..............",
    ".............p..............",
    "............ppp.............",
    "...........ppppp............",
    "...........pppppp...........",
    "..........pppyppp...........",
    ".........ppppppppp..........",
    ".........ppypypyppp.........",
    "........pppppppppppp........",
    ".......ppppppypppppp........",
    ".......vvvvvvvvvvvvvv.......",
    "......vvvvvvvvvvvvvvvv......",
    "....vvvvvvvvvsvvvvvvvvvv....",
    "....vvvvvvsssssssvvvvvvv....",
    "....vvvvvsssssssssvvvvvv....",
    "........sssssssssss.........",
    "........swJsssswJss.........",
    ".......ssJJssssJJsss........",
    "........sJJssssJJss.........",
    "........ssssswsssss.........",
    ".........sssswssss..........",
    "....v.....sswwwss......v....",
    "...vvv......wwww......vvv...",
    "..vvvvv....wwwww.....vvvvv..",
    "..vvvvv....wwywww....vvvvv..",
    "..vvvvv...wwwywwPw...vvvvv..",
    ".vvvvvvv..PwwywwwP..vvvvvvv.",
    "..vvvvv..vUUUyUUUvv..vvvvv..",
    "..vvvvv.vvUUUUUUUwvv.vvvvv..",
    "..vvvvvvvvwwwywwwwvvvvvvvv..",
    "...vvvvvvwwwwywwwwwvvvvvv...",
    "....vvvvvvvvvyvvvvvvvvvv....",
    "....vvvvvvvvvyvvvvvvvvvv....",
    "...vvvvvvvvvvvvvvvvvvvvvv...",
};
static const char *const BOSS_NAIARA_MAP[] = {
    "..........Q..Q..Q..Q..Q.........",
    "..........Q..Q..Q..Q..Q.........",
    "..........QQ.QQ6QQ.QQ.QQ........",
    ".........QQQQQQQQQQQQQQQQ.......",
    "Q........6666666666666........Q.",
    ".Q......666666666666666......Q..",
    ".cQ....66666666666666666....Qc..",
    ".Qcc...hhhhhhhhhhhhhhhh6...ccQ..",
    ".QQQcch6hwyhhhhhhhhwyhhhhccQQQ..",
    ".QQQQQhhhyyhhhhhhhhyyhhhhQQQQQ..",
    ".QQQQQhhhyyhhhhhhhhyyhhhhQQQQQ..",
    ".QQQQhhhhhhhhhhhhhhhhhhhhhQQQQ..",
    ".QQQQ.hhhhhhhhhahhhhhhhhh.QQQQ..",
    ".QQ...hhh6haaaaaaaaahh6hh...QQ..",
    ".Q....hhhawwwwwwwwwwwwwhh....Q..",
    ".......hhaawawawawawawhh........",
    ".......haaawawawawawawah........",
    "........HaawawawawawawH.........",
    ".........aaaaaaaaaaaaa..........",
    "...........a2222222a............",
    "............2222222.............",
    "..........AAAAAAAAAAAA..........",
    "...........aaaaaaaaaa...........",
    "............AAAAAAAA............",
    "................................",
    "................................",
};
static const char *const BOSS_ESPELHO_MAP[] = {
    ".........c.c.c.c.c.c........",
    ".........c.c.c.c.c.c........",
    ".........cccccccccccc.......",
    ".........ccccnccccccc.......",
    "........ccnnnnnnnccccc......",
    "........nnnnnnnnnnn.........",
    ".......nnnnnnnnnnnnn........",
    ".......nnnnnnnnnnnnn........",
    ".......nDwcDDDDwcDDn........",
    "......nnDccDDDDccDDnn.......",
    ".......nDccDDDDccDDn........",
    ".......nnnnnnnnnnnnn........",
    ".......mmmmmmmmmmmmm........",
    "........MMMMMMMMMMM.........",
    "....Z.....MMMmMMM......Z....",
    "..ZZZZZ..mmmmzmmmm...ZZZZZ..",
    ".ZZZZZZZmmmzzczzmmm.ZZZZZZZ.",
    ".ZZZZZZZmmwccccczmmmZZZZZZZ.",
    "ZZZZZZZZZzzwcccczzmZZZZZZZZZ",
    ".ZZZZZZZmzcwccccczmmZZZZZZZ.",
    ".ZZZZZZZmzccwcccczmmZZZZZZZ.",
    "..ZZZZZmmzccwcccczmmmZZZZZ..",
    "...NZmmmzccccwcccczmmmmZN...",
    "...NNmmmmzcccwccczmmmmNNN...",
    "..NNNmmmmzccccwcczmmmmNNNN..",
    "..NNNMMMMzccccwcczMMMMNNNN..",
    "..NNNNMMMzzccccwzzMMMNNNNN..",
    "..NNNNMMMMzccccczMMMMNNNNN..",
    "..NNNNN.MMMzzczzMMM..NNNNN..",
    ".NNNNNNNMMMMMMMMMMM.NNNNNNN.",
    ".NNNNNNNMMMMMMMMMMM.NNNNNNN.",
    ".NNNNNNNdddd....ddddNNNNNNN.",
    ".NNNNNNNdddd....ddddNNNNNNN.",
    "NNNNNNNNdddd....ddddNNNNNNNN",
};
static const char *const BOSS_ONDINA_MAP[] = {
    "............................",
    ".............y..............",
    "......NNNNNyyyyyNNNNN.......",
    "....NNNNNNNyyyyyNNNNNNN.....",
    "...NNNNNNNyyyDyyyNNNNNNN....",
    "..NNNNNNNNNyysyyNNNNNNNNN...",
    "...NNONNNNsssssssNNNNONN....",
    "...OOOOOysssssssssyOOOOO....",
    "...OOOOOsssssssssssOOOOO....",
    "..OOOOOOsssssssssssOOOOOO...",
    "...OOOOOswJsssswJssOOOOO....",
    "...OOOOssJJssssJJsssOOOO....",
    "..OOOOOOsJJssssJJssOOOOOO...",
    "...OOOOOsssssssssssOOOOO....",
    "...OOOOOsXsssssssXsOOOOO....",
    "..OOOOOOOsss222sssOOOOOOO...",
    "...OOOOO..sssssss..OOOOO....",
    "...OBOOO.....c.....OOOOB....",
    "..OBBBOOO....y....OOOOBBB...",
    "..BBBBBO....cyc....OOBBBBB..",
    "..BBBBBO...ybyby...OOBBBBB..",
    "..BBBBB...bbbybbb....BBBBB..",
    ".BBBBBBB..bbbybbbb..BBBBBBB.",
    "..BBBBB..bbybybybbb..BBBBB..",
    "..BBBBB.bbbbbybbbbb..BBBBB..",
    "..BBBBBrrrrryyyrrrrr.BBBBB..",
    "...BBB.rrrrryyyrrrrrb.BBB...",
    "....B.BrrrrryyyrrrrrBB.B....",
    ".....BBBBBBBByBBBBBBBBB.....",
    "....BBBBVVVVBBBBVVVVBBBB....",
    "........VVVV....VVVV........",
    "........VVVV....VVVV........",
};
static const char *const BOSS_VERME_MAP[] = {
    "....c......................c....",
    ".....cc..................cc.....",
    "......cccc.....w......cccc......",
    "......c..wwwwwwwwwwwww...c......",
    ".....c.wwwcwwwwcwwwwcwww.c......",
    ".....cwwwwcwwwwcwwwwcwwwwc......",
    "....wwwwwwwwwwwcwwwwcwwwwcw.....",
    "...zwwwwwJwwwzzczzzzwJzzzczz....",
    "...zcwwwJJwwzzczzzzzJJzzczzz....",
    "..zzczzzJJzzzzczzzzcJJzzczzzz...",
    "..zzczzzzczzzzczzzzczzccccccc...",
    "..zzczzzzccccccDcccccczzczzzz...",
    ".zzccccccwwwwwwwwwwwwwwwczzzzz..",
    "..zzczzzzcwDwDwDwDwDwzwzczzzz...",
    "..zzczzzzDwDwDwDwDwDwDwzczzzz...",
    "..zzczzzzDwDwDwDwDwDwDwzczzzz...",
    "...zczzzDDwDwDwDwDwDwDwzczzz....",
    "...czzzzcDzDzDzDzDzDzDzczzzz....",
    "...ccccccDzDzDzDzDzDzDzcccc.....",
    "...c..cccczDzDzDzDzDzczcc.......",
    "...c...cczzzzzzzzzzzzzzz........",
    ".........ccccccDcccccc..........",
    "...............c................",
    "................................",
};
static const char *const BOSS_ECLIPSE_MAP[] = {
    "........y..y..y..y..y.......",
    "........y..y.yyd.y..y.......",
    "........y..yyydddy..y.......",
    "........yy.yydddddy.yy......",
    "........yyyyyydddyy.yy......",
    ".......yyyyyyEydyyyyyyy.....",
    "....DDDDD.EEEEEEE.DDDDD.....",
    "....DDDDDEEEEEEEEEDDDDD.....",
    "....DDDDEEEEEEEEEEEDDDD.....",
    "....DDDDEEEEEEEEEEEDDDD.....",
    "....DDDDEwPEEEEwPEEDDDD.....",
    "....DDDEEPPEEEEPPEEEDDD.....",
    "....DDDDEPPEEEEPPEEDDDD.....",
    "....DDDDEEEEEEEEEEEDDDD.....",
    "....DDDDEXEEEEEEEXEDDDD.....",
    "....DDDDDEEE222EEEDDDDD.....",
    "....DDDDD.EEEyEEE.DDDDD.....",
    "....DDDDD...yyy...DDDDD.....",
    "....DDDDD.yyyNyyy.DDDDDD....",
    "...DDDDDDyyyyNyyyyyDDDDDD...",
    "..DDDDDyyyyxNNNyyyyyyDDDDD..",
    "..DDDDDDD.xyxNNN..xDDDDDDD..",
    "..DDDDD...NNNNNNNxyx.DDDDD..",
    ".DDDDDDDxNNNNNNNNN..DDDDDDD.",
    "..DDDDDxyxNNNNNNNNN..DDDDD..",
    "..DDDDD.DDDDDDDDDDDD.DDDDD..",
    "..DDDDDDDDDDDxDDDDDDDDDDDD..",
    "...DDDDDDDDDxyxDDDDDDDDDD...",
    "....DDxDDDDDDDDDDDDDxDDD....",
    "....DxyxDDDDDDDDDDDxyxDD....",
    "...DDDDDDDDDDDDDDDDDDDDDD...",
    "..DDDDDDDDDDDDDDDDDDDDDDDD..",
};

/* ---- chefes v13: Coruja do Moinho e Guardiao da Alvorada ---- */
static void draw_boss_coruja(const Boss *b, int cx, int cy, unsigned int flash) {
    int i, fury = b->max_hp > 0 && b->hp * 3 <= b->max_hp;
    int tele = b->telegraph > 0 || b->state == 1;
    int attack = (b->state == 2 || b->state >= 6);
    int tired = b->state == 3; /* pousada/vulneravel */
    int flap = (int)(sin(g.frame * (fury ? 0.34 : tele ? 0.10 : 0.18)) * 5);
    int bob = (int)(sin(g.frame * 0.12) * 2) + (tele ? 2 : 0);
    int wing_up = tired ? 9 : tele ? -9 : attack ? 7 : flap;
    shadow_ellipse(cx, cy + 19, 16);
    cy += bob;
    /* asas grandes em camadas de penas (abrem no telegrafo/mergulho) */
    for (i = 0; i < 2; i++) {
        int side = i ? 1 : -1, f;
        for (f = 0; f < 5; f++) {
            int wx = cx + side * (13 + f * 3);
            int wy = cy - 4 + wing_up + f * 3 + (attack ? f : 0);
            ellipse(wx, wy, 6 - f / 2, 4, ecol(flash, f & 1 ? C(110,69,37) : C(138,90,48)));
            ellipse(wx, wy - 1, 4 - f / 2, 2, ecol(flash, C(170,120,70)));
            if (!flash) px(wx + side * 3, wy + 2, C(74,46,26));
        }
        /* garras na ponta da asa em pose de ataque */
        if (attack || tele) {
            int gx = cx + side * 24, gy = cy + 8 + wing_up;
            line(gx, gy, gx + side * 3, gy + 4, ecol(flash, C(242,166,90)));
            line(gx, gy, gx - side * 1, gy + 5, ecol(flash, C(242,166,90)));
        }
    }
    /* rabo de penas */
    for (i = -2; i <= 2; i++)
        line(cx + i * 3, cy + 13, cx + i * 4, cy + 19,
             ecol(flash, i & 1 ? C(110,69,37) : C(138,90,48)));
    /* corpo: penas marrons, barriga clara escamada */
    ellipse(cx, cy + 2, 15, 16, ecol(flash, COL_OUT_SOFT));
    ellipse(cx, cy + 1, 14, 15, ecol(flash, C(138,90,48)));
    ellipse(cx, cy - 4, 12, 10, ecol(flash, C(170,120,70)));
    ellipse(cx, cy + 8, 9, 8, ecol(flash, C(240,220,180)));
    if (!flash) {
        int r, c;
        for (r = 0; r < 3; r++) for (c = -2; c <= 2; c++)
            px(cx + c * 4 + (r & 1) * 2, cy + 5 + r * 4, C(201,168,106));
        for (i = 0; i < 10; i++) { /* pintas das penas */
            int px_ = cx - 12 + irnd(i, 3, 71, 25);
            int py_ = cy - 10 + irnd(i, 7, 73, 14);
            px(px_, py_, C(110,69,37));
        }
    }
    /* tufos de orelha */
    line(cx - 9, cy - 13, cx - 13, cy - 20, ecol(flash, C(110,69,37)));
    line(cx - 8, cy - 13, cx - 11, cy - 19, ecol(flash, C(170,120,70)));
    line(cx + 9, cy - 13, cx + 13, cy - 20, ecol(flash, C(110,69,37)));
    line(cx + 8, cy - 13, cx + 11, cy - 19, ecol(flash, C(170,120,70)));
    /* disco facial claro em coracao */
    disc(cx - 6, cy - 7, 7, ecol(flash, C(247,237,210)));
    disc(cx + 6, cy - 7, 7, ecol(flash, C(247,237,210)));
    ellipse(cx, cy - 3, 8, 6, ecol(flash, C(247,237,210)));
    /* olhos enormes ambar (vermelhos na furia/telegrafo) */
    {
        unsigned int iris = (fury || tele) ? COL_RED : C(255,176,32);
        disc(cx - 6, cy - 7, 5, ecol(flash, COL_OUTLINE));
        disc(cx + 6, cy - 7, 5, ecol(flash, COL_OUTLINE));
        disc(cx - 6, cy - 7, 4, ecol(flash, iris));
        disc(cx + 6, cy - 7, 4, ecol(flash, iris));
        if (!flash) {
            int lx = g.px < cx ? -1 : 1; /* segue a Sofia com o olhar */
            disc(cx - 6 + lx, cy - 7, 2, COL_OUTLINE);
            disc(cx + 6 + lx, cy - 7, 2, COL_OUTLINE);
            px(cx - 8, cy - 10, COL_WHITE); px(cx + 4, cy - 10, COL_WHITE);
            if (tele || fury) { /* sobrancelhas bravas */
                line(cx - 11, cy - 13, cx - 2, cy - 10, C(74,46,26));
                line(cx + 11, cy - 13, cx + 2, cy - 10, C(74,46,26));
            }
            if (b->stun_t > 0 || tired) { /* olhos fechados, tonta/cansada */
                line(cx - 9, cy - 7, cx - 3, cy - 7, C(247,237,210));
                line(cx + 3, cy - 7, cx + 9, cy - 7, C(247,237,210));
            }
        }
    }
    /* bico curvo */
    ellipse(cx, cy - 1, 3, 2, ecol(flash, C(242,140,40)));
    px(cx, cy + 2, ecol(flash, C(201,100,30)));
    if (tele && !flash) { /* grito: linhas de som */
        int r = 16 + ((g.frame / 5) % 6);
        ring(cx, cy - 4, r, C(255,240,180));
        px(cx - r, cy - 4, COL_WHITE); px(cx + r, cy - 4, COL_WHITE);
    }
    /* garras dos pes */
    for (i = 0; i < 2; i++) {
        int side = i ? 1 : -1, t;
        for (t = -1; t <= 1; t++)
            line(cx + side * 7 + t * 3, cy + 16, cx + side * 7 + t * 4, cy + 20,
                 ecol(flash, C(242,166,90)));
    }
    if (!flash && ((g.frame / 18) % 3 == 0)) { /* peninha caindo */
        int fall = (g.frame / 4) % 16;
        px(cx - 14 + (fall & 1), cy + 6 + fall, C(240,220,180));
        px(cx - 13 + (fall & 1), cy + 6 + fall, C(201,168,106));
    }
}
static void draw_boss_guardiao(const Boss *b, int cx, int cy, unsigned int flash) {
    int i, fury = b->max_hp > 0 && b->hp * 3 <= b->max_hp;
    int tele = b->telegraph > 0 || b->state == 1;
    int attack = (b->state == 2 || b->state >= 6);
    int tired = b->state == 3; /* sem escudo de luz: cristal exposto */
    int breathe = (int)(sin(g.frame * 0.08) * 1.5);
    unsigned int gold = ecol(flash, C(232,184,64));
    unsigned int gold_d = ecol(flash, C(176,128,32));
    unsigned int gold_l = ecol(flash, C(255,230,140));
    unsigned int stone = ecol(flash, C(168,156,138));
    unsigned int stone_d = ecol(flash, C(116,104,88));
    shadow_ellipse(cx, cy + 20, 17);
    cy += breathe;
    /* raios do sol atras da cabeca, girando devagar */
    for (i = 0; i < 12; i++) {
        double a = i * 0.524 + g.frame * 0.012;
        int r1 = 13, r2 = (i & 1) ? 17 : 20;
        if (attack) r2 += 4;
        line(cx + (int)(cos(a) * r1), cy - 14 + (int)(sin(a) * r1),
             cx + (int)(cos(a) * r2), cy - 14 + (int)(sin(a) * r2),
             ecol(flash, i & 1 ? C(255,207,63) : C(255,236,150)));
    }
    disc(cx, cy - 14, 13, ecol(flash, C(255,220,110)));
    disc(cx, cy - 14, 11, ecol(flash, C(255,240,180)));
    /* bracos: lanca levantada no telegrafo, escudo-sol no outro */
    {
        int raise = tele ? -8 : attack ? 4 : 0;
        line(cx + 13, cy - 2, cx + 20, cy + 4 + raise, stone_d);
        line(cx + 13, cy - 3, cx + 20, cy + 3 + raise, gold);
        line(cx + 21, cy + 16 + raise, cx + 21, cy - 16 + raise, ecol(flash, C(120,84,44)));
        line(cx + 21, cy - 16 + raise, cx + 18, cy - 10 + raise, gold_l);
        line(cx + 21, cy - 16 + raise, cx + 24, cy - 10 + raise, gold_l);
        px(cx + 21, cy - 17 + raise, ecol(flash, COL_WHITE));
        line(cx - 13, cy - 2, cx - 19, cy + 5, stone_d);
        if (!tired) { /* escudo-sol (some quando vulneravel) */
            disc(cx - 22, cy + 6, 7, ecol(flash, COL_OUT_SOFT));
            disc(cx - 22, cy + 6, 6, gold);
            disc(cx - 22, cy + 6, 3, gold_l);
        } else if (!flash) {
            ring(cx - 22, cy + 6, 6, mix(getpx(cx - 16, cy + 6), COL_GOLD_L, 1, 2));
        }
        if (!flash) for (i = 0; i < 8; i++) {
            double a = i * 0.785 + g.frame * 0.02;
            if (!tired) px(cx - 22 + (int)(cos(a) * 5), cy + 6 + (int)(sin(a) * 5), gold_d);
        }
    }
    /* pernas de estatua + saia de placas */
    rect(cx - 10, cy + 10, 7, 9, stone);
    rect(cx + 3, cy + 10, 7, 9, stone);
    rect(cx - 10, cy + 10, 2, 9, ecol(flash, C(200,188,166)));
    rect(cx + 3, cy + 10, 2, 9, ecol(flash, C(200,188,166)));
    rect(cx - 11, cy + 18, 9, 3, gold_d);
    rect(cx + 2, cy + 18, 9, 3, gold_d);
    for (i = 0; i < 5; i++) {
        int px_ = cx - 12 + i * 6;
        rect(px_, cy + 7, 5, 6, i & 1 ? gold_d : gold);
        px(px_ + 2, cy + 12, gold_l);
    }
    /* torso dourado com placas e ombreiras */
    ellipse(cx, cy + 1, 16, 12, ecol(flash, COL_OUT_SOFT));
    ellipse(cx, cy, 15, 11, gold);
    ellipse(cx, cy - 3, 12, 8, gold_l);
    disc(cx - 14, cy - 5, 6, gold_d); disc(cx + 14, cy - 5, 6, gold_d);
    disc(cx - 14, cy - 6, 4, gold); disc(cx + 14, cy - 6, 4, gold);
    if (!flash) {
        line(cx - 10, cy + 3, cx - 3, cy + 8, gold_d);
        line(cx + 10, cy + 3, cx + 3, cy + 8, gold_d);
        px(cx - 8, cy - 6, COL_WHITE); px(cx + 11, cy - 8, COL_WHITE);
    }
    /* cristal de luz no peito: pulsa, carrega no telegrafo */
    {
        int pulse = (g.frame / 8) & 1;
        unsigned int cc = fury ? C(255,140,60) : C(255,236,150);
        if (tele) {
            int rr = 14 - ((g.frame / 3) % 10);
            ring(cx, cy, rr, COL_GOLD_L);
            ring(cx, cy, rr / 2 + 3, COL_WHITE);
        }
        if (attack && !flash) for (i = 0; i < 8; i++) {
            double a = i * 0.785 + g.frame * 0.05;
            line(cx + (int)(cos(a) * 7), cy + (int)(sin(a) * 7),
                 cx + (int)(cos(a) * 15), cy + (int)(sin(a) * 15), COL_GOLD_L);
        }
        draw_crystal(cx, cy, 1, ecol(flash, cc));
        if (tired && !flash) ring(cx, cy, 8 + ((g.frame / 6) % 3), COL_WHITE);
        if (!flash && pulse) { px(cx, cy - 7, COL_WHITE);
                               px(cx - 6, cy, COL_GOLD_L); px(cx + 6, cy, COL_GOLD_L); }
    }
    /* cabeca de estatua: elmo dourado, olhos de luz */
    ellipse(cx, cy - 14, 10, 11, ecol(flash, COL_OUT_SOFT));
    ellipse(cx, cy - 14, 9, 10, stone);
    ellipse(cx, cy - 18, 9, 6, gold);
    rect(cx - 9, cy - 20, 18, 3, gold_d);
    for (i = -2; i <= 2; i++) /* pontas da coroa solar */
        line(cx + i * 4, cy - 20, cx + i * 5, cy - 25 - (2 - abs(i)) * 2, gold);
    if (!flash) {
        unsigned int eye = (fury || tele) ? COL_RED : COL_GOLD_L;
        rect(cx - 5, cy - 15, 3, 2, eye);
        rect(cx + 2, cy - 15, 3, 2, eye);
        if (tele || fury) {
            line(cx - 6, cy - 18, cx - 1, cy - 16, stone_d);
            line(cx + 6, cy - 18, cx + 1, cy - 16, stone_d);
        }
        line(cx - 2, cy - 9, cx + 2, cy - 9, stone_d); /* boca serena */
        px(cx, cy - 12, ecol(flash, C(200,188,166)));   /* nariz */
        /* rachaduras de pedra (brilham na furia) */
        {
            unsigned int crack = fury ? C(255,150,60) : stone_d;
            line(cx - 7, cy - 10, cx - 4, cy - 6, crack);
            line(cx + 6, cy + 2, cx + 10, cy + 7, crack);
            line(cx - 12, cy + 4, cx - 8, cy + 8, crack);
            if (fury && ((g.frame / 6) & 1)) px(cx + 8, cy + 5, COL_GOLD_L);
        }
    }
    /* base de pedestal rachada */
    rect(cx - 16, cy + 21, 32, 3, stone_d);
    rect(cx - 16, cy + 21, 32, 1, ecol(flash, C(200,188,166)));
    if (!flash) { px(cx - 9, cy + 22, stone); px(cx + 6, cy + 22, stone); }
}
/* v16: Prisma, a Tecela — aranha de cristal tecendo fios de luz */
static void draw_boss_prisma(const Boss *b, int cx, int cy, unsigned int flash) {
    int bob = (int)(sin(g.frame * 0.1) * 2);
    int fury = b->phase;
    unsigned int body = flash ? flash : C(140,190,235);
    unsigned int dark = flash ? flash : C(80,120,190);
    unsigned int lite = flash ? flash : C(225,248,255);
    shadow_ellipse(cx, cy + 16, 13);
    cy += bob - 6;
    /* fios de luz p/ os cantos */
    if (!flash) {
        line(cx - 10, cy - 6, 12, PLAY_Y + 8, mix(getpx(30, PLAY_Y + 20), C(180,230,255), 1, 2));
        line(cx + 10, cy - 6, LW - 12, PLAY_Y + 8, mix(getpx(LW - 30, PLAY_Y + 20), C(180,230,255), 1, 2));
    }
    /* pernas longas articuladas */
    { int i; for (i = 0; i < 4; i++) {
        int sway = (int)(sin(g.frame * 0.18 + i * 1.4) * 2);
        line(cx - 8, cy + i * 3 - 4, cx - 17, cy - 8 + i * 6 + sway, dark);
        line(cx - 17, cy - 8 + i * 6 + sway, cx - 20, cy + 6 + i * 4, dark);
        line(cx + 8, cy + i * 3 - 4, cx + 17, cy - 8 + i * 6 - sway, dark);
        line(cx + 17, cy - 8 + i * 6 - sway, cx + 20, cy + 6 + i * 4, dark);
    } }
    /* abdomen facetado + cabeca */
    ellipse(cx, cy + 4, 11, 9, body);
    ellipse(cx - 3, cy, 7, 6, lite);
    line(cx - 10, cy + 8, cx, cy - 4, dark);
    line(cx + 10, cy + 8, cx, cy - 4, dark);
    disc(cx, cy - 8, 6, body);
    disc(cx - 2, cy - 10, 3, lite);
    /* cristais no dorso */
    line(cx - 6, cy - 2, cx - 10, cy - 13, lite);
    line(cx + 6, cy - 2, cx + 10, cy - 13, lite);
    line(cx, cy - 4, cx, cy - 16, lite);
    if (!flash) {
        if (b->state == 3) {        /* casulo: olhos fechados */
            line(cx - 4, cy - 8, cx - 1, cy - 8, C(30,50,90));
            line(cx + 1, cy - 8, cx + 4, cy - 8, C(30,50,90));
            draw_stun_stars(cx, cy - 18);
        } else {
            px(cx - 3, cy - 9, fury ? COL_RED : C(30,50,90));
            px(cx + 3, cy - 9, fury ? COL_RED : C(30,50,90));
            px(cx - 5, cy - 6, C(30,50,90)); px(cx + 5, cy - 6, C(30,50,90));
        }
        /* presas */
        line(cx - 2, cy - 3, cx - 3, cy, dark);
        line(cx + 2, cy - 3, cx + 3, cy, dark);
        if (fury && ((g.frame / 6) & 1)) px(cx, cy - 17, COL_WHITE);
    }
}
/* v16: Coracao de Cristal — nucleo pulsante com aneis orbitais */
static void draw_boss_coracao(const Boss *b, int cx, int cy, unsigned int flash) {
    int pulse = (int)(sin(g.frame * 0.14) * 1.5);
    int fury = b->phase;
    unsigned int body = flash ? flash : C(245,150,190);
    unsigned int dark = flash ? flash : C(200,90,150);
    unsigned int lite = flash ? flash : C(255,225,240);
    shadow_ellipse(cx, cy + 17, 12);
    cy -= 7;
    /* aneis de fragmentos orbitando */
    { int i; for (i = 0; i < 8; i++) {
        double a = g.frame * 0.03 + i * 0.785;
        int ox = cx + (int)(cos(a) * 19), oy = cy + (int)(sin(a) * 11);
        px(ox, oy, flash ? flash : C(190,235,255));
        px(ox, oy - 1, flash ? flash : COL_WHITE);
    } }
    if (b->state == 6 && !flash)    /* guarda: anel de cristal */
        ring(cx, cy, 16, C(159,232,255));
    /* coracao facetado */
    ellipse(cx - 6, cy - 5 + pulse / 2, 7, 6, body);
    ellipse(cx + 6, cy - 5 + pulse / 2, 7, 6, body);
    { int y; for (y = 0; y < 14; y++) {
        int w = 12 - y;
        rect(cx - w, cy - 2 + y, w * 2 + 1, 1, y < 5 ? body : dark);
    } }
    ellipse(cx - 5, cy - 7, 4, 3, lite);
    line(cx, cy - 10, cx, cy + 10, dark);
    line(cx - 11, cy - 2, cx, cy + 4, dark);
    line(cx + 11, cy - 2, cx, cy + 4, dark);
    /* cristal no topo */
    line(cx, cy - 12, cx - 4, cy - 19, lite);
    line(cx, cy - 12, cx + 4, cy - 19, lite);
    line(cx - 4, cy - 19, cx + 4, cy - 19, lite);
    if (!flash) {
        if (b->state == 3) {
            line(cx - 5, cy - 4, cx - 2, cy - 4, C(90,30,60));
            line(cx + 2, cy - 4, cx + 5, cy - 4, C(90,30,60));
            draw_stun_stars(cx, cy - 22);
        } else {
            px(cx - 4, cy - 5, fury ? COL_RED : C(90,30,60));
            px(cx + 4, cy - 5, fury ? COL_RED : C(90,30,60));
            px(cx - 4, cy - 6, COL_WHITE); px(cx + 4, cy - 6, COL_WHITE);
        }
        if (((g.frame / 10) & 1)) px(cx, cy - 20, COL_WHITE);
    }
}
static const char *boss_name(int boss) {
    switch (boss) {
    case BOSS_ALDAN:   return "Aldan";
    case BOSS_GOLEM:   return "Golem";
    case BOSS_ELIO:    return "Elio";
    case BOSS_NAIARA:  return "Naiara";
    case BOSS_ESPELHO: return g.lang ? "Mirror Knight" : "Cavaleiro-Espelho";
    case BOSS_ONDINA:  return g.lang ? "Captain Ondina" : "Capitã Ondina";
    case BOSS_VERME:   return g.lang ? "Glass Worm" : "Verme de Vidro";
    case BOSS_ECLIPSE: return g.lang ? "Eclipse Queen" : "Rainha do Eclipse";
    case BOSS_CORUJA: return g.lang ? "Windmill Owl" : "Coruja do Moinho";
    case BOSS_GUARDIAO: return g.lang ? "Guardian of Dawn" : "Guardião da Alvorada";
    case BOSS_PRISMA: return g.lang ? "Prisma, the Weaver" : "Prisma, a Tecelã";
    case BOSS_CORACAO: return g.lang ? "Crystal Heart" : "Coração de Cristal";
    default: return "";
    }
}
static void draw_boss(void) {
    const Boss *b = &g.boss;
    int cx, cy, i;
    unsigned int flash;
    if (!b->alive || b->boss == BOSS_NONE) return;
    cx = (int)(b->x + 0.5f); cy = (int)(b->y + 0.5f);
    flash = b->hurt_t > 0 ? COL_WHITE : 0;
    if (b->hurt_t > 0 || b->telegraph > 0)
        cx += (g.frame & 1) ? 1 : -1;          /* tremor: golpe/telegrafo */
    if (b->max_hp > 0 && b->hp * 3 <= b->max_hp)
        cy += ((g.frame / 6) & 1) ? -1 : 0;    /* furia: respiro rapido */
    /* telegrafo: marca pulsante no chao */
    if (b->telegraph > 0) {
        int tx = b->telegraph_x, ty = b->telegraph_y;
        int pulse = (g.frame / 4) & 1;
        if (tx < GRID_W && ty < GRID_H) { tx = tx * TILE + 5; ty = PLAY_Y + ty * TILE + 5; }
        ring(tx, ty, pulse ? 9 : 7, COL_RED);
        ring(tx, ty, 4, C(255,140,80));
        line(tx - 5, ty - 5, tx + 5, ty + 5, COL_RED);
        line(tx + 5, ty - 5, tx - 5, ty + 5, COL_RED);
        if (pulse) px(tx, ty, COL_WHITE);
    }
    /* furia: aura vermelha quando HP baixo */
    if (b->max_hp > 0 && b->hp * 3 <= b->max_hp) {
        for (i = 0; i < 10; i++) {
            double a = i * 0.628 + g.frame * 0.12;
            int X = cx + (int)(cos(a) * 15), Y = cy + (int)(sin(a) * 13);
            px(X, Y, i & 1 ? COL_RED : C(255,140,80));
            if ((g.frame + i) % 3 == 0) px(X, Y - 2, C(255,180,100));
        }
    }
    switch (b->boss) {
    case BOSS_ALDAN: {
        int bob = ((g.frame / 16) & 1) ? 0 : -1;
        shadow_ellipse(cx, cy + 18, 16);
        spr_c(cx, cy + bob, BOSS_ALDAN_MAP, 34, 0, COL_OUT_SOFT, flash);
        if (!flash) { /* espada + escudo com emblema */
            draw_blade(cx + 17, cy + 4 + bob, -0.5 + sin(g.frame * 0.05) * 0.3, 16, 0);
            draw_shield(cx - 17, cy + 5 + bob, 1);
        }
        break; }
    case BOSS_GOLEM: {
        int stunned = (b->state == 3 || b->state == 4);
        shadow_ellipse(cx, cy + 16, 17);
        spr_c(cx, cy, BOSS_GOLEM_MAP, 30, 0, COL_OUT_SOFT, flash);
        if (!flash) {
            if (stunned) {
                rect(cx - 6, cy - 9, 4, 3, C(60,60,70));
                rect(cx + 3, cy - 9, 4, 3, C(60,60,70));
                draw_stun_stars(cx, cy - 18);
            }
        }
        break; }
    case BOSS_ELIO: {
        int bob = (int)(sin(g.frame * 0.1) * 2);
        shadow_ellipse(cx, cy + 18, 14);
        spr_c(cx, cy + bob, BOSS_ELIO_MAP, 34, 0, COL_OUT_SOFT, flash);
        if (!flash) { /* cajado com orbe */
            line(cx + 19, cy + 16 + bob, cx + 19, cy - 10 + bob, C(96,60,32));
            line(cx + 18, cy + 16 + bob, cx + 18, cy - 10 + bob, C(130,86,46));
            disc(cx + 19, cy - 14 + bob, 5, C(164,100,224));
            disc(cx + 19, cy - 14 + bob, 3, C(210,170,255));
            px(cx + 17, cy - 16 + bob, COL_WHITE);
            if ((g.frame / 8) & 1) { px(cx + 19, cy - 21 + bob, COL_CYAN);
                                     px(cx + 25, cy - 14 + bob, COL_CYAN); }
            px(cx, cy - 10 + bob, COL_GOLD_L);
        }
        break; }
    case BOSS_NAIARA: {
        int bob = (int)(sin(g.frame * 0.12) * 2);
        if (b->state == 4) { /* submersa: ondulacao, barbatana e sombra */
            int rr = 9 + ((g.frame / 6) % 10);
            ellipse(cx, cy + 9, 16, 4, shade(getpx(cx, cy + 9), 3, 4));
            ellipse(cx, cy + 8, rr, rr / 3 + 1, C(190,242,255));
            ellipse(cx, cy + 8, rr / 2, rr / 6 + 1, C(120,214,248));
            /* barbatana dorsal cortando a agua */
            { int fh = 5 + (int)(sin(g.frame * 0.15) * 1.5);
              int fx;
              for (fx = -6; fx <= 6; fx++) {
                  int hh = fh - abs(fx) / 2;
                  if (hh > 0) rect(cx + fx, cy + 8 - hh, 1, hh,
                                   fx & 1 ? C(46,140,108) : C(92,202,160));
              }
              px(cx, cy + 8 - fh - 1, C(190,242,255)); }
            if ((g.frame / 8) & 1) { px(cx - 12, cy + 6, COL_WHITE);
                                     px(cx + 13, cy + 10, COL_WHITE); }
            break;
        }
        /* corpo serpenteando na agua */
        for (i = 0; i < 5; i++) {
            int sx = cx - 22 + i * 11;
            int sy = cy + 13 + (int)(sin(g.frame * 0.15 + i * 1.2) * 3);
            ellipse(sx, sy, 7, 4, i & 1 ? C(46,140,108) : C(92,202,160));
            ellipse(sx, sy + 2, 5, 2, C(190,242,220));
            px(sx - 2, sy - 3, C(190,242,255));
            ellipse(sx, sy + 4, 7, 1, C(220,248,255));
        }
        spr_c(cx, cy + bob, BOSS_NAIARA_MAP, 26, 0, COL_OUT_SOFT, flash);
        if (!flash) { /* presas + lingua */
            if ((g.frame / 24) % 2) {
                line(cx, cy + 8 + bob, cx, cy + 13 + bob, COL_RED);
                px(cx - 1, cy + 14 + bob, COL_RED); px(cx + 1, cy + 14 + bob, COL_RED);
            }
        }
        break; }
    case BOSS_ESPELHO: {
        int bob = ((g.frame / 16) & 1) ? 0 : -1;
        shadow_ellipse(cx, cy + 18, 15);
        spr_c(cx, cy + bob, BOSS_ESPELHO_MAP, 34, 0, COL_OUT_SOFT, flash);
        if (!flash) {
            draw_blade(cx + 19, cy + 3 + bob, 0.6 + sin(g.frame * 0.06) * 0.4, 16, COL_CYAN);
            /* brilho varrendo o espelho do peito */
            {
                int gx = cx - 4 + ((g.frame / 3) % 9);
                line(gx, cy + 7 + bob, gx - 3, cy + 1 + bob, COL_WHITE);
            }
            draw_shield(cx - 16, cy + 5 + bob, 0);
        }
        break; }
    case BOSS_ONDINA: {
        int bob = (int)(sin(g.frame * 0.12) * 2);
        if (b->state == 6) { /* redemoinho ao redor */
            int i2;
            for (i2 = 0; i2 < 14; i2++) {
                double a = i2 * 0.45 + g.frame * 0.25;
                int rr = 14 + (i2 % 3) * 5;
                px(cx + (int)(cos(a) * rr), cy + 8 + (int)(sin(a) * rr / 3),
                   i2 & 1 ? COL_WHITE : C(126,214,255));
            }
        }
        shadow_ellipse(cx, cy + 17, 15);
        spr_c(cx, cy + bob, BOSS_ONDINA_MAP, 32, 0, COL_OUT_SOFT, flash);
        if (!flash) {
            line(cx + 20, cy - 12 + bob, cx + 20, cy + 12 + bob, C(194,195,199));
            ring(cx + 20, cy - 14 + bob, 3, COL_GOLD);
            line(cx + 13, cy - 6 + bob, cx + 27, cy - 6 + bob, C(150,160,182));
            line(cx + 12, cy + 4 + bob, cx + 12, cy + 12 + bob, C(194,195,199));
            line(cx + 28, cy + 4 + bob, cx + 28, cy + 12 + bob, C(194,195,199));
            line(cx + 12, cy + 12 + bob, cx + 28, cy + 12 + bob, C(194,195,199));
            px(cx + 11, cy + 3 + bob, COL_WHITE); px(cx + 29, cy + 3 + bob, COL_WHITE);
            if ((g.frame / 8) & 1) { px(cx - 16, cy + 14, COL_WHITE); px(cx + 15, cy + 16, C(191,234,255)); }
            draw_blade(cx - 20, cy + 2 + bob, 2.6, 14, COL_CYAN);
        }
        break; }
    case BOSS_VERME: {
        int bob = (int)(sin(g.frame * 0.18) * 3); int i2;
        if (b->state == 4) { /* enterrado: monte de vidro rachando */
            ellipse(cx, cy + 8, 16, 5, C(232,198,128));
            line(cx - 10, cy + 8, cx - 2, cy + 4, C(191,234,255));
            line(cx - 2, cy + 4, cx + 6, cy + 7, COL_WHITE);
            line(cx + 6, cy + 7, cx + 12, cy + 5, C(191,234,255));
            if ((g.frame / 6) & 1) px(cx, cy + 2, COL_WHITE);
            break;
        }
        for (i2 = 4; i2 >= 1; i2--) {
            int sx = cx - i2 * 13, sy = cy + 10 + (int)(sin(g.frame * 0.15 + i2 * 1.3) * 4);
            ellipse(sx, sy, 9 - i2, 6 - i2 / 2, i2 & 1 ? C(168,216,240) : C(191,234,255));
            px(sx - 3, sy - 3, COL_WHITE);
        }
        shadow_ellipse(cx, cy + 16, 16);
        spr_c(cx, cy + bob, BOSS_VERME_MAP, 24, 0, COL_OUT_SOFT, flash);
        if (!flash) {
            px(cx - 12, cy - 10 + bob, COL_WHITE); px(cx + 13, cy - 6 + bob, C(255,236,39));
            if ((g.frame / 7) & 1) px(cx, cy - 16 + bob, COL_WHITE);
        }
        break; }
    case BOSS_ECLIPSE: {
        int bob = (int)(sin(g.frame * 0.1) * 2); int i2;
        if (b->state == 6) flash = C(29,24,54); /* sombra invulneravel */
        if (b->state == 3) { /* sino: vulneravel, halo dourado */
            ring(cx, cy + bob, 24, COL_GOLD_L);
            ring(cx, cy + bob, 20, COL_GOLD);
        }
        for (i2 = 0; i2 < 12; i2++) {
            double a = i2 * 0.524 + g.frame * 0.02;
            int X = cx + (int)(cos(a) * 24), Y = cy - 4 + bob + (int)(sin(a) * 20);
            px(X, Y, cos(a) > 0 ? COL_GOLD_L : C(180,140,232));
            if ((g.frame / 6 + i2) % 3 == 0) px(X, Y - 1, COL_WHITE);
        }
        shadow_ellipse(cx, cy + 18, 15);
        spr_c(cx, cy + bob, BOSS_ECLIPSE_MAP, 32, 0, COL_OUT_SOFT, flash);
        if (!flash) {
            px(cx, cy - 17 + bob, COL_GOLD_L);
            line(cx + 20, cy + 14 + bob, cx + 20, cy - 10 + bob, C(61,68,104));
            disc(cx + 20, cy - 14 + bob, 5, COL_GOLD);
            disc(cx + 22, cy - 15 + bob, 4, C(29,43,83));
            draw_blade(cx - 20, cy + 2 + bob, -2.6, 15, COL_GOLD_L);
        }
        break; }
    case BOSS_CORUJA: draw_boss_coruja(b, cx, cy, flash); break;
    case BOSS_GUARDIAO: draw_boss_guardiao(b, cx, cy, flash); break;
    case BOSS_PRISMA: draw_boss_prisma(b, cx, cy, flash); break;
    case BOSS_CORACAO: draw_boss_coracao(b, cx, cy, flash); break;
    default: break;
    }
    if (b->stun_t > 0) draw_stun_stars(cx, cy - 21);
    else if (b->state == 3 && b->boss == BOSS_ESPELHO)
        draw_stun_stars(cx, cy - 21);
    /* barra do chefe estilo web: caixa marinho moldura dourada,
     * nome dourado em cima, barra vermelha com filete laranja */
    if (b->max_hp > 0) {
        int w = 112, x = 80 - w / 2, y = PLAY_Y + 1;
        int bw = w - 8, fill = bw * b->hp / b->max_hp;
        const char *bn = boss_name(b->boss);
        if (fill < 0) fill = 0;
        if (fill > bw) fill = bw;
        banner_panel(x, y, w, 19);
        if (render_text_w(bn, 1) > w - 12) text_cond_c(80, y + 2, bn, COL_GOLD);
        else text_c(80, y + 2, bn, COL_GOLD, 1);
        rect(x + 4, y + 12, bw, 4, C(58,13,24));       /* #3a0d18 */
        if (fill > 0) {
            rect(x + 4, y + 12, fill, 4, COL_RED);     /* #e81f4e */
            rect(x + 4, y + 12, fill, 1, C(255,123,28)); /* #ff7b1c */
        }
        for (i = 1; i < b->max_hp && i < 32; i++)
            rect(x + 4 + bw * i / b->max_hp, y + 12, 1, 4, C(20,4,10));
    }
}

/* ==================================================================== tiles */
typedef struct {
    unsigned int floor, floor2, speck, wall, wall_d, wall_l, trim;
} ThemePal;
static const ThemePal THEMES[17] = {
 /* VILA     */ { C(150,190,92),  C(138,180,82),  C(190,220,120), C(44,110,66),   C(28,78,48),    C(86,156,92),   C(196,72,56) },
 /* PRADARIA */ { C(185,196,104), C(172,184,92),  C(216,224,140), C(23,79,74),    C(16,58,54),    C(63,154,140),  C(255,207,63) },
 /* FLORESTA */ { C(62,125,120),  C(53,113,108),  C(121,180,115), C(20,70,66),    C(13,50,48),    C(46,120,110),  C(150,220,170) },
 /* RIO      */ { C(150,190,92),  C(138,180,82),  C(190,220,120), C(110,124,138), C(78,92,106),   C(156,170,182), C(255,214,120) },
 /* MASMORRA */ { C(46,53,87),    C(41,48,78),    C(74,84,120),   C(61,68,104),   C(35,41,67),    C(91,102,148),  C(201,147,10) },
 /* PEDRA    */ { C(190,164,126), C(176,150,112), C(220,196,154), C(140,110,84),  C(104,80,58),   C(188,156,118), C(230,200,150) },
 /* TEMPLO   */ { C(222,214,190), C(208,198,170), C(244,238,218), C(132,152,156), C(94,114,120),  C(190,210,210), C(64,180,190) },
 /* LAGO     */ { C(220,184,126), C(210,171,110), C(242,214,162), C(96,150,140),  C(64,112,104),  C(140,196,184), C(120,224,248) },
 /* GELO     */ { C(196,232,244), C(174,220,240), C(240,252,255), C(143,200,224), C(90,158,196),  C(196,232,244), C(255,255,255) },
 /* RUINA    */ { C(168,140,120), C(154,126,106), C(200,176,150), C(150,104,76),  C(110,74,52),   C(196,154,120), C(110,170,110) },
 /* SEGREDO  */ { C(43,36,68),    C(37,30,60),    C(92,74,140),   C(58,49,89),    C(30,24,54),    C(87,74,125),   COL_GOLD },
 /* PORTO    */ { C(185,140,92),  C(170,126,80),  C(216,178,122), C(107,68,35),   C(74,44,22),    C(160,108,60),  C(41,173,255) },
 /* DESERTO  */ { C(242,214,150), C(232,198,128), C(255,240,200), C(191,234,255), C(126,190,220), C(255,255,255), C(255,163,0) },
 /* TORRE    */ { C(37,30,60),    C(44,36,72),    C(126,214,255), C(58,49,89),    C(30,24,54),    C(96,82,140),   COL_GOLD },
 /* ARENA    */ { C(216,178,110), C(202,162,96),  C(242,214,160), C(150,104,76),  C(110,74,52),   C(196,154,120), COL_RED },
 /* GIRASSOL */ { C(168,186,104), C(158,176,96),  C(206,214,150), C(74,132,74),   C(54,106,60),   C(126,178,104), C(214,186,110) },
 /* CRISTAL  */ { C(52,58,96),    C(46,52,88),    C(126,214,255), C(70,76,124),   C(42,46,84),    C(120,140,200), C(159,232,255) },
};
static const ThemePal *theme_pal(void) {
    int t = ROOMS[g.room].theme;
    if (t < 0 || t > 16) t = 0;
    return &THEMES[t];
}
static char grid_at(int tx, int ty) {
    if (tx < 0 || tx >= GRID_W || ty < 0 || ty >= GRID_H) return '#';
    if (!ROOMS[g.room].grid[ty]) return '#';
    return ROOMS[g.room].grid[ty][tx];
}
static int is_wallish(char ch) {
    return ch == '#' || ch == 'H' || ch == 'X' || ch == 'D' || ch == 'T' ||
           ch == 'R' || ch == 'P' || ch == 'G' || ch == 'V' || ch == 'K';
}
/* contorno sutil pulsante (interagiveis): cor oscila devagar */
static unsigned int pulse_col(void) {
    int ph = (g.frame / 6) % 8;
    int t = ph < 4 ? ph : 7 - ph;
    return mix(C(196,164,96), COL_GOLD_L, t, 3);
}
static void pulse_frame(int x, int y, int w, int h) {
    unsigned int c = pulse_col();
    int i;
    for (i = 0; i < w; i++) {
        if (((i + g.frame / 6) & 3) != 3) { px(x + i, y, c); px(x + i, y + h - 1, c); }
    }
    for (i = 0; i < h; i++) {
        if (((i + g.frame / 6) & 3) != 3) { px(x, y + i, c); px(x + w - 1, y + i, c); }
    }
}

/* caminho alinhado as portas (como na web); saida secreta (lock 4)
 * nunca gera caminho do lado de fora: nada denuncia a parede. */
static int is_path_tile(int tx, int ty) {
    const RoomDef *rd = &ROOMS[g.room];
    if ((rd->exit_n.to >= 0 && rd->exit_n.lock != 4) ||
        (rd->exit_s.to >= 0 && rd->exit_s.lock != 4))
        if (tx == 7 || tx == 8) return 1;
    if ((rd->exit_w.to >= 0 && rd->exit_w.lock != 4) ||
        (rd->exit_e.to >= 0 && rd->exit_e.lock != 4))
        if (ty == 4 || ty == 5) {
            if (rd->boss != BOSS_NONE && (tx < 5 || tx > 10)) return 0;
            return 1;
        }
    return 0;
}

/* girassol alto: caule curvo, folhas, petalas e miolo de sementes;
 * a cabeca pende/balanca e vira p/ o sol (canto superior direito) */
static void draw_sunflower(int cx, int base_y, int hgt, int phase) {
    int sway = (int)(sin(g.frame * 0.045 + phase * 1.7) * 2.0);
    int hx = cx + sway + 1, hy = base_y - hgt;
    int i;
    line(cx, base_y, cx + sway / 2, base_y - hgt / 2, C(74,132,74));
    line(cx + sway / 2, base_y - hgt / 2, hx, hy + 3, C(92,150,84));
    /* folhas */
    ellipse(cx - 3 + sway / 2, base_y - hgt / 3, 3, 1, C(92,150,84));
    ellipse(cx + 3 + sway / 2, base_y - hgt * 2 / 3, 3, 1, C(74,132,74));
    /* petalas suaves ao redor do miolo (v14: menos chamativo) */
    for (i = 0; i < 8; i++) {
        double a = i * 0.785 + sway * 0.06;
        int px_ = hx + (int)(cos(a) * 4), py_ = hy + (int)(sin(a) * 4);
        disc(px_, py_, 1, i & 1 ? C(232,196,96) : C(220,182,84));
    }
    disc(hx, hy, 3, C(122,86,52));
    disc(hx, hy, 2, C(146,104,64));
    px(hx - 1, hy - 1, C(74,46,26)); px(hx + 1, hy, C(74,46,26));
    px(hx, hy + 2, C(74,46,26)); px(hx + 2, hy - 2, C(170,120,70));
    if (((g.frame / 20) + phase) % 5 == 0) px(hx + 5, hy - 4, COL_WHITE);
}
static void draw_floor_tile(int x, int y, int tx, int ty, int alt) {
    const ThemePal *tp = theme_pal();
    int theme = ROOMS[g.room].theme;
    unsigned int base = ((tx + ty) & 1) ? tp->floor2 : tp->floor;
    int i, h1 = irnd(tx, ty, g.room, 100);
    (void)alt;
    if (is_path_tile(tx, ty) && theme == TH_CRISTAL &&
        ROOMS[g.room].boss == BOSS_NONE) {
        rect(x, y, TILE, TILE, (tx + ty) & 1 ? C(74,84,130) : C(66,76,120));
        rect(x, y, TILE, 1, C(120,150,200));
        if (h1 > 70) px(x + 5, y + 5, C(190,235,255));
        return;
    }
    if (is_path_tile(tx, ty) && theme != TH_GELO) {
        if (ROOMS[g.room].boss != BOSS_NONE || theme == TH_TEMPLO) {
            /* tapete vermelho com barra dourada */
            rect(x, y, TILE, TILE, (tx + ty) & 1 ? C(140,34,56) : C(126,31,52));
            if (tx == 7) rect(x, y, 1, TILE, C(201,147,10));
            if (tx == 8) rect(x + 9, y, 1, TILE, C(201,147,10));
            if (ty == 4) rect(x, y, TILE, 1, C(201,147,10));
            if (ty == 5) rect(x, y + 9, TILE, 1, C(201,147,10));
            if (h1 > 55) { px(x + 4, y + 4, C(255,207,63)); px(x + 5, y + 5, C(201,147,10)); }
            return;
        }
        if (theme == TH_MASMORRA || theme == TH_SEGREDO || theme == TH_RUINA) {
            rect(x, y, TILE, TILE, (tx + ty) & 1 ? C(58,65,102) : C(52,59,94));
            rect(x, y, TILE, 1, C(90,100,140));
            rect(x, y + 9, TILE, 1, C(30,36,62));
            if (h1 > 80) px(x + 5, y + 5, C(126,214,255));
            return;
        }
        if (theme == TH_PORTO || theme == TH_DESERTO || theme == TH_TORRE || theme == TH_ARENA) {
            rect(x, y, TILE, TILE, theme == TH_TORRE ? C(74,62,110) :
                 theme == TH_ARENA ? C(188,140,84) : shade(tp->floor, 4, 5));
            { unsigned int edge = theme == TH_TORRE ? tp->trim : shade(tp->floor, 2, 3);
              if (tx == 7) rect(x, y, 1, TILE, edge);
              if (tx == 8) rect(x + 9, y, 1, TILE, edge);
              if (ty == 4) rect(x, y, TILE, 1, edge);
              if (ty == 5) rect(x, y + 9, TILE, 1, edge); }
            if (h1 > 70) px(x + 5, y + 5, COL_WHITE);
            return;
        }
        if (theme == TH_PEDRA || theme == TH_LAGO) {
            rect(x, y, TILE, TILE, (tx + ty) & 1 ? C(196,154,98) : C(186,144,88));
            px(x + 2 + h1 % 6, y + 5, C(154,116,64));
            rect(x, y, TILE, 1, C(255,240,200));
            return;
        }
        /* caminho de terra avermelhada (quente nos campos) */
        if (theme == TH_GIRASSOL) {
            rect(x, y, TILE, TILE, h1 > 50 ? C(198,164,110) : C(188,154,100));
            px(x + 1 + h1 % 8, y + 2 + (h1 / 7) % 6, C(168,132,84));
            px(x + 2 + (h1 / 3) % 7, y + 1 + (h1 / 11) % 8, C(220,190,142));
            if (tx == 7) rect(x, y, 1, TILE, C(140,158,92));
            if (tx == 8) rect(x + 9, y, 1, TILE, C(140,158,92));
            if (ty == 4) rect(x, y, TILE, 1, C(140,158,92));
            if (ty == 5) rect(x, y + 9, TILE, 1, C(140,158,92));
            return;
        }
        rect(x, y, TILE, TILE, h1 > 50 ? C(181,126,78) : C(168,116,63));
        px(x + 1 + h1 % 8, y + 1 + (h1 / 7) % 8, C(138,90,48));
        px(x + 1 + (h1 / 3) % 8, y + 1 + (h1 / 11) % 8, C(216,168,104));
        if (h1 > 74) ellipse(x + 5, y + 5, 2, 1, C(156,148,132));
        if (tx == 7) rect(x, y, 1, TILE, shade(C(181,126,78), 3, 4));
        if (tx == 8) rect(x + 9, y, 1, TILE, shade(C(181,126,78), 3, 4));
        if (ty == 4) rect(x, y, TILE, 1, shade(C(181,126,78), 3, 4));
        if (ty == 5) rect(x, y + 9, TILE, 1, shade(C(181,126,78), 3, 4));
        return;
    }
    if (theme == TH_GIRASSOL) {
        /* pradaria dourada viva: capim dourado balancando, polen */
        int sway = (int)(sin(g.frame * 0.05 + tx * 1.3 + ty) * 1.5);
        rect(x, y, TILE, TILE, base);
        rect(x, y + 7, TILE, 3, shade(base, 6, 7));
        if (grid_at(tx, ty - 1) != '~') rect(x, y, TILE, 2, tint(base, 1, 6));
        { int gx = x + 1 + h1 % 7, gy = y + 8;
          line(gx, gy, gx - 1 + sway, gy - 3, C(150,176,96));
          line(gx + 2, gy, gx + 2 + sway, gy - 4, C(176,196,116));
          line(gx + 4, gy, gx + 5 + sway, gy - 2, C(132,160,88)); }
        if (h1 > 90) { /* florzinha discreta, bem menos frequente */
            int fx = x + 2 + (h1 / 3) % 6, fy = y + 3 + (h1 / 5) % 4;
            px(fx - 1, fy, C(226,200,120)); px(fx + 1, fy, C(226,200,120));
            px(fx, fy - 1, C(240,222,160)); px(fx, fy + 1, C(226,200,120));
            px(fx, fy, C(110,69,37));
        } else if (h1 < 9) {
            px(x + 3, y + 4, C(255,255,255)); px(x + 6, y + 6, C(248,190,220));
        }
        if (((g.frame / 16) + tx * 3 + ty * 5) % 11 == 0)
            px(x + 2 + ((g.frame / 8 + tx) % 6), y + 2, C(255,240,180));
        return;
    }
    if (theme == TH_CRISTAL) {
        /* pedra azulada da caverna, veios e brilhinhos de cristal */
        rect(x, y, TILE, TILE, base);
        rect(x, y + 9, TILE, 1, shade(base, 2, 3));
        if (h1 > 62) line(x + 1, y + 7, x + 4 + h1 % 4, y + 3,
                          C(90,140,190));
        if (((g.frame / 14) + tx * 3 + ty * 7) % 9 == 0)
            px(x + 2 + h1 % 6, y + 2 + (h1 / 9) % 5, C(210,245,255));
        else if (h1 > 88) px(x + 5, y + 5, C(159,232,255));
        return;
    }
    if (theme == TH_PORTO) {
        rect(x, y, TILE, TILE, base);
        rect(x, y + 3, TILE, 1, shade(base, 2, 3));
        rect(x, y + 7, TILE, 1, shade(base, 2, 3));
        px(x + 1, y + 1, C(74,44,22)); px(x + 8, y + 5, C(74,44,22));
        px(x + 2 + h1 % 6, y + 5, tint(base, 1, 5));
        if (h1 > 86) { px(x + 5, y + 8, C(41,173,255)); px(x + 6, y + 8, COL_WHITE); }
        return;
    }
    if (theme == TH_DESERTO) {
        rect(x, y, TILE, TILE, base);
        line(x, y + 7 - (tx & 1), x + 9, y + 5 + (ty & 1), shade(base, 5, 6));
        px(x + 2 + h1 % 6, y + 3, COL_WHITE);
        if (h1 > 62) px(x + 7 - h1 % 5, y + 7, C(191,234,255));
        if (h1 < 10) { px(x + 4, y + 5, C(126,214,255)); px(x + 5, y + 4, COL_WHITE); }
        return;
    }
    if (theme == TH_TORRE) {
        rect(x, y, TILE, TILE, base);
        frame_rect(x, y, TILE, TILE, shade(base, 1, 2));
        if (h1 > 78) { ring(x + 5, y + 5, 2, C(201,147,10)); px(x + 6, y + 4, base); }
        else if (h1 < 14) px(x + 3 + h1 % 5, y + 6, C(180,140,232));
        return;
    }
    if (theme == TH_ARENA) {
        rect(x, y, TILE, TILE, base);
        ellipse(x + 3 + h1 % 5, y + 6, 2, 1, shade(base, 5, 6));
        px(x + 2 + h1 % 7, y + 2, tint(base, 1, 5));
        if (h1 > 88) px(x + 6, y + 4, COL_RED);
        return;
    }
    rect(x, y, TILE, TILE, base);
    rect(x, y + 7, TILE, 3, shade(base, 5, 6));
    if (grid_at(tx, ty - 1) != '~') rect(x, y, TILE, 2, tint(base, 1, 5));
    if (theme == TH_MASMORRA || theme == TH_TEMPLO || theme == TH_RUINA ||
        theme == TH_SEGREDO || theme == TH_PEDRA) {
        /* lajota trabalhada: luz no topo, sombra embaixo/direita */
        rect(x, y, TILE, 1, tint(base, 1, 8));
        rect(x, y + 9, TILE, 1, shade(base, 2, 3));
        rect(x + 9, y, 1, TILE, shade(base, 3, 4));
        if (h1 > 84) { /* rachadura */
            line(x + 2, y + 2, x + 5, y + 5, shade(base, 1, 2));
            line(x + 5, y + 5, x + 4, y + 8, shade(base, 1, 2));
        } else if (h1 < 12) {
            ellipse(x + 4, y + 6, 2, 1, shade(base, 5, 6));
            px(x + 7, y + 3, tint(base, 1, 5));
        }
        if (theme == TH_SEGREDO && h1 > 72) px(x + 3, y + 4, C(126,214,255));
        return;
    }
    if (theme == TH_GELO) {
        rect(x, y, TILE, 1, C(255,255,255));
        if (h1 > 70) {
            line(x + 1, y + 3, x + 5, y + 5, C(120,180,215));
            line(x + 5, y + 5, x + 8, y + 4, C(120,180,215));
        } else if (h1 < 14) px(x + 5, y + 5, COL_WHITE);
        return;
    }
    if (theme == TH_LAGO) {
        px(x + 2 + h1 % 6, y + 3, C(196,154,98));
        px(x + 7 - h1 % 4, y + 7, C(196,154,98));
        if (h1 > 84) { ellipse(x + 5, y + 6, 2, 1, C(242,228,200));
                       line(x + 3, y + 6, x + 7, y + 6, C(201,168,106)); }
        else if (h1 < 10) { /* tufo seco */
            line(x + 4, y + 8, x + 3, y + 5, C(168,160,78));
            line(x + 5, y + 8, x + 5, y + 4, C(184,176,94));
            line(x + 6, y + 8, x + 7, y + 5, C(168,160,78));
        }
        return;
    }
    /* grama/pradaria/floresta: um tufo por tile, flor ou pedrinha raras */
    {
        int gx = x + 1 + h1 % 7, gy = y + 5 + (h1 / 9) % 4;
        unsigned int gc = theme == TH_FLORESTA ? C(121,180,115) :
                          theme == TH_PRADARIA ? C(138,154,72) : C(96,164,76);
        if (h1 % 5 != 0) {
            line(gx, gy, gx - 1, gy - 3, gc);
            line(gx + 1, gy, gx + 1, gy - 3, tint(gc, 1, 6));
            line(gx + 2, gy, gx + 3, gy - 2, gc);
        }
        if (h1 > 86) {
            static const unsigned int FC[4] = {
                C(255,119,168), COL_WHITE, C(255,157,92), C(232,31,78) };
            int fx = x + 2 + (h1 / 3) % 6, fy = y + 2 + (h1 / 5) % 5;
            px(fx - 1, fy, FC[h1 & 3]); px(fx + 1, fy, FC[h1 & 3]);
            px(fx, fy - 1, FC[h1 & 3]); px(fx, fy + 1, FC[h1 & 3]);
            px(fx, fy, C(255,207,63));
        } else if (h1 < 8) {
            ellipse(x + 5, y + 6, 2, 1, C(168,162,144));
            px(x + 4, y + 5, C(200,194,174));
        }
    }
    (void)i;
}
static void draw_wall_tile(int x, int y, int tx, int ty, int cracked) {
    const ThemePal *tp = theme_pal();
    int theme = ROOMS[g.room].theme;
    int above_wall = is_wallish(grid_at(tx, ty - 1));
    int below_wall = is_wallish(grid_at(tx, ty + 1));
    if (theme == TH_GIRASSOL) {
        /* cerca viva densa de girassois + cerca de madeira atras */
        int i;
        rect(x, y, TILE, TILE, C(70,126,72));
        rect(x, y + 6, TILE, 2, C(138,106,72));
        rect(x, y + 2, TILE, 1, C(154,120,84));
        for (i = 0; i < 3; i++) {
            int cx = x + 1 + ((i * 29 + irnd(tx, ty, i, 5)) % 9);
            int cy = y + 2 + ((i * 17 + irnd(tx, ty, i + 9, 5)) % 7);
            disc(cx, cy, 3, i & 1 ? C(92,150,84) : C(78,136,76));
            px(cx - 1, cy - 2, C(150,196,132));
        }
        if (irnd(tx, ty, 31, 6) == 0) { /* girassol discreto na cerca */
            int fx = x + 2 + irnd(tx, ty, 32, 6);
            int fy = y + 2 + irnd(tx, ty, 33, 5);
            int sway = (int)(sin(g.frame * 0.05 + tx + ty) * 1.0);
            disc(fx + sway, fy, 2, C(220,182,84));
            disc(fx + sway, fy, 1, C(122,86,52));
        }
        if (!above_wall) rect(x, y, TILE, 1, C(150,196,132));
        if (!below_wall) rect(x, y + 9, TILE, 1, C(54,104,60));
    } else if (theme == TH_PRADARIA || theme == TH_FLORESTA || theme == TH_VILA ||
        theme == TH_RIO) {
        /* cerca viva: copas redondas sobrepostas, luz em cima */
        int i;
        rect(x, y, TILE, TILE, tp->wall_d);
        for (i = 0; i < 5; i++) {
            int cx = x + 1 + ((i * 37 + irnd(tx, ty, i, 5)) % 9);
            int cy = y + 2 + ((i * 23 + irnd(tx, ty, i + 9, 5)) % 7);
            disc(cx, cy, 3, i & 1 ? tp->wall : shade(tp->wall, 6, 7));
            px(cx - 1, cy - 2, tp->wall_l);
            px(cx, cy - 2, tint(tp->wall_l, 1, 4));
        }
        if (irnd(tx, ty, 31, 7) == 0) px(x + 3, y + 4, C(255,119,168));
        if (!above_wall) rect(x, y, TILE, 1, tp->wall_l);
        if (!below_wall) { rect(x, y + 9, TILE, 1, shade(tp->wall_d, 2, 3));
                            rect(x, y + 8, TILE, 1, tp->wall_d); }
    } else if (theme == TH_ARENA) {
        int i2;
        rect(x, y, TILE, TILE, tp->wall_d);
        rect(x, y, TILE, 3, tp->wall); rect(x, y + 4, TILE, 3, shade(tp->wall,5,6));
        rect(x, y + 8, TILE, 2, tp->wall_l);
        for (i2 = 0; i2 < 4; i2++) {
            int cx2 = x + 1 + i2 * 3, cy2 = y + 1 + ((i2 + tx + ty) & 1) * 4;
            static const unsigned int CROWD[4] = { C(255,119,168), C(41,173,255), C(255,207,63), C(0,228,54) };
            px(cx2, cy2, C(255,204,170)); px(cx2, cy2 + 1, CROWD[(i2+tx+ty)&3]);
            if (((g.frame / 9) + i2 + tx) % 3 == 0) px(cx2, cy2 - 1, COL_WHITE);
        }
        if (!below_wall) rect(x, y + 9, TILE, 1, COL_GOLD_D);
    } else if (theme == TH_DESERTO) {
        rect(x, y, TILE, TILE, C(150,210,235));
        line(x + 1, y + 9, x + 4, y + 1, COL_WHITE);
        line(x + 5, y + 9, x + 8, y + 2, C(191,234,255));
        px(x + 3, y + 3, COL_WHITE); px(x + 7, y + 7, C(126,214,255));
        if (!above_wall) rect(x, y, TILE, 1, COL_WHITE);
        if (!below_wall) rect(x, y + 9, TILE, 1, C(90,160,200));
    } else if (theme == TH_PORTO) {
        rect(x, y, TILE, TILE, C(138,90,48));
        frame_rect(x, y, TILE, TILE, C(74,44,22));
        line(x, y, x + 9, y + 9, C(107,68,35)); line(x + 9, y, x, y + 9, C(107,68,35));
        rect(x, y + 4, TILE, 2, C(160,108,60));
        px(x + 5, y + 5, C(74,44,22));
        if (irnd(tx, ty, 77, 4) == 0) px(x + 2, y + 2, C(41,173,255));
    } else {
        /* blocos de pedra: fiadas desencontradas, cada bloco com relevo */
        int row;
        rect(x, y, TILE, TILE, tp->wall_d);
        for (row = 0; row < 3; row++) {
            int ry = y + row * 3 + (row == 2 ? 1 : 0);
            int off = ((row + ty) & 1) ? -3 : 2;
            int bx;
            for (bx = -1; bx < 3; bx++) {
                int X = x + off + bx * 6;
                unsigned int bc = irnd(tx * 3 + bx, ty * 3 + row, 17, 3) == 0
                    ? shade(tp->wall, 6, 7) : tp->wall;
                rect(X + 1, ry, 5, 2, bc);
                rect(X + 1, ry, 5, 1, tint(bc, 1, 7));
            }
            rect(x, ry + 2, TILE, 1, shade(tp->wall_d, 3, 4));
        }
        if (irnd(tx, ty, 5, 6) == 0) px(x + 2 + irnd(tx, ty, 6, 6), y + 3, tp->wall_l);
        if (!above_wall) { rect(x, y, TILE, 2, tp->wall_l);
                           rect(x, y + 2, TILE, 1, tp->wall); }
        if (!below_wall) { rect(x, y + 9, TILE, 1, shade(tp->wall_d, 2, 3));
                           rect(x, y + 8, TILE, 1, tp->trim); }
        if (theme == TH_RUINA || theme == TH_SEGREDO) {
            if (irnd(tx, ty, 9, 3) == 0) {
                px(x + 2, y + 3, C(110,170,110)); px(x + 3, y + 4, C(110,170,110));
                px(x + 2, y + 5, C(84,140,84));
            }
            if (theme == TH_SEGREDO && irnd(tx, ty, 10, 4) == 0)
                px(x + 5, y + 5, COL_GOLD);
        }
        if (theme == TH_GELO) { px(x + 3, y + 2, COL_WHITE); px(x + 7, y + 6, COL_WHITE); }
    }
    if (cracked && (g.powers & 128)) { /* Olho do Eclipse */
        int ph = (g.frame / 8) % 4;
        if (ph < 3) {
            px(x + 4, y + 2, COL_GOLD_L); px(x + 3, y + 5, C(255,207,63));
            px(x + 5, y + 8, COL_GOLD_L);
            if (ph == 1) { px(x + 2, y + 4, C(180,140,232)); px(x + 6, y + 6, C(180,140,232)); }
        }
    }
    if (cracked) { /* rachadura sutil, SEM contorno (segredo) */
        unsigned int cc = shade(tp->wall, 1, 2);
        line(x + 4, y + 1, x + 3, y + 4, cc);
        line(x + 3, y + 4, x + 5, y + 7, cc);
        line(x + 3, y + 4, x + 1, y + 6, cc);
        px(x + 6, y + 3, cc);
    }
}
static void draw_water_tile(int x, int y, int tx, int ty) {
    int i, deep = ROOMS[g.room].theme == TH_LAGO || ROOMS[g.room].theme == TH_PORTO;
    unsigned int base = deep ? C(26,122,140) : C(41,173,255);
    unsigned int light = deep ? C(126,214,255) : C(191,234,255);
    if (ROOMS[g.room].theme == TH_DESERTO) { base = C(41,200,220); light = COL_WHITE; }
    if (ROOMS[g.room].theme == TH_TORRE) { base = C(44,36,92); light = C(180,140,232); }
    if (ROOMS[g.room].theme == TH_GIRASSOL) { base = C(64,180,200); light = C(220,248,255); }
    rect(x, y, TILE, TILE, base);
    for (i = 0; i < 4; i++) {
        int sx = irnd(tx + i, ty, 21, 8);
        int sy = irnd(tx, ty + i, 22, 9);
        px(x + sx, y + sy, shade(base, 4, 5));
    }
    /* ondinhas animadas */
    for (i = 0; i < 2; i++) {
        int ph = (g.frame / 10 + tx + ty * 2 + i * 3) % 6;
        int wy = y + 2 + i * 5 + (ph < 3 ? ph / 2 : (5 - ph) / 2);
        int wx = x + 1 + ((tx * 3 + i * 4 + g.frame / 14) % 5);
        rect(wx, wy, 3, 1, light);
        px(wx + 1, wy - 1, tint(light, 1, 3));
    }
    if (((g.frame / 7) + tx * 2 + ty) % 7 == 0)
        px(x + 2 + ((g.frame / 7 + tx) % 6), y + 4, COL_WHITE);
    if (ROOMS[g.room].puzzle == PZ_TIDE) { /* mare sobe e desce */
        int tide = (int)(sin(g.frame * 0.02) * 2);
        rect(x, y + 8 + tide, TILE, 1, C(220,248,255));
    }
    if (ROOMS[g.room].theme == TH_GIRASSOL) {
        /* lagoa serena: reflexo dourado do sol tremulando, vitoria-regia */
        int shimmer = (g.frame / 7 + tx * 2 + ty) % 5;
        if (shimmer < 3) {
            rect(x + 2 + shimmer, y + 2 + ((tx + ty) & 3), 4, 1, C(255,224,130));
            px(x + 4 + shimmer, y + 6, COL_GOLD_L);
        }
        if (irnd(tx, ty, 41, 6) == 0) { /* folha de vitoria-regia */
            ellipse(x + 5, y + 6, 4, 2, C(47,160,90));
            ellipse(x + 4, y + 5, 2, 1, C(96,200,120));
            px(x + 7, y + 6, base);
            if (irnd(tx, ty, 42, 3) == 0) { /* flor rosa */
                px(x + 5, y + 3, C(248,164,200)); px(x + 4, y + 4, C(255,200,224));
                px(x + 6, y + 4, C(248,164,200)); px(x + 5, y + 4, COL_GOLD_L);
            }
        }
        if (((g.frame / 24) + tx + ty * 2) % 9 == 0) { /* anel de ondinhas */
            int rr = 2 + ((g.frame / 6) % 4);
            ring(x + 5, y + 5, rr, C(220,248,255));
        }
    }
    /* espuma na margem */
    if (!is_wallish(grid_at(tx, ty - 1)) && grid_at(tx, ty - 1) != '~')
        rect(x, y, TILE, 1, C(220,248,255));
    if (grid_at(tx, ty + 1) != '~' && !is_wallish(grid_at(tx, ty + 1)))
        rect(x, y + 9, TILE, 1, C(220,248,255));
}
static void draw_tree_canopy(int x, int y, int tx, int ty) {
    unsigned int can = C(38,128,66), can_l = C(96,190,96), can_d = C(24,92,48);
    int sway = ((g.frame / 30 + tx + ty) & 1) ? 1 : 0;
    if (ROOMS[g.room].theme == TH_FLORESTA) { can = C(30,104,96); can_l = C(86,168,140); can_d = C(18,76,72); }
    if (ROOMS[g.room].theme == TH_GELO) { can = C(90,160,150); can_l = C(220,246,252); can_d = C(60,124,130); }
    if (ROOMS[g.room].theme == TH_SEGREDO) { can = C(84,60,140); can_l = C(150,118,214); can_d = C(56,40,100); }
    if (ROOMS[g.room].theme == TH_PRADARIA) { can = C(64,140,62); can_l = C(140,200,96); }
    if (ROOMS[g.room].theme == TH_GIRASSOL) { can = C(96,168,66); can_l = C(190,220,110); can_d = C(64,128,52); }
    if (ROOMS[g.room].theme == TH_PORTO || ROOMS[g.room].theme == TH_DESERTO) {
        int i2;
        for (i2 = -2; i2 <= 2; i2++) {
            line(x + 5, y + 1, x + 5 + i2 * 4, y - 2 + abs(i2) * 2, C(0,180,80));
            line(x + 5, y + 1, x + 5 + i2 * 4, y + abs(i2) * 2, C(30,143,70));
        }
        px(x + 3, y + 2, C(107,68,35)); px(x + 7, y + 2, C(107,68,35));
        return;
    }
    if (ROOMS[g.room].theme == TH_TORRE) {
        line(x + 5, y + 6, x + 5, y - 4, C(61,68,104));
        line(x + 5, y - 1, x + 1, y - 5, C(61,68,104));
        line(x + 5, y - 2, x + 9, y - 6, C(61,68,104));
        px(x + 1, y - 6, C(180,140,232)); px(x + 9, y - 7, COL_GOLD_L);
        return;
    }
    disc(x + 5 + sway, y + 1, 6, can_d);
    disc(x + 1, y + 4, 4, can); disc(x + 9, y + 4, 4, can);
    disc(x + 5 + sway, y + 2, 5, can);
    disc(x + 3 + sway, y, 3, can_l);
    px(x + 2 + sway, y - 1, tint(can_l, 1, 3));
    px(x + 7, y + 3, can_l); px(x + 8, y + 6, can_d); px(x + 1, y + 6, can_d);
    if (irnd(tx, ty, 33, 3) == 0) { px(x + 2, y + 4, COL_RED); px(x + 8, y + 2, COL_RED);
                                    px(x + 5, y + 6, C(255,140,60)); }
    if (irnd(tx, ty, 34, 4) == 0) { /* folhinha caindo */
        int fall = (g.frame / 6 + tx * 7 + ty * 3) % 14;
        px(x + 3 + (fall & 1), y + 6 + fall, C(140,220,110));
    }
}
static void draw_tree_tile(int x, int y, int tx, int ty) {
    draw_floor_tile(x, y, tx, ty, (tx + ty) & 1);
    shadow_ellipse(x + 5, y + 10, 5);
    rect(x + 4, y + 5, 3, 5, C(104,68,40));
    rect(x + 4, y + 5, 1, 5, C(150,102,60));
    px(x + 3, y + 9, C(84,52,28)); px(x + 7, y + 9, C(84,52,28));
    draw_tree_canopy(x, y, tx, ty);
}
static void draw_house_tile(int x, int y, int tx, int ty) {
    int above = grid_at(tx, ty - 1) == 'H';
    if (g.room == R_FAROL || ROOMS[g.room].theme == TH_TORRE) {
        int stripe = ((ty + (g.room == R_FAROL ? 0 : 1)) & 1);
        rect(x, y, TILE, TILE, g.room == R_FAROL ? (stripe ? COL_WHITE : COL_RED) : C(44,36,72));
        if (!above) { rect(x, y, TILE, 2, C(29,43,83));
            px(x + 5, y - 2, COL_GOLD_L);
            if (((g.frame / 12) & 1)) line(x + 5, y - 2, x + 14, y - 5, C(255,236,150)); }
        if ((tx % 3 == 1) && !above) { rect(x + 3, y + 4, 4, 5, COL_GOLD_L);
            frame_rect(x + 3, y + 4, 4, 5, C(29,43,83)); }
        return;
    }
    if (ROOMS[g.room].theme == TH_GIRASSOL) {
        /* celeiro de madeira vermelha (ou casa de fazenda clara) */
        int barn = (g.room == R_CELEIRO);
        if (!above) { /* telhado de palha/ripas */
            int r;
            rect(x, y, TILE, TILE, barn ? C(150,96,52) : C(214,164,80));
            rect(x, y, TILE, 2, barn ? C(190,130,76) : C(242,204,120));
            for (r = 0; r < 3; r++) {
                rect(x, y + 3 + r * 3, TILE, 1, barn ? C(116,72,38) : C(184,136,62));
                px(x + 2 + ((r + tx) & 1) * 4, y + 2 + r * 3,
                   barn ? C(210,156,96) : C(255,230,160));
            }
            if (grid_at(tx - 1, ty) != 'H') rect(x, y, 1, TILE, C(96,60,32));
            if (grid_at(tx + 1, ty) != 'H') rect(x + 9, y, 1, TILE, C(96,60,32));
            if (irnd(tx, ty, 47, 6) == 0) { /* catavento girando */
                int a = (g.frame / 6 + tx) & 3;
                line(x + 5, y + 1, x + 5, y - 5, C(90,96,116));
                px(x + 5 + (a == 0 ? 3 : a == 2 ? -3 : 0),
                   y - 5 + (a == 1 ? 3 : a == 3 ? -3 : 0), COL_GOLD_L);
                px(x + 5, y - 5, COL_WHITE);
            }
        } else {
            rect(x, y, TILE, TILE, barn ? C(176,62,48) : C(246,232,200));
            rect(x, y, TILE, 2, C(96,60,32));
            rect(x + 3, y + 2, 1, 8, barn ? C(142,44,36) : C(216,194,154));
            rect(x + 7, y + 2, 1, 8, barn ? C(142,44,36) : C(216,194,154));
            if (barn && (tx % 3 == 1)) { /* portao com X branco */
                rect(x + 1, y + 3, 8, 7, C(150,50,40));
                frame_rect(x + 1, y + 3, 8, 7, COL_WHITE);
                line(x + 1, y + 3, x + 8, y + 9, COL_WHITE);
                line(x + 8, y + 3, x + 1, y + 9, COL_WHITE);
            } else if (irnd(tx, ty, 45, 2) == 0) { /* janelinha do feno */
                rect(x + 2, y + 3, 6, 5, C(255,216,124));
                frame_rect(x + 2, y + 3, 6, 5, COL_WHITE);
                rect(x + 4, y + 3, 1, 5, COL_WHITE);
                px(x + 3, y + 4, COL_WHITE);
                rect(x + 1, y + 8, 8, 2, C(232,196,110)); /* feno */
            }
            if (grid_at(tx, ty + 1) != 'H') rect(x, y + 9, TILE, 1, C(120,84,50));
        }
        return;
    }
    if (ROOMS[g.room].theme == TH_PORTO || ROOMS[g.room].theme == TH_DESERTO) {
        if (!above) {
            rect(x, y, TILE, TILE, ROOMS[g.room].theme == TH_PORTO ? C(41,140,180) : C(216,160,100));
            rect(x, y + 8, TILE, 2, C(255,119,168));
        } else {
            rect(x, y, TILE, TILE, C(255,241,232));
            rect(x, y, TILE, 2, C(107,68,35));
            if (tx % 3 == 1) { rect(x + 2, y + 3, 6, 7, C(107,68,35)); px(x + 6, y + 6, COL_GOLD); }
            else if (irnd(tx, ty, 45, 2) == 0) { rect(x + 2, y + 3, 6, 5, C(126,214,255));
                frame_rect(x + 2, y + 3, 6, 5, C(107,68,35)); }
        }
        return;
    }
    int below = grid_at(tx, ty + 1) == 'H';
    if (!above) {
        int r, c;
        rect(x, y, TILE, TILE, C(188,66,50));
        rect(x, y, TILE, 2, C(226,116,84));          /* cumeeira */
        for (r = 0; r < 3; r++) {
            int ry = y + 3 + r * 3;
            rect(x, ry + 2, TILE, 1, C(142,44,36));
            for (c = 0; c < 4; c++)
                px(x + 1 + c * 3 + ((r + tx) & 1), ry, C(214,96,70));
        }
        if (grid_at(tx - 1, ty) != 'H') rect(x, y, 1, TILE, C(142,44,36));
        if (grid_at(tx + 1, ty) != 'H') rect(x + 9, y, 1, TILE, C(142,44,36));
        if (irnd(tx, ty, 44, 5) == 0) { /* chamine com fumaca subindo */
            int puffs;
            rect(x + 6, y - 3, 3, 4, C(150,118,84));
            frame_rect(x + 6, y - 3, 3, 4, C(110,84,56));
            for (puffs = 0; puffs < 3; puffs++) {
                int rise = (g.frame / 9 + puffs * 4 + tx) % 12;
                px(x + 7 + rise / 4, y - 5 - rise,
                   rise < 6 ? C(232,230,238) : C(200,198,214));
                if (rise > 3) px(x + 8 + rise / 4, y - 5 - rise, C(214,212,226));
            }
        }
        if (irnd(tx, ty, 46, 6) == 0) { /* bandeirinha ondulando no telhado */
            int wave2 = (int)(sin(g.frame * 0.25 + tx) * 1.5);
            line(x + 2, y + 1, x + 2, y - 5, C(107,68,35));
            rect(x + 3, y - 5 + (wave2 > 0), 4, 2, COL_RED);
            px(x + 7, y - 4 + wave2, COL_RED_D);
        }
    } else {
        rect(x, y, TILE, TILE, C(240,224,192));
        rect(x, y, TILE, 2, C(120,78,44));           /* beiral */
        rect(x, y + 2, TILE, 1, C(90,56,32));
        rect(x, y, 1, TILE, C(150,102,60));
        rect(x + 9, y, 1, TILE, C(150,102,60));
        px(x + 3, y + 7, C(216,194,154)); px(x + 7, y + 5, C(216,194,154));
        if (!below && (tx % 3 == 1)) {
            /* porta em arco com macaneta */
            rect(x + 2, y + 3, 6, 7, C(124,80,44));
            rect(x + 3, y + 2, 4, 1, C(124,80,44));
            frame_rect(x + 2, y + 3, 6, 7, C(80,50,26));
            rect(x + 4, y + 3, 1, 7, C(96,60,32));
            px(x + 6, y + 6, COL_GOLD); px(x + 6, y + 5, COL_GOLD_L);
            rect(x + 1, y + 9, 8, 1, C(168,140,104)); /* degrau */
        } else if (irnd(tx, ty, 45, 2) == 0) {
            /* janela acesa, cruzeta e floreira */
            rect(x + 2, y + 3, 6, 5, C(255,216,124));
            frame_rect(x + 2, y + 3, 6, 5, C(110,72,40));
            rect(x + 4, y + 3, 1, 5, C(110,72,40));
            rect(x + 2, y + 5, 6, 1, C(110,72,40));
            px(x + 3, y + 4, COL_WHITE);
            rect(x + 1, y + 8, 8, 2, C(150,102,60));
            px(x + 2, y + 7, COL_RED); px(x + 5, y + 7, C(248,164,184));
            px(x + 7, y + 7, C(255,214,80));
        }
        if (!below) rect(x, y + 9, TILE, 1, C(198,170,128));
    }
}
static void draw_rock_tile(int x, int y, int tx, int ty) {
    draw_floor_tile(x, y, tx, ty, (tx + ty) & 1);
    if (ROOMS[g.room].theme == TH_GIRASSOL) { /* fardo de feno redondo */
        shadow_ellipse(x + 5, y + 10, 5);
        disc(x + 5, y + 5, 5, C(214,172,80));
        disc(x + 5, y + 5, 4, C(232,196,104));
        ring(x + 5, y + 5, 3, C(190,148,64));
        ring(x + 5, y + 5, 1, C(214,172,80));
        px(x + 5, y + 5, C(160,120,50));
        px(x + 2, y + 2, C(255,236,170)); px(x + 8, y + 7, C(190,148,64));
        if (((g.frame / 18) + tx) % 6 == 0) px(x + 9, y + 2, C(255,240,180));
        return;
    }
    shadow_ellipse(x + 5, y + 9, 4);
    ellipse(x + 5, y + 5, 5, 4, C(140,148,164));
    ellipse(x + 3, y + 3, 3, 2, C(178,186,200));
    line(x + 5, y + 2, x + 7, y + 6, C(100,108,126));
    line(x + 7, y + 6, x + 4, y + 8, C(100,108,126));
    px(x + 2, y + 4, COL_WHITE);
    if (ROOMS[g.room].theme == TH_PEDRA && irnd(tx, ty, 51, 3) == 0)
        px(x + 7, y + 3, COL_GOLD);
    if (ROOMS[g.room].theme == TH_DESERTO) {
        line(x + 5, y + 1, x + 2, y + 8, COL_WHITE);
        line(x + 5, y + 1, x + 8, y + 8, C(191,234,255));
        px(x + 5, y + 4, C(126,214,255));
    }
    if (ROOMS[g.room].theme == TH_PORTO) {
        line(x + 5, y + 1, x + 5, y + 8, C(90,96,120));
        line(x + 2, y + 3, x + 8, y + 3, C(90,96,120));
        px(x + 2, y + 7, C(194,195,199)); px(x + 8, y + 7, C(194,195,199));
    }
}
static void draw_chest(int x, int y, int open) {
    shadow_ellipse(x + 5, y + 10, 5);
    if (open) {
        rect(x, y + 5, 10, 5, C(124,80,44));
        frame_rect(x, y + 5, 10, 5, C(66,42,22));
        rect(x, y, 10, 4, C(100,62,32));             /* tampa aberta */
        frame_rect(x, y, 10, 4, C(66,42,22));
        rect(x + 4, y, 2, 4, COL_GOLD_D);
        rect(x + 1, y + 4, 8, 2, C(36,24,14));
        px(x + 3, y + 4, COL_GOLD_L); px(x + 6, y + 5, COL_GOLD);
        px(x + 5, y + 3, COL_CYAN);
        if (((g.frame / 10) & 1)) px(x + 5, y + 1, COL_WHITE);
    } else {
        rect(x, y + 2, 10, 8, C(156,100,54));
        rect(x, y + 2, 10, 3, C(186,124,68));        /* tampa abaulada */
        rect(x + 1, y + 1, 8, 1, C(200,140,82));
        frame_rect(x, y + 2, 10, 8, C(80,50,26));
        rect(x, y + 5, 10, 1, C(80,50,26));
        rect(x + 1, y + 2, 1, 8, C(120,76,40));
        rect(x + 8, y + 2, 1, 8, C(120,76,40));
        rect(x + 4, y + 1, 2, 9, COL_GOLD_D);        /* faixa */
        rect(x + 4, y + 5, 2, 3, COL_GOLD);          /* fechadura */
        px(x + 4, y + 6, C(80,50,26));
        px(x + 2, y + 3, C(216,160,100));
        pulse_frame(x - 1, y, 12, 11);
    }
}
static int count_char_before(char ch, int tx, int ty) {
    int n = 0, x, y;
    for (y = 0; y < GRID_H; y++)
        for (x = 0; x < GRID_W; x++) {
            if (x == tx && y == ty) return n;
            if (grid_at(x, y) == ch) n++;
        }
    return n;
}

static int count_char_total(char ch) {
    int n = 0, x, y;
    for (y = 0; y < GRID_H; y++) for (x = 0; x < GRID_W; x++)
        if (grid_at(x, y) == ch) n++;
    return n;
}
static int puzzle_solved(void) {
    const RoomDef *rd = &ROOMS[g.room];
    return rd->puzzle_flag >= 0 && flag_get(rd->puzzle_flag);
}
/* espelho de luz: pedestal de pedra, moldura dourada, face reflexiva
 * inclinada; aceso quando o feixe ja passou por ele */
static void draw_mirror_tile(int x, int y, int idx, int tall) {
    int lit = puzzle_solved() || idx <= g.puzzle_step;
    int tilt = (int)(sin(g.frame * 0.06 + idx * 1.9) * 1.5);
    int cx = x + 5, cy = y + (tall ? 3 : 4);
    draw_floor_tile(x, y, x / TILE, (y - PLAY_Y) / TILE, 1);
    shadow_ellipse(cx, y + 10, 4);
    rect(cx - 3, y + 7, 6, 3, C(140,148,164));
    rect(cx - 3, y + 7, 6, 1, C(190,198,214));
    rect(cx - 1, cy + 3, 2, 4, C(110,118,140));
    /* face do espelho (losango inclinado) */
    {
        int r;
        for (r = -6; r <= 6; r++) {
            int wdt = 6 - abs(r);
            int ox = tilt + (r > 0 ? 1 : r < 0 ? -1 : 0);
            rect(cx - wdt + ox, cy + r, wdt * 2 + 1, 1,
                 lit ? C(220,246,255) : C(150,180,205));
        }
        line(cx - 6 + tilt, cy, cx + tilt, cy - 6, COL_GOLD_D);
        line(cx + tilt, cy - 6, cx + 6 + tilt, cy, COL_GOLD_D);
        line(cx - 6 + tilt, cy, cx + tilt, cy + 6, COL_GOLD_D);
        line(cx + tilt, cy + 6, cx + 6 + tilt, cy, COL_GOLD_D);
        line(cx - 2 + tilt, cy + 3, cx + 2 + tilt, cy - 3, COL_WHITE);
        px(cx + tilt, cy - 6, COL_GOLD_L);
    }
    if (lit) {
        int tw = (g.frame / 7 + idx * 2) % 4;
        if (tw < 2) { px(cx - 6, cy - 4, COL_WHITE); px(cx + 6, cy + 2, COL_GOLD_L); }
        ring(cx, cy, 7, mix(getpx(cx + 7, cy), COL_GOLD_L, 1, 2));
    }
    pulse_frame(x, y, 10, 10);
}
/* placa de peso: pedra com simbolo e cor proprios; acende na
 * sequencia (passos ja certos ficam acesos, dica pisca em ordem) */
static void draw_weight_plate(int x, int y, int idx, int tx, int ty) {
    static const unsigned int PC[5] = {
        C(255,176,32), C(150,140,255), C(80,220,120), C(80,180,255), C(255,120,170)
    };
    unsigned int col = PC[idx % 5];
    int solved = puzzle_solved();
    int lit = solved || idx < g.puzzle_step;
    int total = count_char_total('O');
    int hint = !solved && g.puzzle_step == 0 && total > 0 &&
               idx == (g.frame / 45) % total;
    int pressed = lit || hint, i;
    int cx = x + 5, cy = y + 5;
    draw_floor_tile(x, y, tx, ty, (tx + ty) & 1);
    for (i = 0; i < g.n_blocks && i < MAX_BLOCKS; i++)
        if ((int)(g.blocks[i].x / TILE) == tx &&
            (int)(g.blocks[i].y / TILE) == ty) pressed = 1;
    if ((int)(g.px / TILE) == tx && (int)((g.py - PLAY_Y) / TILE) == ty)
        pressed = 1;
    if (g.puzzle_state == idx + 1) pressed = 1; /* ultima placa pisada */
    /* laje de pedra afundando quando pisada */
    rect(x + 1, y + 2 + (pressed ? 1 : 0), 8, 7, C(96,100,116));
    rect(x + 1, y + 1 + (pressed ? 1 : 0), 8, 7,
         lit || hint ? tint(col, 1, 6) : C(168,174,192));
    frame_rect(x + 1, y + 1 + (pressed ? 1 : 0), 8, 7,
               lit ? COL_GOLD_L : C(70,76,96));
    cy += pressed ? 1 : 0;
    /* simbolo da placa */
    {
        unsigned int sc = lit || hint ? col : shade(col, 1, 2);
        switch (idx % 5) {
        case 0: /* sol */
            disc(cx, cy, 2, sc);
            px(cx, cy - 3, sc); px(cx, cy + 3, sc);
            px(cx - 3, cy, sc); px(cx + 3, cy, sc);
            break;
        case 1: /* lua */
            disc(cx, cy, 2, sc); disc(cx + 1, cy - 1, 2,
                 lit || hint ? tint(col, 1, 6) : C(168,174,192));
            break;
        case 2: /* folha */
            ellipse(cx, cy, 2, 3, sc);
            line(cx, cy + 3, cx, cy - 3, shade(sc, 2, 3));
            break;
        case 3: /* gota */
            disc(cx, cy + 1, 2, sc); px(cx, cy - 3, sc); px(cx, cy - 2, sc);
            break;
        default: /* estrela */
            px(cx, cy - 3, sc); px(cx - 3, cy, sc); px(cx + 3, cy, sc);
            px(cx, cy + 3, sc); disc(cx, cy, 1, sc);
            break;
        }
        if (lit) px(cx - 2, cy - 2, COL_WHITE);
    }
    if (lit && ((g.frame / 10 + idx) % 3 == 0))
        px(x + 1, y + 1, COL_GOLD_L);
    if (!lit) pulse_frame(x, y + 1, 10, 9);
}
static void draw_tile(int tx, int ty) {
    int x = tx * TILE, y = PLAY_Y + ty * TILE;
    char ch = grid_at(tx, ty);
    const RoomDef *rd = &ROOMS[g.room];
    const ThemePal *tp = theme_pal();
    switch (ch) {
    case '#': draw_wall_tile(x, y, tx, ty, 0); break;
    case 'X': {
        /* parede rachada; se o segredo ja abriu, vira passagem escura */
        int opened = 0, i;
        const ExitDef *ex[4] = { &rd->exit_n, &rd->exit_e, &rd->exit_s, &rd->exit_w };
        for (i = 0; i < 4; i++)
            if (ex[i]->lock == 4 && ex[i]->flag >= 0 && flag_get(ex[i]->flag))
                opened = 1;
        if (opened) {
            rect(x, y, TILE, TILE, C(18,16,32));
            px(x + 3, y + 8, C(60,54,84)); px(x + 7, y + 6, C(60,54,84));
        } else draw_wall_tile(x, y, tx, ty, 1);
        break; }
    case ' ': /* abismo */
        rect(x, y, TILE, TILE, C(16,14,34));
        if (irnd(tx, ty, 61, 4) == 0) px(x + irnd(tx, ty, 62, 9),
                                         y + irnd(tx, ty, 63, 9), C(90,96,150));
        if (grid_at(tx, ty - 1) != ' ') rect(x, y, TILE, 1, C(70,64,104));
        if (grid_at(tx, ty + 1) != ' ') rect(x, y + 9, TILE, 1, C(40,36,66));
        break;
    case '~': draw_water_tile(x, y, tx, ty); break;
    case '=': { /* ponte de madeira sobre a agua */
        int broken = rd->puzzle == PZ_BRIDGE && rd->puzzle_flag >= 0 &&
                     !flag_get(rd->puzzle_flag);
        draw_water_tile(x, y, tx, ty);
        if (broken) {
            rect(x, y + 2, 3, 6, C(120,78,44));
            rect(x + 7, y + 2, 3, 6, C(120,78,44));
            px(x + 4, y + 5, C(220,248,255));
        } else {
            int i;
            rect(x, y + 1, TILE, 8, C(160,108,60));
            for (i = 0; i < 3; i++) {
                rect(x + 1 + i * 3, y + 1, 1, 8, C(120,78,44));
                px(x + 2 + i * 3, y + 3, C(190,140,88));
            }
            rect(x, y + 1, TILE, 1, C(190,140,88));
            rect(x, y + 8, TILE, 1, C(110,72,40));
            rect(x, y, 2, 2, C(96,60,32)); rect(x + 8, y, 2, 2, C(96,60,32));
        }
        break; }
    case 'T': draw_tree_tile(x, y, tx, ty); break;
    case 'H': draw_house_tile(x, y, tx, ty); break;
    case 'R': draw_rock_tile(x, y, tx, ty); break;
    case 'F': { /* flor / grama alta / cacto */
        int i;
        draw_floor_tile(x, y, tx, ty, (tx + ty) & 1);
        if (rd->theme == TH_DESERTO || rd->theme == TH_PORTO) {
            rect(x + 4, y + 2, 3, 8, C(30,160,90));
            rect(x + 1, y + 4, 3, 2, C(30,160,90)); rect(x + 7, y + 3, 3, 2, C(30,160,90));
            px(x + 5, y + 1, C(255,119,168)); px(x + 5, y + 5, C(126,255,150));
            break;
        }
        if (rd->theme == TH_GIRASSOL) {
            int gx;
            for (gx = 0; gx < 5; gx++) {
                int px_ = x + 1 + irnd(tx + gx, ty, 74, 8);
                line(px_, y + 9, px_ + ((g.frame / 16 + gx) & 1), y + 5,
                     C(64,168,74));
            }
            px(x + 3, y + 8, C(110,69,37)); px(x + 7, y + 9, C(110,69,37));
            break;
        }
        if (rd->theme == TH_TORRE) {
            rect(x + 4, y + 5, 2, 5, C(232,220,192));
            ellipse(x + 5, y + 4, 4, 3, C(180,140,232));
            px(x + 3, y + 3, COL_WHITE); px(x + 7, y + 4, COL_CYAN);
            break;
        }
        for (i = 0; i < 6; i++) {
            int gx = x + 1 + irnd(tx + i, ty, 71, 8);
            int gy = y + 4 + irnd(tx, ty + i, 72, 5);
            int sway4 = ((g.frame / 16 + tx + i) & 1) ? 1 : 0;
            px(gx, gy, C(52,140,64)); px(gx, gy - 1, C(76,176,84));
            px(gx + sway4, gy - 2, C(110,204,110));
        }
        {
            static const unsigned int FC[4] = {
                C(248,120,160), C(255,214,80), C(255,255,255), C(180,140,248)
            };
            int fc = irnd(tx, ty, 73, 4);
            { int fb = ((g.frame / 18 + tx + ty) & 1);
              px(x + 3 + fb, y + 3, FC[fc]); px(x + 2 + fb, y + 4, FC[fc]);
              px(x + 4 + fb, y + 4, FC[fc]); px(x + 3 + fb, y + 4, COL_GOLD);
              px(x + 7, y + 6 - fb, FC[(fc + 1) & 3]); px(x + 7, y + 7, COL_GOLD); }
        }
        break; }
    case 'S': { /* areia (vidro no deserto, cais no porto, arena) */
        int i;
        if (rd->theme == TH_PORTO) { draw_floor_tile(x, y, tx, ty, 1); break; }
        rect(x, y, TILE, TILE, rd->theme == TH_DESERTO ? C(242,214,150) :
             rd->theme == TH_ARENA ? C(216,178,110) :
             rd->theme == TH_TORRE ? C(58,49,89) : C(238,214,160));
        if (rd->theme == TH_DESERTO) {
            px(x + 3, y + 3, COL_WHITE); px(x + 7, y + 6, C(191,234,255));
            line(x, y + 8, x + 9, y + 6, C(232,198,128));
        }
        for (i = 0; i < 6; i++)
            px(x + irnd(tx + i, ty, 81, 9), y + irnd(tx, ty + i, 82, 9),
               i & 1 ? C(216,188,128) : C(252,236,196));
        if (irnd(tx, ty, 83, 5) == 0) { /* conchinha */
            px(x + 4, y + 5, C(248,200,200)); px(x + 5, y + 5, C(248,164,184));
            px(x + 4, y + 6, C(248,164,184));
        }
        break; }
    case 'I': { /* gelo com brilho */
        rect(x, y, TILE, TILE, C(188,228,248));
        if (grid_at(tx, ty - 1) != 'I') rect(x, y, TILE, 1, COL_WHITE);
        if (((tx + ty) & 1) == 0) px(x + 9, y + 9, C(168,214,240));
        line(x + 2, y + 7, x + 5, y + 3, C(150,204,236));
        line(x + 5, y + 3, x + 8, y + 5, C(150,204,236));
        px(x + 7, y + 2, COL_WHITE); px(x + 3, y + 8, C(220,244,255));
        if (((g.frame / 20) + tx + ty) % 5 == 0) px(x + 6, y + 6, COL_WHITE);
        break; }
    case 'C': { /* bau */
        int open = g.chest_opened_here ||
                   (rd->chest_flag >= 0 && flag_get(rd->chest_flag));
        draw_floor_tile(x, y, tx, ty, (tx + ty) & 1);
        draw_chest(x, y, open);
        break; }
    case 'B': /* posicao inicial de bloco: so o chao */
        draw_floor_tile(x, y, tx, ty, (tx + ty) & 1);
        break;
    case 'O': { /* botao no chao / placa de peso */
        if (rd->puzzle == PZ_WEIGHT_SEQ) {
            draw_weight_plate(x, y, count_char_before('O', tx, ty), tx, ty);
            break;
        }
        int pressed = rd->puzzle_flag >= 0 && flag_get(rd->puzzle_flag);
        int i;
        draw_floor_tile(x, y, tx, ty, (tx + ty) & 1);
        if (!pressed)
            for (i = 0; i < g.n_blocks && i < MAX_BLOCKS; i++) {
                int bx = (int)(g.blocks[i].x / TILE), by = (int)(g.blocks[i].y / TILE);
                if (bx == tx && by == ty) pressed = 1;
            }
        ellipse(x + 5, y + 6, 4, 3, C(96,100,116));
        ellipse(x + 5, y + 5, 4, 3, pressed ? C(64,190,96) : COL_RED);
        ellipse(x + 4, y + 4, 2, 1, pressed ? C(150,240,180) : C(255,160,150));
        if (!pressed) pulse_frame(x + 1, y + 2, 8, 7);
        break; }
    case '*': { /* cristal / espelho de luz */
        if (rd->puzzle == PZ_MIRROR_LIGHT) {
            draw_mirror_tile(x, y, count_char_before('*', tx, ty), 0);
            break;
        }
        static const unsigned int SEQ[5] = {
            C(248,90,90), C(90,150,248), C(90,220,130), C(255,214,80), C(190,120,248)
        };
        int idx = count_char_before('*', tx, ty);
        unsigned int col = COL_CYAN;
        int bob = (int)(sin(g.frame * 0.12 + idx) * 1.5);
        int lit = 1;
        draw_floor_tile(x, y, tx, ty, (tx + ty) & 1);
        ellipse(x + 5, y + 9, 3, 1, shade(tp->floor, 3, 4));
        if (rd->puzzle == PZ_COLOR_SEQ) {
            col = SEQ[idx % 5];
            lit = idx < g.puzzle_step;
            if (!lit) col = shade(col, 1, 2);
        }
        if (rd->puzzle == PZ_BELLS) { /* sino dourado balancando */
            int sway6 = (int)(sin(g.frame * 0.16 + idx * 1.7) * 2);
            line(x + 5, y, x + 5 + sway6, y + 3 + bob, C(107,68,35));
            ellipse(x + 5 + sway6, y + 6 + bob, 3, 3, lit ? COL_GOLD : C(150,130,80));
            rect(x + 2 + sway6, y + 8 + bob, 7, 1, COL_GOLD_D);
            px(x + 5 + sway6, y + 10 + bob, C(90,60,30));
            px(x + 3 + sway6, y + 4 + bob, COL_WHITE);
        } else {
            draw_crystal(x + 5, y + 5 + bob, 1, col);
            if (lit && ((g.frame / 16 + idx) & 1))
                ring(x + 5, y + 5 + bob, 6, tint(col, 1, 2));
        }
        if (lit && ((g.frame / 8) + idx) % 3 == 0) {
            px(x + 1, y + 2 + bob, COL_WHITE); px(x + 9, y + 4 + bob, COL_CYAN);
        }
        pulse_frame(x + 1, y + bob, 8, 10);
        break; }
    case '!': { /* tocha / lampada de progresso dos puzzles novos */
        int idx = count_char_before('!', tx, ty);
        if (rd->puzzle == PZ_MIRROR_LIGHT || rd->puzzle == PZ_WEIGHT_SEQ) {
            int on = ((g.torches_lit >> idx) & 1) || puzzle_solved();
            draw_floor_tile(x, y, tx, ty, (tx + ty) & 1);
            rect(x + 4, y + 5, 2, 5, C(110,72,40));
            if (on) {
                int i2;
                for (i2 = 0; i2 < 8; i2++) {
                    double a = i2 * 0.785 + g.frame * 0.03;
                    px(x + 5 + (int)(cos(a) * 5), y + 3 + (int)(sin(a) * 5),
                       COL_GOLD_L);
                }
                disc(x + 5, y + 3, 3, COL_GOLD);
                disc(x + 5, y + 3, 2, C(255,240,180));
                px(x + 4, y + 2, COL_WHITE);
            } else {
                disc(x + 5, y + 3, 3, C(120,124,140));
                disc(x + 5, y + 3, 2, C(84,88,104));
                pulse_frame(x + 1, y, 8, 10);
            }
            break;
        }
        int lit = (g.torches_lit >> idx) & 1;
        if (rd->puzzle_flag >= 0 && flag_get(rd->puzzle_flag)) lit = 1;
        draw_floor_tile(x, y, tx, ty, (tx + ty) & 1);
        rect(x + 4, y + 5, 2, 5, C(96,60,32));
        rect(x + 3, y + 4, 4, 2, C(70,44,24));
        if (lit) {
            int fl = (g.frame / 5 + idx * 2) % 3;
            int sway5 = (int)(sin(g.frame * 0.3 + idx * 2.0) * 1.5);
            int hx2, hy2;
            for (hy2 = -6; hy2 <= 6; hy2++) for (hx2 = -6; hx2 <= 6; hx2++)
                if (hx2*hx2 + hy2*hy2 <= 36 && ((hx2 + hy2) & 1) == 0)
                    px(x + 5 + hx2, y + 2 + hy2,
                       mix(getpx(x + 5 + hx2, y + 2 + hy2), C(255,170,60), 1, 6));
            ellipse(x + 5 + sway5, y + 2, 2, 3, C(244,140,40));
            ellipse(x + 5 + sway5, y + 2, 1, 2, C(255,204,64));
            px(x + 5 + sway5, y - fl, C(255,240,180));
            px(x + 3, y + 1, C(255,160,80)); px(x + 7, y + 2, C(255,160,80));
            if ((g.frame / 6 + idx) % 4 == 0) px(x + 6 + sway5, y - 2, COL_GOLD_L);
        } else {
            px(x + 5, y + 3, C(60,56,60));
            pulse_frame(x + 2, y + 1, 6, 9);
        }
        break; }
    case 'A': { /* alvo */
        draw_floor_tile(x, y, tx, ty, (tx + ty) & 1);
        rect(x + 4, y + 7, 2, 3, C(96,60,32));
        disc(x + 5, y + 4, 4, COL_WHITE);
        disc(x + 5, y + 4, 3, COL_RED);
        disc(x + 5, y + 4, 2, COL_WHITE);
        disc(x + 5, y + 4, 1, COL_RED);
        ring(x + 5, y + 4, 4, COL_OUTLINE);
        pulse_frame(x, y, 10, 10);
        break; }
    case 'P': { /* pilar / espelho em pilar */
        if (rd->puzzle == PZ_MIRROR_LIGHT) {
            draw_mirror_tile(x, y, count_char_before('P', tx, ty), 1);
            break;
        }
        draw_floor_tile(x, y, tx, ty, (tx + ty) & 1);
        shadow_ellipse(x + 5, y + 10, 4);
        rect(x + 2, y + 1, 6, 8, tp->wall_l);
        rect(x + 2, y + 1, 2, 8, tint(tp->wall_l, 1, 5));
        rect(x + 6, y + 1, 2, 8, tp->wall_d);
        rect(x + 1, y, 8, 2, tp->trim);
        rect(x + 1, y + 8, 8, 2, tp->wall_d);
        px(x + 4, y + 4, tp->trim);
        break; }
    case 'D': { /* porta/grade embutida no grid */
        draw_wall_tile(x, y, tx, ty, 0);
        rect(x + 1, y + 1, 8, 9, C(120,78,44));
        frame_rect(x + 1, y + 1, 8, 9, C(70,44,24));
        rect(x + 4, y + 1, 1, 9, C(90,56,32));
        rect(x + 6, y + 1, 1, 9, C(90,56,32));
        disc(x + 5, y + 5, 2, COL_GOLD_D);
        px(x + 5, y + 5, COL_BLACK);
        break; }
    case 'W': { /* agua rasa: chao molhado c/ ondinhas (Passo das Mares) */
        draw_floor_tile(x, y, tx, ty, 1);
        rect(x, y + 4, TILE, 6, mix(getpx(x + 5, y + 6), C(41,173,255), 2, 5));
        if (((g.frame / 10) + tx + ty) % 3 == 0) rect(x + 2, y + 6, 4, 1, COL_WHITE);
        break; }
    case 'G': { /* cristal/vidro grande */
        draw_floor_tile(x, y, tx, ty, 1);
        shadow_ellipse(x + 5, y + 10, 4);
        line(x + 5, y, x + 1, y + 9, C(191,234,255));
        line(x + 5, y, x + 9, y + 9, C(126,214,255));
        line(x + 5, y, x + 5, y + 9, COL_WHITE);
        px(x + 4, y + 3, COL_WHITE);
        pulse_frame(x, y, 10, 10);
        break; }
    case 'V': { /* estaca p/ martelo */
        draw_floor_tile(x, y, tx, ty, 1);
        rect(x + 3, y + 2, 4, 8, C(138,90,48));
        rect(x + 2, y + 1, 6, 3, C(194,195,199));
        frame_rect(x + 2, y + 1, 6, 3, COL_OUTLINE);
        px(x + 5, y + 6, C(107,68,35));
        pulse_frame(x + 1, y, 8, 10);
        break; }
    case 'K': { /* poste p/ gancho */
        draw_floor_tile(x, y, tx, ty, 1);
        rect(x + 4, y + 3, 2, 7, C(107,68,35));
        ring(x + 5, y + 2, 2, COL_GOLD);
        px(x + 5, y + 2, COL_WHITE);
        pulse_frame(x + 1, y, 8, 10);
        break; }
    case 'L': { /* lampiao */
        draw_floor_tile(x, y, tx, ty, 1);
        rect(x + 4, y + 4, 2, 6, C(61,68,104));
        draw_item_icon(x + 5, y + 3, ITEM_LANTERN, 1);
        break; }
    case 'J': { /* pote/barril quebravel */
        draw_floor_tile(x, y, tx, ty, 1);
        shadow_ellipse(x + 5, y + 10, 4);
        ellipse(x + 5, y + 6, 4, 4, C(201,90,30));
        ellipse(x + 4, y + 4, 2, 2, C(255,163,0));
        rect(x + 2, y + 2, 6, 2, C(150,60,20));
        pulse_frame(x, y + 1, 10, 9);
        break; }
    case 'E': { /* altar do eclipse */
        draw_floor_tile(x, y, tx, ty, 1);
        rect(x + 1, y + 7, 8, 3, C(61,68,104));
        disc(x + 5, y + 4, 3, COL_GOLD);
        disc(x + 6, y + 3, 2, C(29,43,83));
        pulse_frame(x, y, 10, 10);
        break; }
    case 'N': { /* rede/ancora decorativa do porto */
        draw_floor_tile(x, y, tx, ty, 1);
        line(x + 1, y + 1, x + 9, y + 9, C(232,220,192));
        line(x + 9, y + 1, x + 1, y + 9, C(232,220,192));
        frame_rect(x + 1, y + 1, 8, 8, C(201,168,106));
        break; }
    case 'U': { /* duna alta */
        draw_floor_tile(x, y, tx, ty, 1);
        ellipse(x + 5, y + 7, 5, 3, tint(tp->floor, 1, 6));
        line(x + 1, y + 7, x + 9, y + 5, COL_WHITE);
        break; }
    case ',': draw_floor_tile(x, y, tx, ty, 1); break;
    case '.': default: draw_floor_tile(x, y, tx, ty, 0); break;
    }
    /* sombra projetada da parede acima sobre o chao */
    if (!is_wallish(ch) && ch != '~' && ch != ' ' &&
        is_wallish(grid_at(tx, ty - 1))) {
        int i;
        for (i = 0; i < TILE; i += 2) px(x + i, y, shade(getpx(x + i, y), 3, 4));
        rect(x, y + 1, TILE, 1, shade(getpx(x, y + 1), 7, 8));
    }
}

/* portas nas bordas: abertura de 2 tiles no centro de cada lado com saida */
static void draw_door_side(const ExitDef *ex, int side) {
    /* side: 0 norte 1 leste 2 sul 3 oeste */
    int i, locked_key = 0, grate = 0;
    if (ex->to < 0) return;
    if (ex->lock == 1 && !(ex->flag >= 0 && flag_get(ex->flag))) locked_key = 1;
    if (ex->lock == 2 && !(ex->flag >= 0 && flag_get(ex->flag))) grate = 1;
    if (ex->lock == 3) grate = 1;
    if (g.boss.alive && g.boss.sealed) grate = 1;
    for (i = 0; i < 2; i++) {
        int tx, ty, x, y;
        if (side == 0) { tx = 7 + i; ty = 0; }
        else if (side == 2) { tx = 7 + i; ty = GRID_H - 1; }
        else if (side == 3) { tx = 0; ty = 4 + i; }
        else { tx = GRID_W - 1; ty = 4 + i; }
        x = tx * TILE; y = PLAY_Y + ty * TILE;
        if (ex->lock == 4) { /* saida secreta: parede rachada */
            draw_wall_tile(x, y, tx, ty, !(ex->flag >= 0 && flag_get(ex->flag)));
            if (ex->flag >= 0 && flag_get(ex->flag)) {
                rect(x + 1, y + 1, 8, 9, C(18,16,32));
            }
            continue;
        }
        /* abertura: chao escuro de passagem + batentes */
        rect(x, y, TILE, TILE, C(52,44,58));
        rect(x + 1, y + 1, 8, 8, C(36,30,46));
        if (side == 0 || side == 2) {
            if (i == 0) rect(x, y, 2, TILE, theme_pal()->wall_d);
            else rect(x + 8, y, 2, TILE, theme_pal()->wall_d);
            rect(x, side == 0 ? y : y + 8, TILE, 2, theme_pal()->trim);
        } else {
            if (i == 0) rect(x, y, TILE, 2, theme_pal()->wall_d);
            else rect(x, y + 8, TILE, 2, theme_pal()->wall_d);
            rect(side == 3 ? x : x + 8, y, 2, TILE, theme_pal()->trim);
        }
        if (locked_key) {
            /* porta de madeira com fechadura dourada */
            rect(x + 1, y + 1, 8, 8, C(140,92,48));
            rect(x + 3, y + 1, 1, 8, C(104,68,36));
            rect(x + 6, y + 1, 1, 8, C(104,68,36));
            rect(x + 1, y + 1, 8, 1, C(176,124,72));
            if (i == 0) {
                int kx = side == 1 ? x + 3 : x + 8;
                disc(kx, y + 5, 2, COL_GOLD);
                px(kx, y + 5, COL_BLACK); px(kx, y + 6, COL_BLACK);
            }
        } else if (grate) {
            /* grade de ferro */
            int b;
            for (b = 0; b < 3; b++)
                rect(x + 2 + b * 3, y + 1, 1, 8, C(170,178,196));
            rect(x + 1, y + 3, 8, 1, C(120,128,146));
            rect(x + 1, y + 7, 8, 1, C(120,128,146));
            px(x + 2, y + 1, COL_WHITE); px(x + 8, y + 1, COL_WHITE);
        } else {
            /* passagem livre: luz do outro lado */
            rect(x + 3, y + 3, 4, 4, C(70,62,88));
            px(x + 4, y + 4, C(110,100,140));
        }
    }
}
static void draw_doors(void) {
    const RoomDef *rd = &ROOMS[g.room];
    draw_door_side(&rd->exit_n, 0);
    draw_door_side(&rd->exit_e, 1);
    draw_door_side(&rd->exit_s, 2);
    draw_door_side(&rd->exit_w, 3);
}

/* blocos empurraveis, pickups, projeteis, particulas */
static void draw_blocks(void) {
    int i;
    for (i = 0; i < g.n_blocks && i < MAX_BLOCKS; i++) {
        int cx = (int)(g.blocks[i].x + 0.5f);
        int cy = (int)(g.blocks[i].y + 0.5f);
        int x = cx - 5, y = cy - 5;
        shadow_ellipse(cx, cy + 6, 5);
        rect(x + 1, y + 1, 9, 9, C(150,158,176));
        rect(x + 1, y + 1, 9, 2, C(196,204,220));
        rect(x + 1, y + 8, 9, 2, C(104,112,132));
        frame_rect(x + 1, y + 1, 9, 9, C(70,76,94));
        /* runa / desenho no bloco */
        if (g.blocks[i].seated) {
            px(cx, cy, C(64,220,130)); px(cx - 1, cy - 1, C(64,220,130));
            px(cx + 1, cy - 1, C(64,220,130)); px(cx, cy + 1, C(64,220,130));
        } else {
            ring(cx, cy, 2, C(110,118,138));
            px(cx, cy, COL_GOLD_D);
        }
        pulse_frame(x, y, 11, 11);
    }
}
static void draw_pickups(void) {
    int i;
    for (i = 0; i < MAX_PICKUPS; i++) {
        const Pickup *p = &g.pickups[i];
        int cx, cy, bob;
        if (!p->alive) continue;
        cx = (int)(p->x + 0.5f);
        bob = (int)(sin(g.frame * 0.18 + i * 1.7) * 1.5);
        cy = (int)(p->y + 0.5f) + bob;
        shadow_ellipse(cx, (int)(p->y + 0.5f) + 5, 4);
        switch (p->type) {
        case 0: draw_heart(cx - 4, cy - 3, 2); break;
        case 1: draw_rupee(cx, cy, C(64,200,96), C(36,140,64)); break;
        case 2: draw_rupee(cx, cy, C(80,160,248), C(44,104,196)); break;
        case 3: draw_key_icon(cx, cy); break;
        case 4: draw_item_icon(cx, cy, ITEM_BOW, 1); break;
        case 5: draw_item_icon(cx, cy, ITEM_BOMB, 1); break;
        case 6: draw_item_icon(cx, cy, ITEM_POTION, 1); px(cx, cy - 6, COL_GOLD_L); break;
        case 7: /* isca */ ellipse(cx, cy, 4, 2, C(41,173,255)); px(cx + 4, cy, C(126,214,255)); px(cx - 2, cy - 1, COL_WHITE); break;
        case 8: /* coracao temporario */ draw_heart(cx - 4, cy - 3, 2); ring(cx, cy, 6, COL_CYAN); break;
        case 9: draw_item_icon(cx, cy, ITEM_BOW, 1); px(cx + 4, cy - 5, C(255,120,40)); break;
        case 10: draw_item_icon(cx, cy, ITEM_BOW, 1); px(cx + 4, cy - 5, COL_CYAN); break;
        default: draw_rupee(cx, cy, COL_GOLD, COL_GOLD_D); break;
        }
        if (((g.frame / 8) + i) % 4 == 0) px(cx + 5, cy - 4, COL_WHITE);
    }
}
static void draw_projectiles(void) {
    int i;
    for (i = 0; i < MAX_PROJ; i++) {
        const Proj *p = &g.projs[i];
        int cx, cy;
        double ang;
        if (!p->alive) continue;
        cx = (int)(p->x + 0.5f); cy = (int)(p->y + 0.5f);
        ang = atan2(p->vy, p->vx);
        switch (p->type) {
        case 0: /* pedra */
            disc(cx, cy, 2, C(150,140,130));
            px(cx - 1, cy - 1, C(200,192,180)); px(cx + 1, cy + 1, C(104,96,88));
            break;
        case 1: { /* flecha orientada */
            int tx = cx - (int)(cos(ang) * 5), ty = cy - (int)(sin(ang) * 5);
            int hx = cx + (int)(cos(ang) * 4), hy = cy + (int)(sin(ang) * 4);
            line(tx, ty, hx, hy, C(190,150,96));
            px(hx, hy, g.ice_arrows ? COL_CYAN : g.fire_arrows ? C(255,163,0) : COL_WHITE);
            px(tx, ty - 1, COL_RED); px(tx, ty + 1, COL_RED);
            if (g.fire_arrows) { px(cx, cy - 2, C(255,120,40)); px(tx, ty, COL_GOLD_L); }
            if (g.ice_arrows) { px(cx, cy - 2, COL_WHITE); px(tx, ty, COL_CYAN); }
            break; }
        case 2: /* orbe magico */
            disc(cx, cy, 3, p->reflected ? COL_CYAN : C(164,100,224));
            disc(cx, cy, 2, p->reflected ? COL_WHITE : C(210,170,255));
            px(cx - 1, cy - 1, COL_WHITE);
            if ((g.frame & 1) == 0) px(cx - (int)(p->vx), cy - (int)(p->vy),
                                       p->reflected ? COL_CYAN : C(140,90,220));
            break;
        case 3: /* jato de agua */
            disc(cx, cy, 2, C(80,180,248));
            px(cx - 1, cy - 1, COL_WHITE);
            px(cx - (int)(p->vx * 1.5f), cy - (int)(p->vy * 1.5f), C(140,214,255));
            break;
        case 4: { /* feixe de luz: losango dourado, nucleo branco, rastro */
            int j, k;
            double ca4 = cos(ang), sa4 = sin(ang);
            for (j = 1; j <= 3; j++) { /* faiscas do rastro */
                int tx4 = cx - (int)(ca4 * (6 + j * 3));
                int ty4 = cy - (int)(sa4 * (6 + j * 3));
                if ((g.frame + j) & 1) px(tx4, ty4, COL_GOLD_L);
                px(tx4 + (j & 1 ? 1 : -1), ty4 - 1, COL_WHITE);
            }
            for (j = -7; j <= 7; j++) {
                int half = 3 - (j < 0 ? -j : j) / 3;
                int X = cx + (int)(ca4 * j), Y = cy + (int)(sa4 * j);
                for (k = -half; k <= half; k++) {
                    int X2 = X + (int)(-sa4 * k), Y2 = Y + (int)(ca4 * k);
                    px(X2, Y2, k == 0 ? COL_WHITE :
                       (k == -half || k == half) ? C(255,170,40) : COL_GOLD_L);
                }
            }
            px(cx + (int)(ca4 * 9), cy + (int)(sa4 * 9), COL_WHITE);
            break; }
        case 5: { /* bumerangue em V girando, rastro bem discreto */
            if ((g.frame & 3) == 0)
                px(cx - (int)(p->vx * 0.04f), cy - (int)(p->vy * 0.04f),
                   C(220,180,130));
            draw_boomerang_v(cx, cy, g.frame * 0.65);
            break; }
        case 6: /* fragmento de cristal */
            draw_crystal(cx, cy, 1, C(190,120,248));
            break;
        case 7: { /* bomba plantada, pavio piscando */
            shadow_ellipse(cx, cy + 5, 4);
            disc(cx, cy, 4, C(38,40,58));
            disc(cx - 1, cy - 1, 2, C(90,96,120));
            px(cx - 2, cy - 2, COL_WHITE);
            px(cx, cy - 5, C(150,110,60));
            if ((g.frame / 4) & 1) { px(cx + 1, cy - 6, COL_GOLD); px(cx, cy - 7, C(255,160,80)); }
            break; }
        case 8: /* onda de choque */
            ring(cx, cy, 4 + (p->t % 8), C(255,180,120));
            ring(cx, cy, 2 + (p->t % 8), COL_WHITE);
            break;
        case 9: /* gancho projetil */
            disc(cx, cy, 2, C(194,195,199)); px(cx, cy, COL_GOLD);
            line(cx, cy, cx - 4, cy - 3, COL_WHITE);
            line(cx, cy, cx + 4, cy - 3, COL_WHITE);
            break;
        case 10: case 11: { /* flecha fogo/gelo */
            int tx2 = cx - (int)(cos(ang) * 5), ty2 = cy - (int)(sin(ang) * 5);
            int hx2 = cx + (int)(cos(ang) * 4), hy2 = cy + (int)(sin(ang) * 4);
            line(tx2, ty2, hx2, hy2, C(190,150,96));
            px(hx2, hy2, p->type == 10 ? C(255,163,0) : COL_CYAN);
            px(cx, cy - 2, p->type == 10 ? C(255,120,40) : COL_WHITE);
            px(tx2, ty2, p->type == 10 ? COL_GOLD_L : COL_CYAN);
            break; }
        case 12: { /* ancora da Ondina girando */
            double a2 = g.frame * 0.6;
            int ex = cx + (int)(cos(a2) * 6), ey = cy + (int)(sin(a2) * 6);
            line(cx - (ex - cx), cy - (ey - cy), ex, ey, C(194,195,199));
            ring(ex, ey, 3, COL_GOLD);
            px(cx, cy, COL_WHITE);
            break; }
        default:
            disc(cx, cy, 2, COL_WHITE);
            break;
        }
    }
}
static void draw_particles(void) {
    static const unsigned int PCOL[8] = {
        COL_WHITE, COL_GOLD, COL_RED, C(64,220,130),
        COL_CYAN, C(190,120,248), C(255,160,80), C(150,160,180)
    };
    int i;
    for (i = 0; i < MAX_PARTICLES; i++) {
        const Particle *p = &g.parts[i];
        unsigned int c;
        int cx, cy;
        if (!p->alive) continue;
        cx = (int)(p->x + 0.5f); cy = (int)(p->y + 0.5f);
        if (p->color > 0xFFFF) c = (unsigned int)p->color;   /* 0xRRGGBB */
        else c = PCOL[p->color & 7];                          /* indice */
        if (p->life > 0 && p->t > p->life * 3 / 4) c = shade(c, 1, 2);
        px(cx, cy, c);
        if (p->life > 12) px(cx + 1, cy, c);
    }
}

/* HUD superior (16px) + rodape de objetivo (116..119) */
static void draw_hud(void) {
    char buf[32];
    int i, x;
    rect(0, 0, LW, 8, C(29,43,83));
    rect(0, 8, LW, HUD_H - 8, C(18,26,61));
    rect(0, HUD_H - 1, LW, 1, COL_GOLD_D);
    rect(0, HUD_H - 2, LW, 1, C(90,64,28));
    /* coracoes / meios-coracoes: comeca com 4 e cresce; o espacamento
     * encolhe (e o coracao tambem) p/ nunca invadir os contadores */
    {
        int hearts = (g.max_hp_half + 1) / 2;
        int spacing, small = 0;
        if (hearts < 1) hearts = 1;
        if (hearts > 12) hearts = 12;
        if (hearts <= 6) spacing = 9;
        else if (hearts <= 8) { spacing = 7; small = 1; }
        else { spacing = 6; small = 1; }
        for (i = 0; i < hearts; i++) {
            int fill = g.hp_half >= (i + 1) * 2 ? 2 :
                       g.hp_half == i * 2 + 1 ? 1 : 0;
            if (small) draw_heart_small(1 + i * spacing, 1, fill);
            else draw_heart(2 + i * spacing, 1, fill);
        }
    }
    /* rupias, chaves, fragmentos: alinhados a direita, antes da caixinha */
    {
        char b1[16], b2[16], b3[16];
        int w;
        snprintf(b1, sizeof b1, "%d", g.rupees);
        snprintf(b2, sizeof b2, "%d", g.keys);
        snprintf(b3, sizeof b3, "%d/5", g.fragments);
        /* v14: contadores condensados, colunas fixas sem encavalar
         * nos coracoes nem na caixinha do item */
        w = 7 + text_cond_w(b1) + 4 + 7 + text_cond_w(b2) + 4 +
            7 + text_cond_w(b3);
        x = 121 - w;
        if (x < 60) x = 60;
        draw_rupee(x + 3, 5, g.rupee_bag >= 2 ? COL_GOLD : g.rupee_bag == 1 ? C(41,173,255) : C(0,228,54),
                   g.rupee_bag >= 2 ? COL_GOLD_D : g.rupee_bag == 1 ? C(29,78,158) : C(30,143,70));
        text_cond(x + 7, 1, b1, COL_TEXT);
        x += 7 + text_cond_w(b1) + 4;
        draw_key_icon(x + 3, 5);
        text_cond(x + 7, 1, b2, COL_TEXT);
        x += 7 + text_cond_w(b2) + 4;
        draw_fragment_icon(x + 3, 5, g.fragments > 0);
        text_cond(x + 7, 1, b3, COL_CYAN);
    }
    /* poderes (icones pequenos) na linha de baixo do HUD; o nome da
     * sala tem prioridade e os icones so entram onde couber (v14) */
    {
        const char *rn = g.lang ? ROOMS[g.room].name_en : ROOMS[g.room].name_pt;
        int name_w = (!g.twilight && !g.arena && rn) ? text_cond_w(rn) : 0;
        int limit = 121 - (name_w ? name_w + 6 : 0);
        x = 3;
        for (i = 0; i < 8; i++) {
            if (g.powers & (1 << i)) {
                if (x + 7 > limit) break;
                draw_power_icon(x + 3, 12, i, 1, i == 6 ? g.glass_cd == 0 : 1);
                x += 7;
            }
        }
    }
    /* coracao temporario (ciano, apos os normais) */
    if (g.temp_heart_half > 0) {
        int hx2 = 4 + ((g.max_hp_half + 1) / 2) * 9;
        if (hx2 < 84) { draw_heart_small(hx2, 1, g.temp_heart_half >= 2 ? 2 : 1);
            ring(hx2 + 3, 4, 5, COL_CYAN); }
    }
    /* cronometro do Crepusculo / placar da Arena: 2a linha, direita,
     * sem encavalar nos contadores da 1a linha (v14) */
    if (g.twilight || g.arena) {
        char tb[24];
        if (g.arena) snprintf(tb, sizeof tb, "%d/12", g.arena_boss_idx + 1);
        else { int sec = g.timer_frames / 60;
               snprintf(tb, sizeof tb, "%d:%02d", sec / 60, sec % 60); }
        draw_power_icon(121 - text_cond_w(tb) - 5, 12, g.arena ? 4 : 7, 1, 1);
        text_cond(121 - text_cond_w(tb), 9, tb,
                  g.twilight ? C(255,180,120) : COL_GOLD_L);
    }
    /* nome da sala em ciano (2a linha, como na web) */
    if (!g.twilight && !g.arena) {
        const char *rn = g.lang ? ROOMS[g.room].name_en : ROOMS[g.room].name_pt;
        if (rn) text_cond(121 - text_cond_w(rn), 9, rn, C(126,214,255));
    }
    /* item selecionado em caixinha (canto direito) */
    {
        int bx = LW - 36, by = 1;
        static const char *const ITEM_LABEL[ITEM_COUNT] = {
            "BOOM", "ARCO", "BOMBA", "POCAO", "GANCH",
            "CAPA", "MARTE", "LUZ", "GELO", "INVI" };
        rect(bx, by, 35, 14, C(8,12,32));
        frame_rect(bx, by, 35, 14, COL_GOLD_D);
        if (g.selected >= 0 && g.selected < ITEM_COUNT &&
            g.has_item[g.selected]) {
            int cnt = g.selected == ITEM_BOW ? g.arrows :
                      g.selected == ITEM_BOMB ? g.bombs :
                      g.selected == ITEM_POTION ? g.potions + g.potions_big : -1;
            if (g.selected == ITEM_INVIS_CAPE && g.invis_cd > 0 &&
                g.invis_t <= 0) {
                /* recarga: icone piscando/apagado ate poder usar */
                int lit = (g.frame / 6) & 1;
                draw_item_icon_lit(bx + 7, by + 7, g.selected, 1, lit, 0);
                frame_rect(bx, by, 35, 14, lit ? COL_INVIS_D : C(52,56,76));
            } else {
                draw_item_icon(bx + 7, by + 7, g.selected, 1);
                if (g.selected == ITEM_INVIS_CAPE && g.invis_t > 0) {
                    frame_rect(bx, by, 35, 14, COL_INVIS);
                    ring(bx + 7, by + 7, 6, COL_INVIS);
                }
            }
            {   /* rotulo micro sempre dentro da caixinha (v14) */
                const char *lab = ITEM_LABEL[g.selected];
                int lx = bx + 34 - micro_len(lab) * 4;
                micro_text(lx, by + 2, lab,
                           g.selected == ITEM_INVIS_CAPE && g.invis_t > 0
                               ? COL_INVIS : C(247,237,210), 8);
            }
            if (cnt >= 0) {
                snprintf(buf, sizeof buf, "x%d", cnt);
                text_cond(bx + 34 - text_cond_w(buf), by + 7, buf, COL_GOLD_L);
            }
        } else {
            render_text(bx + 15, by + 3, "-", COL_DIM, 1);
        }
        /* letrinha do botao */
        px(bx + 1, by + 1, COL_GOLD);
    }
}

/* caverna escura: circulo de luz ao redor do heroi (+tochas/cristais) */
static void apply_darkness(void) {
    int x, y, hx = (int)g.px, hy = (int)g.py;
    int flick = (g.frame / 7) % 3;
    int rad = 40 + flick;
    if (g.has_item[ITEM_LANTERN] && g.selected == ITEM_LANTERN) rad = 62 + flick;
    else if (g.has_item[ITEM_LANTERN]) rad = 50 + flick;
    /* posicoes de luz extra */
    int lx[8], ly[8], nl = 0, tx, ty;
    for (ty = 0; ty < GRID_H && nl < 8; ty++)
        for (tx = 0; tx < GRID_W && nl < 8; tx++) {
            char ch = grid_at(tx, ty);
            if (ch == '*') { lx[nl] = tx * TILE + 5; ly[nl] = PLAY_Y + ty * TILE + 5; nl++; }
            else if (ch == '!') {
                int idx = count_char_before('!', tx, ty);
                if ((g.torches_lit >> idx) & 1) {
                    lx[nl] = tx * TILE + 5; ly[nl] = PLAY_Y + ty * TILE + 5; nl++;
                }
            }
        }
    for (y = PLAY_Y; y < PLAY_Y + PLAY_H; y++)
        for (x = 0; x < LW; x++) {
            int dx = x - hx, dy = y - hy;
            int d2 = dx * dx + dy * dy;
            int i, t;
            for (i = 0; i < nl; i++) {
                int ex = x - lx[i], ey = y - ly[i];
                int e2 = ex * ex + ey * ey;
                if (e2 < d2) d2 = e2;
            }
            if (d2 <= rad * rad / 4) continue;              /* centro claro */
            if (d2 >= rad * rad) t = 7;                     /* breu */
            else t = 1 + (d2 - rad * rad / 4) * 6 / (rad * rad - rad * rad / 4);
            if (t > 7) t = 7;
            /* dithering na borda do circulo */
            if (t < 7 && ((x + y) & 1) && t > 1) t--;
            fb[y * LW + x] = mix(fb[y * LW + x], C(4,4,14), t, 8);
        }
}
/* vento: rajadas horizontais + folhas */
static void draw_wind(void) {
    int i, dir = g.wind_t < 0 ? -1 : 1;
    if (ROOMS[g.room].puzzle != PZ_WIND && g.wind_t == 0) return;
    if (g.wind_t == 0) return;
    for (i = 0; i < 26; i++) {
        int speed = 2 + (i % 3);
        int wx = (irnd(i, 3, 91, LW) + dir * g.frame * speed) % (LW + 24);
        int wy = PLAY_Y + 4 + irnd(i, 7, 93, PLAY_H - 8);
        int len = 5 + (i % 4) * 3;
        if (wx < 0) wx += LW + 24;
        wx -= 12;
        line(wx, wy, wx + dir * len, wy, C(230,244,255));
        if (i % 4 == 0) px(wx + dir * (len + 2), wy - 1, C(150,220,140));
    }
}

/* tela de jogo completa (tambem fundo de dialogo/loja/pause/mensagem) */
static void apply_twilight_grade(void) {
    /* v15: o visual Crepusculo virou a identidade do jogo inteiro:
     * veu entardecido arroxeado em TODAS as salas (campanha normal,
     * Modo Crepusculo dificil e Arena), leitura preservada. E so
     * design: nenhuma regra de dificuldade muda aqui.
     * v16: excecao pedida pelo Robson — Campos de Girassol ficam
     * ensolarados e claros, cores naturais, sem o veu. */
    int x, y;
    if (ROOMS[g.room].theme == TH_GIRASSOL) return;
    for (y = PLAY_Y; y < LH; y++)
        for (x = 0; x < LW; x++) {
            unsigned int c = fb[y * LW + x];
            unsigned int dusk = y < 66 ? C(126,60,140) : C(70,40,110);
            fb[y * LW + x] = mix(c, dusk, 1, 5);
        }
    /* v16: sem a lua no canto (pedido do Robson) — fica o veu
     * entardecido e as estrelas nas bordas superiores da sala */
    for (x = 0; x < 18; x++) {
        int sx = irnd(x, 3, 201, LW), sy = PLAY_Y + irnd(x, 5, 203, 18);
        if (((g.frame / 16) + x) % 3) px(sx, sy, COL_WHITE);
    }
}
static void draw_arena_decor(void) {
    int i;
    /* bandeirinhas + tochas laterais */
    for (i = 0; i < 16; i++) {
        int bx = i * 10 + 5, by = PLAY_Y + 2 + ((i & 1) ? 2 : 0);
        static const unsigned int BC[4] = { COL_RED, COL_GOLD, C(41,173,255), C(0,228,54) };
        rect(bx - 2, by, 5, 1, C(107,68,35));
        px(bx, by + 1, BC[i & 3]); px(bx - 1, by + 2, BC[i & 3]); px(bx + 1, by + 2, BC[i & 3]);
        px(bx, by + 3, BC[i & 3]);
    }
    for (i = 0; i < 2; i++) {
        int tx2 = i ? LW - 6 : 5, ty2 = PLAY_Y + 50;
        rect(tx2 - 1, ty2, 3, 10, C(107,68,35));
        ellipse(tx2, ty2 - 3, 3, 4, C(255,163,0));
        ellipse(tx2, ty2 - 3, 1, 2, COL_GOLD_L);
        if ((g.frame / 6 + i) % 2) px(tx2, ty2 - 8, COL_WHITE);
    }
}

/* ---- cenario dos Campos de Girassol (fundo, atras das entidades) ---- */
static void draw_pollen(int n, int seed) {
    int i;
    for (i = 0; i < n; i++) {
        int px_ = (irnd(i, seed, 211, LW) + g.frame / 6 + i * 7) % LW;
        int py_ = PLAY_Y + 4 + (irnd(i, seed + 1, 213, PLAY_H - 10) +
                  (int)(sin(g.frame * 0.05 + i) * 3) + PLAY_H) % (PLAY_H - 8);
        px(px_, py_, i & 1 ? C(255,240,180) : COL_GOLD_L);
    }
}
static void draw_girassol_decor(void) {
    const RoomDef *rd = &ROOMS[g.room];
    int i;
    if (rd->theme != TH_GIRASSOL) return;
    /* sol da manha no canto, raios suaves */
    disc(150, PLAY_Y + 6, 6, C(240,222,160));
    disc(150, PLAY_Y + 6, 4, C(248,238,200));
    for (i = 0; i < 8; i++) {
        double a = i * 0.785 + g.frame * 0.008;
        line(150 + (int)(cos(a) * 9), PLAY_Y + 6 + (int)(sin(a) * 9),
             150 + (int)(cos(a) * 12), PLAY_Y + 6 + (int)(sin(a) * 12),
             C(232,210,150));
    }
    switch (g.room) {
    case R_GIRASSOL: {
        /* girassois altos nos cantos + polen dourado no ar */
        draw_sunflower(12, PLAY_Y + 34, 15, 1);
        draw_sunflower(142, PLAY_Y + 32, 14, 2);
        draw_sunflower(150, PLAY_Y + 98, 15, 3);
        draw_pollen(7, 5);
        break; }
    case R_MOINHO: {
        /* moinho de pedra e madeira, pas girando devagar */
        int hx = 26, hy = PLAY_Y + 22, r;
        for (r = 0; r < 34; r++) { /* torre afunilando */
            int wdt = 13 - r / 5;
            rect(hx - wdt, hy + 8 + r, wdt * 2, 1,
                 r % 6 == 5 ? C(150,138,120) : C(196,182,158));
        }
        rect(hx - 4, hy + 32, 8, 10, C(110,72,40));      /* porta */
        frame_rect(hx - 4, hy + 32, 8, 10, C(74,46,26));
        rect(hx - 3, hy + 16, 6, 6, C(255,216,124));     /* janela acesa */
        frame_rect(hx - 3, hy + 16, 6, 6, C(110,72,40));
        /* telhado conico */
        for (r = 0; r < 8; r++)
            rect(hx - 11 + r, hy + 8 - r, 22 - r * 2, 1,
                 r & 1 ? C(150,80,52) : C(176,98,62));
        /* 4 pas com trelica, girando */
        for (i = 0; i < 4; i++) {
            double a = g.frame * 0.02 + i * 1.571;
            int ex = hx + (int)(cos(a) * 24), ey = hy + (int)(sin(a) * 24);
            int mx = hx + (int)(cos(a) * 11), my = hy + (int)(sin(a) * 11);
            int ox = (int)(-sin(a) * 6), oy = (int)(cos(a) * 6);
            int fill;
            for (fill = 0; fill <= 6; fill += 2)
                line(mx + ox * fill / 6, my + oy * fill / 6,
                     ex + ox * fill / 6, ey + oy * fill / 6,
                     fill == 6 ? C(150,102,60) : C(246,232,200));
            line(hx, hy, ex, ey, C(110,72,40));
            line(mx, my, mx + ox, my + oy, C(150,102,60));
            line(ex, ey, ex + ox, ey + oy, C(150,102,60));
            px(ex + ox, ey + oy, COL_WHITE);
        }
        disc(hx, hy, 3, C(110,72,40)); px(hx, hy, COL_GOLD_L);
        draw_sunflower(146, PLAY_Y + 96, 13, 7);
        draw_pollen(5, 9);
        break; }
    case R_LAGOA: {
        /* juncos nas bordas, libelula passeando, brilho na agua */
        for (i = 0; i < 6; i++) {
            int rx = 8 + i * 3, sway = (int)(sin(g.frame * 0.06 + i) * 1.5);
            line(rx, PLAY_Y + 98, rx + sway, PLAY_Y + 84, C(47,140,62));
            rect(rx + sway - 1, PLAY_Y + 80, 2, 5, C(110,72,40));
        }
        for (i = 0; i < 5; i++) {
            int rx = 146 + i * 3, sway = (int)(sin(g.frame * 0.06 + i + 2) * 1.5);
            line(rx, PLAY_Y + 98, rx + sway, PLAY_Y + 86, C(64,168,74));
            rect(rx + sway - 1, PLAY_Y + 82, 2, 5, C(138,90,48));
        }
        { int dx = 80 + (int)(sin(g.frame * 0.021) * 46);
          int dy = PLAY_Y + 34 + (int)(sin(g.frame * 0.047) * 12);
          int flap = (g.frame / 3) & 1;
          line(dx - 5, dy - 2 - flap, dx + 5, dy - 2 - flap, C(220,246,255));
          line(dx - 4, dy + 1 + flap, dx + 4, dy + 1 + flap, C(180,230,250));
          line(dx - 3, dy, dx + 4, dy, C(64,180,220));
          px(dx + 5, dy, C(29,43,83)); }
        draw_pollen(8, 13);
        break; }
    case R_ESPELHOS: {
        /* raios de luz entrando em diagonal + poeira brilhante */
        for (i = 0; i < 4; i++) {
            int rx = 18 + i * 36 + ((g.frame / 30 + i) % 3);
            int j;
            for (j = 0; j < 44; j += 2)
                px(rx + j / 2, PLAY_Y + 4 + j,
                   mix(getpx(rx + j / 2, PLAY_Y + 4 + j), COL_GOLD_L, 1, 4));
        }
        draw_pollen(8, 17);
        draw_sunflower(12, PLAY_Y + 96, 15, 8);
        draw_sunflower(148, PLAY_Y + 96, 15, 9);
        break; }
    case R_CELEIRO: {
        /* fachada do celeiro ao fundo: ripas, X branco, feno */
        int bx = 8, by = PLAY_Y + 2, r;
        rect(bx, by + 12, 54, 26, C(164,82,64));
        for (r = 0; r < 7; r++)
            rect(bx + 3 + r * 8, by + 12, 1, 26, C(134,62,48));
        for (r = 0; r < 9; r++) /* telhado gambrel */
            rect(bx - 3 + r * 2, by + 11 - r, 60 - r * 4, 1,
                 r & 1 ? C(150,96,52) : C(176,118,66));
        rect(bx + 18, by + 20, 18, 18, C(146,70,56));
        frame_rect(bx + 18, by + 20, 18, 18, COL_WHITE);
        line(bx + 18, by + 20, bx + 35, by + 37, COL_WHITE);
        line(bx + 35, by + 20, bx + 18, by + 37, COL_WHITE);
        rect(bx + 23, by + 6, 8, 7, C(255,216,124)); /* janelinha do feno */
        frame_rect(bx + 23, by + 6, 8, 7, COL_WHITE);
        disc(bx + 6, by + 34, 5, C(232,196,104));    /* fardos */
        ring(bx + 6, by + 34, 3, C(190,148,64));
        disc(bx + 49, by + 35, 4, C(214,172,80));
        ring(bx + 49, by + 35, 2, C(176,134,58));
        draw_sunflower(148, PLAY_Y + 96, 13, 11);
        draw_pollen(8, 21);
        break; }
    case R_COLINA: {
        /* colina verde ao fundo, vento com folhas, catavento */
        int x;
        for (x = 0; x < LW; x++) {
            int hh = 14 + (int)(sin(x * 0.045) * 6) + (int)(sin(x * 0.013 + 2) * 4);
            rect(x, PLAY_Y, 1, hh, C(128,182,104));
            px(x, PLAY_Y + hh, C(156,204,132));
            if ((x + g.frame / 8) % 17 == 0) px(x, PLAY_Y + hh + 3, C(190,240,160));
        }
        for (i = 0; i < 12; i++) { /* rajadas com folhinhas */
            int wx = (irnd(i, 3, 221, LW) + g.frame * (2 + i % 3)) % (LW + 20) - 10;
            int wy = PLAY_Y + 16 + irnd(i, 7, 223, 70);
            line(wx, wy, wx + 8 + (i % 3) * 3, wy - 1, C(240,252,240));
            if (i % 3 == 0) px(wx + 11, wy - 2, C(140,220,110));
        }
        { int px_ = 138, py_ = PLAY_Y + 30; /* catavento */
          line(px_, py_ + 22, px_, py_, C(110,72,40));
          for (i = 0; i < 4; i++) {
              double a = g.frame * 0.09 + i * 1.571;
              int ex = px_ + (int)(cos(a) * 8), ey = py_ + (int)(sin(a) * 8);
              line(px_, py_, ex, ey, i & 1 ? COL_RED : COL_GOLD);
              disc(ex, ey, 2, i & 1 ? C(255,150,150) : COL_GOLD_L);
          }
          px(px_, py_, COL_WHITE); }
        draw_sunflower(12, PLAY_Y + 96, 13, 12);
        draw_pollen(6, 25);
        break; }
    case R_ALVORADA: {
        /* altar da alvorada: degraus, pilares, sol com raios */
        int cx = 80, cy = PLAY_Y + 16, r;
        for (r = 0; r < 12; r++) { /* raios girando atras do sol */
            double a = r * 0.524 + g.frame * 0.01;
            line(cx + (int)(cos(a) * 12), cy + (int)(sin(a) * 12),
                 cx + (int)(cos(a) * (r & 1 ? 16 : 20)),
                 cy + (int)(sin(a) * (r & 1 ? 16 : 20)), COL_GOLD);
        }
        disc(cx, cy, 11, C(240,216,148));
        disc(cx, cy, 8, C(248,238,202));
        px(cx - 3, cy - 3, COL_WHITE);
        for (i = 0; i < 2; i++) { /* pilares */
            int px_ = cx + (i ? 24 : -28);
            rect(px_, cy - 2, 5, 26, C(220,210,190));
            rect(px_, cy - 2, 2, 26, COL_WHITE);
            rect(px_ - 1, cy - 4, 7, 3, COL_GOLD_D);
            rect(px_ - 1, cy + 23, 7, 3, C(170,158,136));
        }
        rect(cx - 16, cy + 16, 32, 5, C(200,188,166));  /* mesa do altar */
        rect(cx - 16, cy + 16, 32, 1, COL_GOLD_L);
        rect(cx - 20, cy + 21, 40, 4, C(178,166,144));  /* degraus */
        rect(cx - 24, cy + 25, 48, 4, C(156,144,124));
        draw_crystal(cx, cy + 10, 1, COL_GOLD_L);
        /* feixes de luz descendo do altar */
        for (i = -2; i <= 2; i++) {
            int j;
            for (j = 0; j < 34; j += 2)
                px(cx + i * 9 + j / 6, cy + 18 + j,
                   mix(getpx(cx + i * 9 + j / 6, cy + 18 + j), COL_GOLD_L, 1, 5));
        }
        draw_sunflower(14, PLAY_Y + 96, 14, 14);
        draw_sunflower(146, PLAY_Y + 96, 14, 15);
        draw_pollen(8, 29);
        break; }
    default:
        draw_pollen(5, 31);
        break;
    }
}
/* feixe de luz entre espelhos (PZ_MIRROR_LIGHT) */
static void draw_mirror_beam(void) {
    const RoomDef *rd = &ROOMS[g.room];
    int xs[10], ys[10], n = 0, tx, ty, i;
    int sx = 10, sy = PLAY_Y + 8, ex = LW - 10, ey = PLAY_Y + 50;
    int solved;
    if (rd->puzzle != PZ_MIRROR_LIGHT) return;
    for (ty = 0; ty < GRID_H; ty++) for (tx = 0; tx < GRID_W; tx++) {
        char ch = grid_at(tx, ty);
        if (ch == 'E') { ex = tx * TILE + 5; ey = PLAY_Y + ty * TILE + 4; }
        if ((ch == '*' || ch == 'P') && n < 10) {
            xs[n] = tx * TILE + 5; ys[n] = PLAY_Y + ty * TILE + 4; n++;
        }
    }
    if (n == 0) return;
    solved = puzzle_solved();
    /* fonte: sol no canto superior esquerdo */
    disc(sx, sy, 4, COL_GOLD_L); px(sx, sy, COL_WHITE);
    for (i = 0; i <= n; i++) {
        int x0 = i == 0 ? sx : xs[i - 1], y0 = i == 0 ? sy : ys[i - 1];
        int x1 = i < n ? xs[i] : ex, y1 = i < n ? ys[i] : ey;
        int lit = solved || i <= g.puzzle_step;
        if (lit) {
            line(x0, y0 - 1, x1, y1 - 1, C(255,220,110));
            line(x0, y0, x1, y1, COL_WHITE);
            line(x0, y0 + 1, x1, y1 + 1, COL_GOLD_L);
            /* faisca viajando pelo feixe */
            { int t = (g.frame * 3 + i * 23) % 40;
              int fx = x0 + (x1 - x0) * t / 40, fy = y0 + (y1 - y0) * t / 40;
              px(fx, fy, COL_WHITE); px(fx - 1, fy, COL_GOLD_L);
              px(fx + 1, fy, COL_GOLD_L); px(fx, fy - 1, COL_WHITE); }
        } else {
            int j; /* trecho apagado: pontilhado bem fraquinho */
            for (j = 0; j <= 12; j += 3)
                px(x0 + (x1 - x0) * j / 12, y0 + (y1 - y0) * j / 12,
                   mix(getpx(x0 + (x1 - x0) * j / 12, y0 + (y1 - y0) * j / 12), C(255,240,180), 2, 4));
        }
    }
    if (solved) { /* alvo aceso em festa de luz */
        ring(ex, ey, 6 + ((g.frame / 6) % 4), COL_GOLD_L);
        px(ex, ey - 8, COL_WHITE); px(ex - 7, ey, COL_GOLD_L);
        px(ex + 7, ey, COL_GOLD_L);
    }
}
/* v16: marcador discreto na saida sul da Trilha (grade aberta):
 * setinhas douradas descendo + petalas ao vento, sem outline */
static void draw_girassol_marker(void) {
    int i, bob, crystal;
    if (g.arena) return;
    crystal = (g.room == R_GIRASSOL && flag_get(FL_BOSS_GUARDIAO) &&
               !flag_get(FL_BOSS_CORACAO));
    if (!crystal) {
        if (g.room != R_TRILHA_PORTO) return;
        if (!flag_get(FL_BOSS_ECLIPSE) || flag_get(FL_BOSS_GUARDIAO))
            return;
    }
    bob = (g.frame / 10) % 3;
    for (i = 0; i < 2; i++) {
        int cx = 80, cy = 96 + i * 6 + bob;
        unsigned int c = crystal ? (i ? C(120,200,255) : C(210,245,255))
                                 : (i ? COL_GOLD : COL_GOLD_L);
        line(cx - 4, cy, cx, cy + 3, c);
        line(cx + 4, cy, cx, cy + 3, c);
        line(cx - 4, cy + 1, cx, cy + 4, c);
        line(cx + 4, cy + 1, cx, cy + 4, c);
    }
    for (i = 0; i < 9; i++) {
        int px_ = 58 + ((irnd(i, 9, 301, 44) + g.frame / 5 + i * 13) % 46);
        int py_ = 84 + ((irnd(i, 4, 303, 26) + g.frame / 7) % 28);
        if (crystal) {
            px(px_, py_, C(190,235,255));
            px(px_ + 1, py_, COL_WHITE);
        } else {
            px(px_, py_, C(255,214,64));
            px(px_ + 1, py_, C(240,180,40));
            if (i & 1) px(px_, py_ + 1, C(255,240,170));
        }
    }
}
static void draw_play(void) {
    int tx, ty, i;
    const RoomDef *rd = &ROOMS[g.room];
    for (ty = 0; ty < GRID_H; ty++)
        for (tx = 0; tx < GRID_W; tx++)
            draw_tile(tx, ty);
    draw_girassol_decor();
    draw_doors();
    /* sem rodape: o tile inferior continua ate a borda (116..119) */
    {
        int x, y;
        for (y = 116; y < LH; y++)
            for (x = 0; x < LW; x++)
                fb[y * LW + x] = shade(fb[(y - 10) * LW + x], 7, 8);
    }
    for (ty = 0; ty < GRID_H; ty++)
        for (tx = 0; tx < GRID_W; tx++)
            if (grid_at(tx, ty) == 'T')
                draw_tree_canopy(tx * TILE, PLAY_Y + ty * TILE, tx, ty);
    if (rd->theme == TH_GIRASSOL) /* girassois altos por cima do chao */
        for (ty = 0; ty < GRID_H; ty++)
            for (tx = 0; tx < GRID_W; tx++)
                if (grid_at(tx, ty) == 'F') {
                    /* v14: um girassol menor por tile, sem tapar a cena */
                    int bx = tx * TILE, by = PLAY_Y + ty * TILE + 10;
                    if (((tx * 3 + ty * 5) & 1) == 0)
                        draw_sunflower(bx + 5, by, 10 + irnd(tx, ty, 75, 4), tx + ty);
                    else
                        ellipse(bx + 5, by - 3, 4, 2, C(92,150,84));
                }
    /* escuridao sobre o cenario (entidades ficam legiveis por cima) */
    if ((rd->puzzle == PZ_DARK_SWITCH || rd->puzzle == PZ_LANTERN_DARK) && !g.dark_lit)
        apply_darkness();
    draw_blocks();
    draw_mirror_beam();
    draw_pickups();
    draw_npc();
    /* inimigos ordenados por y (simples: duas passadas) */
    for (i = 0; i < MAX_ENEMIES; i++)
        if (g.enemies[i].alive && g.enemies[i].y < g.py) draw_enemy(&g.enemies[i]);
    draw_boss();
    draw_player();
    for (i = 0; i < MAX_ENEMIES; i++)
        if (g.enemies[i].alive && g.enemies[i].y >= g.py) draw_enemy(&g.enemies[i]);
    draw_projectiles();
    draw_particles();
    draw_girassol_marker();
    draw_wind();
    if (g.arena || rd->theme == TH_ARENA) draw_arena_decor();
    apply_twilight_grade();   /* v15: clima Crepusculo sempre */
    /* vinheta sutil nas bordas da sala */
    dim_rect(0, PLAY_Y, 2, PLAY_H, 1, 6);
    dim_rect(LW - 2, PLAY_Y, 2, PLAY_H, 1, 6);
    draw_hud();
}

/* ==================================================================== telas */
static const char *hint_confirm(void) { return g.lang ? "A: confirm" : "A: confirmar"; }
static const char *hint_continue(void) { return g.lang ? "A: continue" : "A: continuar"; }
static const char *hint_back(void) { return g.lang ? "B: back" : "B: voltar"; }
/* cursor espadinha apontando p/ direita */
static void draw_cursor(int x, int y) {
    int bob = ((g.frame / 8) & 1) ? 1 : 0;
    x += bob;
    /* triangulinho dourado discreto, sem cobrir o texto */
    px(x, y + 1, COL_GOLD); rect(x, y + 2, 2, 1, COL_GOLD_L);
    rect(x, y + 3, 4, 1, COL_GOLD_L); rect(x, y + 4, 2, 1, COL_GOLD);
    px(x, y + 5, COL_GOLD_D);
}
/* lista do menu do titulo conforme has_save (ordem definida pela logica) */
static int title_menu_items(int ids[8]) {
    int n = 0;
    if (g.has_save) { ids[n++] = TX_CONTINUE; ids[n++] = TX_NEW_GAME_PLUS; }
    ids[n++] = TX_NEW_GAME;
    if (flag_get(FL_GAME_BEATEN)) { ids[n++] = TX_TWILIGHT; ids[n++] = TX_ARENA; }
    ids[n++] = TX_OPTIONS;
    ids[n++] = TX_HOWTO;
    ids[n++] = TX_CREDITS;
    return n;
}
static void draw_title(void) {
    int ids[8], n = title_menu_items(ids), i;
    int panel_y, panel_h, menu_y;
    draw_dawn(64, 1);
    draw_tree_scene(30, 50);
    draw_tree_scene(116, 51);
    /* cristal flutuando com faiscas orbitando */
    {
        int bob = (int)(sin(g.title_t * 0.06) * 2.5);
        int cx = 52, cy = 44 + bob;
        for (i = 0; i < 8; i++) {
            double a = i * 0.785 + g.frame * 0.035;
            int sx = cx + (int)(cos(a) * 17), sy = cy + (int)(sin(a) * 12);
            if (((g.frame / 7) + i) % 2) {
                px(sx, sy, COL_WHITE);
                px(sx - 1, sy, COL_CYAN); px(sx + 1, sy, COL_CYAN);
            }
        }
        /* halo em dithering */
        { int hx, hy;
          for (hy = -11; hy <= 11; hy++) for (hx = -13; hx <= 13; hx++)
              if (hx*hx*121 + hy*hy*169 <= 169*121 && ((hx + hy) & 1) == 0)
                  px(cx + hx, cy + hy, mix(getpx(cx + hx, cy + hy), COL_CYAN, 1, 4));
        }
        draw_crystal(cx, cy, 2, COL_CYAN);
        shadow_ellipse(cx, 66, 8);
    }
    /* heroi olhando o amanhecer */
    shadow_ellipse(108, 57, 6);
    spr_hero_c(108, 49, HERO_SIDE_A, HERO_H, 0, COL_OUT_SOFT, 0);
    draw_shield(115, 52, g.shield_level > (g.shield_reinforced?1:0) ? g.shield_level : (g.shield_reinforced?1:0));
    draw_blade(112, 54, 0.9, g.sword_level > 0 ? 13 : 11, COL_GOLD_L);
    if ((g.frame / 40) % 3 == 0) px(112, 42, COL_GOLD_L); /* brilho na espada */
    /* logo grande dourado com contorno e brilho */
    text_outlined_c(80, 2, g.lang ? "THE LEGEND" : "A LENDA DA",
                    COL_GOLD, COL_SHADOW, 2);
    text_outlined_c(80, 18, g.lang ? "OF THE DAWN" : "ALVORADA",
                    COL_GOLD, COL_SHADOW, 2);
    /* realce superior das letras */
    {
        const char *logo2 = g.lang ? "OF THE DAWN" : "ALVORADA";
        int sx = 80 - render_text_w(logo2, 2) / 2;
        for (i = 0; i < render_text_w(logo2, 2); i += 3)
            if (getpx(sx + i, 20) == COL_GOLD) px(sx + i, 20, COL_GOLD_L);
    }
    /* estrelinhas ao lado do logo */
    if ((g.frame / 10) % 2) {
        px(16, 10, COL_WHITE); px(15, 10, COL_GOLD); px(17, 10, COL_GOLD);
        px(16, 9, COL_GOLD); px(16, 11, COL_GOLD);
        px(144, 26, COL_WHITE); px(143, 26, COL_GOLD); px(145, 26, COL_GOLD);
    }
    /* painel do menu */
    panel_h = (g.has_save ? 10 : 0) + n * (n > 6 ? 8 : n > 5 ? 9 : 10) + 7;
    panel_y = 108 - panel_h;
    panel(10, panel_y, 140, panel_h);
    menu_y = panel_y + 5;
    if (g.has_save) {
        /* resumo do save: checkpoint, coracoes, fragmentos */
        char buf[48];
        int sroom = g.resume_valid ? g.resume_room : g.checkpoint_room;
        const char *rname = (sroom >= 0 && sroom < ROOM_COUNT)
            ? (g.lang ? ROOMS[sroom].name_en
                      : ROOMS[sroom].name_pt) : "?";
        int wname = text_cond_w(rname);
        int total, sx;
        total = wname + 40;
        sx = 80 - total / 2;
        if (sx < 14) sx = 14;
        text_cond(sx, menu_y, rname, COL_CYAN);
        draw_heart(sx + wname + 3, menu_y, 2);
        snprintf(buf, sizeof buf, "%d", (g.hp_half + 1) / 2);
        text_cond(sx + wname + 12, menu_y, buf, COL_TEXT);
        draw_fragment_icon(sx + wname + 23, menu_y + 4, 1);
        snprintf(buf, sizeof buf, "%d/5", g.fragments);
        text_cond(sx + wname + 28, menu_y, buf, COL_TEXT);
        menu_y += 10;
        rect(18, menu_y - 2, 124, 1, COL_PANEL_E); px(80, menu_y - 3, COL_GOLD); px(79, menu_y - 2, COL_GOLD); px(81, menu_y - 2, COL_GOLD); px(80, menu_y - 1, COL_GOLD);
    }
    for (i = 0; i < n; i++) {
        int y = menu_y + i * (n > 6 ? 8 : n > 5 ? 9 : 10);
        const char *label = tr(ids[i]);
        int sel = (i == g.menu_sel);
        if (sel) {
            if (n <= 5) sel_band(16, y - 2, 128, 12);
            else sel_band(16, y - 1, 128, n > 6 ? 9 : 10);
            draw_cursor(18, y + 1);
        }
        if (render_text_w(label, 1) > 112) text_cond_c(80, y, label, sel ? COL_GOLD_L : COL_MENU);
        else text_c(80, y, label, sel ? COL_GOLD_L : COL_MENU, 1);
        if (ids[i] == TX_TWILIGHT) draw_power_icon(140, y + 4, 7, 1, 1);
        if (ids[i] == TX_ARENA) draw_power_icon(140, y + 4, 4, 1, 1);
    }
    if (g.twilight) { /* selo do modo ativo */
        panel(112, 36, 44, 13);
        draw_power_icon(120, 42, 7, 1, 1);
        text_cond(126, 38, tr(TX_TWILIGHT), C(255,180,120));
    }
    /* rodape de controles (v11) */
    {
        const char *l1 = g.lang ? "Y SWORD  A ITEM/TALK  B ROLL"
                                : "Y ESPADA  A ITEM/FALA  B ROLA";
        const char *l2 = g.lang ? "X SWAP  L ARROW  R SHIELD  MAP: SELECT"
                                : "X TROCA  L FLECHA  R ESCUDO  MAPA: SELECT";
        rect(0, 108, LW, 12, C(10,14,34));
        rect(0, 108, LW, 1, COL_GOLD_D);
        micro_text(80 - micro_len(l1) * 2, 109, l1, COL_TEXT, 40);
        micro_text(80 - micro_len(l2) * 2, 114, l2, COL_DIM, 40);
    }
}

static void draw_options(void) {
    int i;
    const char *labels[4];
    draw_dawn(70, 0);
    dim_rect(0, 0, LW, LH, 2, 5);
    text_outlined_c(80, 8, tr(TX_OPTIONS), COL_GOLD, COL_SHADOW, 2);
    panel(14, 32, 132, 66);
    labels[0] = tr(TX_MUSIC_VOL);
    labels[1] = tr(TX_SFX_VOL);
    labels[2] = tr(TX_LANGUAGE);
    labels[3] = tr(TX_BACK);
    for (i = 0; i < 4; i++) {
        int y = 40 + i * 14;
        int sel = (i == g.options_sel);
        if (sel) {
            sel_band(20, y - 2, 120, 12);
            draw_cursor(23, y);
        }
        render_text(36, y, labels[i], sel ? COL_GOLD_L : COL_MENU, 1);
        if (i < 2) {
            /* barrinhas 0..3 + rotulo */
            int vol = i == 0 ? g.music_vol : g.sfx_vol;
            int bx = 104, b;
            static const int VOL_TX[4] = { TX_OFF, TX_LOW, TX_MED, TX_HIGH };
            for (b = 0; b < 3; b++) {
                int bh = 3 + b * 3;
                rect(bx + b * 7, y + 8 - bh, 5, bh,
                     b < vol ? C(0,228,54) : COL_PANEL2);
                frame_rect(bx + b * 7, y + 8 - bh, 5, bh, C(10,13,36));
            }
            if (vol == 0) render_text(bx, y, tr(VOL_TX[0]), C(255,92,122), 1);
            if (sel) {
                render_text(bx - 10, y, "<", COL_GOLD_L, 1);
                render_text(bx + 23, y, ">", COL_GOLD_L, 1);
            }
        } else if (i == 2) {
            const char *lng = g.lang ? "English" : "Português";
            int lx = 140 - render_text_w(lng, 1);
            render_text(lx, y, lng, COL_CYAN, 1);
            if (sel) {
                render_text(lx - 10, y, "<", COL_GOLD_L, 1);
                render_text(141, y, ">", COL_GOLD_L, 1);
            }
        }
    }
    {
        char buf[64];
        const char *ctl = g.lang ? "Y SWORD A ITEM B ROLL X SWAP"
                                 : "Y ESPADA A ITEM B ROLA X TROCA";
        const char *sh = g.lang ? "SHIELD: FRONT + R/L SIDES"
                                : "ESCUDO: FRENTE + R/L LADOS";
        snprintf(buf, sizeof buf, "%s   %s", hint_confirm(), hint_back());
        text_c_shadow(80, 100, buf, COL_TEXT, 1);
        rect(0, 108, LW, 12, C(10,14,34));
        rect(0, 108, LW, 1, COL_GOLD_D);
        micro_text(80 - micro_len(ctl) * 2, 109, ctl, COL_DIM, 40);
        micro_text(80 - micro_len(sh) * 2, 114, sh, COL_DIM, 40);
    }
}

/* cena do cristal (historia: partido; final: inteiro) */
static void draw_crystal_scene(int broken, int page) {
    int i, cx = 80, cy = 34;
    int bob = (int)(sin(g.frame * 0.07) * 2);
    /* raios de luz */
    for (i = 0; i < 12; i++) {
        double a = i * 0.524 + g.frame * 0.006;
        int x1 = cx + (int)(cos(a) * 20), y1 = cy + bob + (int)(sin(a) * 15);
        int x2 = cx + (int)(cos(a) * 34), y2 = cy + bob + (int)(sin(a) * 26);
        line(x1, y1, x2, y2, mix(getpx(x2, y2), COL_GOLD_L, 1, 3));
    }
    { int hx, hy;
      for (hy = -15; hy <= 15; hy++) for (hx = -18; hx <= 18; hx++)
          if (hx*hx*225 + hy*hy*324 <= 324*225 && ((hx + hy) & 1) == 0)
              px(cx + hx, cy + bob + hy,
                 mix(getpx(cx + hx, cy + bob + hy), COL_CYAN, 1, 4));
    }
    if (!broken) {
        draw_crystal(cx, cy + bob, 3, COL_CYAN);
    } else {
        /* nucleo rachado + fragmentos se afastando conforme a pagina */
        int spread = 6 + page * 7;
        draw_crystal(cx, cy + bob, 2, shade(COL_CYAN, 3, 4));
        line(cx - 4, cy - 6 + bob, cx + 1, cy + bob, COL_SHADOW);
        line(cx + 1, cy + bob, cx - 2, cy + 6 + bob, COL_SHADOW);
        for (i = 0; i < 5; i++) {
            double a = i * 1.257 - 1.57 + page * 0.15;
            int fx = cx + (int)(cos(a) * (16 + spread));
            int fy = cy + bob + (int)(sin(a) * (12 + spread * 3 / 4));
            draw_crystal(fx, fy, 1, COL_CYAN);
            if (((g.frame / 8) + i) % 2) px(fx + 4, fy - 3, COL_WHITE);
        }
    }
    for (i = 0; i < 14; i++) {
        int sx = irnd(i, page, 101, LW), sy = irnd(i, page + 5, 103, 58);
        if (((g.frame / 14) + i) % 3) px(sx, sy, COL_WHITE);
    }
}
static void draw_story(void) {
    int page = g.story_page;
    const char *txt;
    if (page < 0) page = 0;
        if (page > 5) page = 5;
    txt = page >= 4 ? tr(TX_ACT3_1 + page - 4) : tr(TX_STORY_1 + page);
    /* noite profunda */
    {
        int y;
        for (y = 0; y < LH; y++)
            rect(0, y, LW, 1, mix(C(12,16,44), C(38,34,78), y, LH));
    }
    draw_crystal_scene(page >= 1, page);
    /* silhueta da pradaria */
    rect(0, 66, LW, 4, C(30,36,66));
    draw_tree_scene(18, 56);
    draw_tree_scene(128, 57);
    panel(8, 70, 144, 44);
    text_wrap(15, 75, 130, txt, COL_TEXT, 1, 10, 3);
    /* pontinhos de pagina */
    {
        int i;
        int np = page >= 4 ? 2 : 4, pp = page >= 4 ? page - 4 : page;
        for (i = 0; i < np; i++)
            disc(80 - np * 3 + i * 7, 109, 1, i == pp ? COL_GOLD : C(90,96,130));
    }
    if ((g.frame / 24) % 2 == 0)
        render_text(152 - render_text_w(hint_continue(), 1), 105,
                    hint_continue(), COL_GOLD_L, 1);
}

static void draw_dialog(void) {
    const DialogDef *d;
    const char *speaker, *line_txt;
    draw_play();
    if (g.dialog_id < 0 || g.dialog_id >= DLG_COUNT) return;
    d = dialog_get(g.dialog_id);
    if (!d) return;
    speaker = g.lang ? d->speaker_en : d->speaker_pt;
    if (g.dialog_line < 0 || g.dialog_line > 5) return;
    line_txt = g.lang ? d->lines_en[g.dialog_line] : d->lines_pt[g.dialog_line];
    if (!line_txt) line_txt = "";
    panel(4, 82, 152, 33);
    /* retrato miniatura conforme o dialogo */
    {
        int px0 = 16, py0 = 98, has_portrait = 1;
        if (g.dialog_id == DLG_LINA || g.dialog_id == DLG_LINA_ACT3) draw_npc_sprite(px0, py0, NPC_LINA);
        else if (g.dialog_id == DLG_TOMAS || g.dialog_id == DLG_TOMAS_ACT3) draw_npc_sprite(px0, py0, NPC_TOMAS);
        else if (g.dialog_id == DLG_MARINA || g.dialog_id == DLG_MARINA_ACT3) draw_npc_sprite(px0, py0, NPC_MARINA);
        else if (g.dialog_id == DLG_BIA) draw_npc_sprite(px0, py0, NPC_BIA);
        else if (g.dialog_id == DLG_RUI) draw_npc_sprite(px0, py0, NPC_RUI);
        else if (g.dialog_id == DLG_SORA) draw_npc_sprite(px0, py0, NPC_SORA);
        else if (g.dialog_id == DLG_OTTO) draw_npc_sprite(px0, py0, NPC_OTTO);
        else if (g.dialog_id >= DLG_ALDAN_PRE && g.dialog_id <= DLG_ESPELHO_POS) {
            draw_power_icon(px0, py0 - 2, (g.dialog_id - DLG_ALDAN_PRE) / 2, 2, 1);
        } else if (g.dialog_id >= DLG_ONDINA_PRE && g.dialog_id <= DLG_ECLIPSE_POS) {
            draw_power_icon(px0, py0 - 2, 5 + (g.dialog_id - DLG_ONDINA_PRE) / 2, 2, 1);
        } else has_portrait = 0;
        if (speaker && speaker[0]) {
            int tw = render_text_w(speaker, 1) + 10;
            rect(9, 76, tw - 2, 10, COL_NAVY);
            rect(8, 77, tw, 8, COL_NAVY);
            frame_rect(8, 76, tw, 10, COL_PANEL_E);
            render_text(13, 77, speaker, COL_GOLD, 1);
        }
        {   /* v15: efeito digitando — mostra so os caracteres ja
             * revelados (corte seguro em UTF-8) */
            char shown[192];
            int bytes = 0, chars = 0;
            while (line_txt[bytes] && chars < g.dialog_chars &&
                   bytes < (int)sizeof shown - 4) {
                if (((unsigned char)line_txt[bytes] & 0xC0) != 0x80)
                    chars++;
                bytes++;
            }
            /* nao corta no meio de um caractere acentuado */
            while (line_txt[bytes] &&
                   ((unsigned char)line_txt[bytes] & 0xC0) == 0x80 &&
                   bytes < (int)sizeof shown - 1)
                bytes++;
            memcpy(shown, line_txt, bytes);
            shown[bytes] = 0;
            text_wrap(has_portrait ? 30 : 12, 86, has_portrait ? 120 : 138,
                      shown, COL_TEXT, 1, 9, 3);
        }
    }
    /* v15: qualquer botao avanca — dica neutra piscando */
    if ((g.frame / 12) % 2 == 0)
        render_text(152 - render_text_w(">>", 1), 106, ">>", COL_GOLD_L, 1);
}

static int g_shop_price_sel;
static void draw_shop(void) {
    int i;
    char buf[48];
    draw_play();
    dim_rect(0, 0, LW, LH, 2, 5);
    panel(6, 8, 148, 106);
    text_cond_c(84, 12, g.shop_npc == NPC_BIA ? (g.lang ? "Bia's forge" : "Forja da Bia") :
        g.shop_npc == NPC_OTTO ? (g.lang ? "Otto's wares" : "Mercadorias do Otto") :
        g.shop_npc == NPC_RUI ? (g.lang ? "Rui the fisher" : "Rui pescador") :
        g.shop_npc == NPC_MARINA ? tr(TX_SHOP_TITLE)
        : (g.lang ? "Tomas' shop" : "Loja do Tomas"), COL_GOLD);
    draw_npc_sprite(24, 30, g.shop_npc >= NPC_LINA && g.shop_npc <= NPC_OTTO ? g.shop_npc : NPC_TOMAS);
    /* rupias */
    draw_rupee(128, 16, C(64,200,96), C(36,140,64));
    snprintf(buf, sizeof buf, "%d", g.rupees);
    render_text(134, 12, buf, COL_TEXT, 1);
    {
        /* listas por vendedor: rotulo, preco, icone(-2 coracao,-3 escudo,-1 sair) */
        /* espelho exato das listas da logica (shop_sel, ultimo=TX_LEAVE) */
        static const int TXS[5][8] = {
            { TX_HEAL, TX_ARROWS, TX_BOMBS_ITEM, TX_POTION_ITEM, TX_SHIELD_ITEM, TX_LEAVE, -1, -1 },
            { TX_HEAL, TX_ARROWS, TX_BOMBS_ITEM, TX_POTION_ITEM, TX_POTION_BIG, TX_FIRE_ARROWS, TX_ICE_ARROWS, TX_LEAVE },
            { TX_SWORD_LONG, TX_SHIELD_STEEL, TX_HEAL, TX_LEAVE, -1, -1, -1, -1 },
            { TX_RUPEE_BAG, TX_SHIELD_MIRROR, TX_TEMP_HEART, TX_BAIT, TX_POTION_BIG, TX_FIRE_ARROWS, TX_ICE_ARROWS, TX_LEAVE },
            { TX_BAIT, -100, TX_LEAVE, -1, -1, -1, -1, -1 }, /* Rui: trocar isca / pescar */
        };
        static const int PRS[5][8] = {
            { 8, 10, 12, 25, 50, 0, 0, 0 },
            { 8, 10, 12, 25, 40, 30, 30, 0 },
            { 300, 180, 8, 0, 0, 0, 0, 0 },
            { 150, 250, 20, 10, 40, 30, 30, 0 },
            { 0, 10, 0, 0, 0, 0, 0, 0 },
        };
        static const int ICS[5][8] = {
            { -2, ITEM_BOW, ITEM_BOMB, ITEM_POTION, -3, -1, -1, -1 },
            { -2, ITEM_BOW, ITEM_BOMB, ITEM_POTION, ITEM_POTION, ITEM_BOW, ITEM_BOW, -1 },
            { -4, -3, -2, -1, -1, -1, -1, -1 },
            { -6, -5, -8, -7, ITEM_POTION, ITEM_BOW, ITEM_BOW, -1 },
            { -7, -7, -1, -1, -1, -1, -1, -1 },
        };
        int kind = g.shop_npc == NPC_MARINA ? 1 : g.shop_npc == NPC_BIA ? 2 :
                   g.shop_npc == NPC_OTTO ? 3 : g.shop_npc == NPC_RUI ? 4 : 0;
        int nrows = kind == 0 ? 6 : kind == 1 ? 8 : kind == 2 ? 4 : kind == 3 ? 8 : 3;
        for (i = 0; i < nrows; i++) {
            int y = (nrows > 6 ? 38 : 42) + i * (nrows > 6 ? 8 : 9);
            int sel = (i == g.shop_sel);
            int price = PRS[kind][i];
            int owned = -1;
            const char *label = TXS[kind][i] == -100
                ? (g.lang ? "Fish" : "Pescar") :
                (kind == 4 && i == 0) ? (g.lang ? "Trade bait: 50" : "Trocar isca: 50")
                : tr(TXS[kind][i]);
            if (kind == 3 && i == 0 && g.rupee_bag >= 1) price = 400;
            if (sel) {
                sel_band(12, y - 1, 136, 10);
                draw_cursor(14, y);
            }
            if (ICS[kind][i] == -2) draw_heart(30, y, 2);
            else if (ICS[kind][i] == -3) draw_shield(34, y + 3, 1);
            else if (ICS[kind][i] == -5) draw_shield(34, y + 3, 2);
            else if (ICS[kind][i] == -4) draw_blade(28, y + 6, -0.7, 13, COL_GOLD_L);
            else if (ICS[kind][i] == -6) draw_rupee(34, y + 3, COL_GOLD, COL_GOLD_D);
            else if (ICS[kind][i] == -7) { ellipse(34, y + 3, 5, 3, C(41,173,255)); px(32, y + 2, COL_WHITE); }
            else if (ICS[kind][i] == -8) { draw_heart(30, y, 2); ring(34, y + 3, 6, COL_CYAN); }
            else if (ICS[kind][i] >= 0) {
                draw_item_icon(34, y + 3, ICS[kind][i], 1);
                if (TXS[kind][i] == TX_FIRE_ARROWS) px(39, y - 1, C(255,120,40));
                if (TXS[kind][i] == TX_ICE_ARROWS) px(39, y - 1, COL_CYAN);
                if (TXS[kind][i] == TX_POTION_BIG) px(34, y - 2, COL_GOLD_L);
            } else draw_cursor(30, y);
            {
                char short_label[40]; const char *colon = strchr(label, ':');
                snprintf(short_label, sizeof short_label, "%.*s",
                         colon ? (int)(colon - label) : 39, label);
                if (text_cond_w(short_label) > 76) text_cond(44, y, short_label, sel ? COL_WHITE : COL_MENU);
                else render_text(44, y, short_label, sel ? COL_WHITE : COL_MENU, 1);
            }
            if (TXS[kind][i] == TX_ARROWS) owned = g.arrows;
            else if (TXS[kind][i] == TX_BOMBS_ITEM) owned = g.bombs;
            else if (TXS[kind][i] == TX_POTION_ITEM) owned = g.potions;
            else if (TXS[kind][i] == TX_POTION_BIG) owned = g.potions_big;
            if (owned >= 0 && text_cond_w(label) <= 52) {
                snprintf(buf, sizeof buf, "x%d", owned);
                render_text(124 - render_text_w(buf, 1), y, buf, COL_DIM, 1);
            }
            if ((TXS[kind][i] == TX_SHIELD_ITEM && (g.shield_reinforced || g.shield_level >= 1)) ||
                (TXS[kind][i] == TX_SWORD_LONG && g.sword_level >= 1) ||
                (TXS[kind][i] == TX_SHIELD_MIRROR && g.shield_level >= 2) ||
                (TXS[kind][i] == TX_RUPEE_BAG && g.rupee_bag >= 2) ||
                (TXS[kind][i] == TX_FIRE_ARROWS && g.fire_arrows) ||
                (TXS[kind][i] == TX_ICE_ARROWS && g.ice_arrows)) {
                text_cond(124 - text_cond_w(tr(TX_FULL)), y, tr(TX_FULL), COL_DIM);
            } else if (price > 0) {
                snprintf(buf, sizeof buf, "%d", price);
                draw_rupee(146 - text_cond_w(buf), y + 3, C(0,228,54), C(30,143,70));
                text_cond(150 - text_cond_w(buf), y, buf,
                          g.rupees >= price ? COL_GOLD_L : C(255,92,122));
            }
        }
        /* guarda p/ aviso abaixo */
        g_shop_price_sel = (g.shop_sel >= 0 && g.shop_sel < nrows) ? PRS[kind][g.shop_sel] : 0;
        if (kind == 3 && g.shop_sel == 0 && g.rupee_bag >= 1) g_shop_price_sel = 400;
    }
    /* aviso se nao tiver rupias p/ o selecionado */
    if (g_shop_price_sel > 0 && g.rupees < g_shop_price_sel)
        text_c(80, 104, tr(TX_NO_RUPEES), C(255,92,122), 1);
    else {
        snprintf(buf, sizeof buf, "%s   %s", hint_confirm(), hint_back());
        text_c(80, 104, buf, COL_DIM, 1);
    }
}

/* ------------------------------------------------ v16: mapa metroidvania */
static int map_boss_defeated(int room) {
    switch (ROOMS[room].boss) {
    case BOSS_ALDAN: return flag_get(FL_BOSS_ALDAN);
    case BOSS_GOLEM: return flag_get(FL_BOSS_GOLEM);
    case BOSS_ELIO: return flag_get(FL_BOSS_ELIO);
    case BOSS_NAIARA: return flag_get(FL_BOSS_NAIARA);
    case BOSS_ESPELHO: return flag_get(FL_BOSS_ESPELHO);
    case BOSS_ONDINA: return flag_get(FL_BOSS_ONDINA);
    case BOSS_VERME: return flag_get(FL_BOSS_VERME);
    case BOSS_ECLIPSE: return flag_get(FL_BOSS_ECLIPSE);
    case BOSS_CORUJA: return flag_get(FL_BOSS_CORUJA);
    case BOSS_GUARDIAO: return flag_get(FL_BOSS_GUARDIAO);
    case BOSS_PRISMA: return flag_get(FL_BOSS_PRISMA);
    case BOSS_CORACAO: return flag_get(FL_BOSS_CORACAO);
    default: return 0;
    }
}
static int map_is_shop(int npc) {
    return npc == NPC_TOMAS || npc == NPC_MARINA || npc == NPC_BIA ||
           npc == NPC_RUI || npc == NPC_OTTO;
}
static const char *map_npc_name(int npc) {
    switch (npc) {
    case NPC_LINA: return "Lina";
    case NPC_TOMAS: return "Tomas";
    case NPC_MARINA: return "Marina";
    case NPC_BIA: return "Bia";
    case NPC_RUI: return "Rui";
    case NPC_OTTO: return "Otto";
    case NPC_SORA: return "Sora";
    default: return "";
    }
}
static int map_important_chest(int room) {
    const RoomDef *r = &ROOMS[room];
    if (r->chest_reward == RW_NONE || r->chest_flag < 0) return 0;
    if (flag_get(r->chest_flag)) return 0;      /* ja aberto: some */
    switch (r->chest_reward) {
    case RW_HEART_CONTAINER: case RW_SECRET_HEART: case RW_BOOMERANG:
    case RW_BOW: case RW_BOMBS: case RW_HOOK: case RW_CAPE:
    case RW_HAMMER: case RW_LANTERN: case RW_ICE_BOOTS:
    case RW_INVIS_CAPE: case RW_SECRET_BLADE: case RW_SWORD_LONG:
    case RW_CRYSTAL_MANTLE: case RW_CRYSTAL_BOOTS:
    case RW_SHIELD_STEEL: case RW_RUPEE_BAG:
        return 1;
    default: return 0;
    }
}
static void map_icon_boss(int cx, int cy, int defeated) {
    unsigned int c = defeated ? COL_GOLD : C(235,64,64);
    px(cx, cy - 2, c); px(cx - 1, cy - 1, c); px(cx + 1, cy - 1, c);
    px(cx - 2, cy, c); px(cx + 2, cy, c);
    px(cx - 1, cy + 1, c); px(cx + 1, cy + 1, c); px(cx, cy + 2, c);
    px(cx, cy, defeated ? COL_GOLD_L : C(255,170,170));
}
static void map_icon_shop(int cx, int cy) {
    rect(cx - 3, cy - 2, 7, 2, C(235,120,60));
    px(cx - 3, cy, C(255,240,200)); px(cx - 1, cy, C(255,240,200));
    px(cx + 1, cy, C(255,240,200)); px(cx + 3, cy, C(255,240,200));
    rect(cx - 2, cy + 1, 1, 2, C(150,100,60));
    rect(cx + 2, cy + 1, 1, 2, C(150,100,60));
}
static void map_icon_npc(int cx, int cy) {
    disc(cx, cy - 1, 2, C(240,200,160));
    rect(cx - 2, cy + 1, 5, 2, C(80,160,220));
}
static void map_icon_chest(int cx, int cy) {
    rect(cx - 3, cy - 2, 7, 5, C(150,100,50));
    rect(cx - 3, cy - 2, 7, 2, C(190,135,70));
    px(cx, cy, COL_GOLD_L); px(cx, cy + 1, COL_GOLD);
}
static void draw_map(void) {
    int i, j, camx, camy;
    char buf[64];
    static const unsigned int THEME_COL[] = {
        C(70,120,70), C(90,150,80), C(50,110,60), C(60,120,160),
        C(90,80,120), C(120,110,100), C(150,130,90), C(70,140,170),
        C(170,220,240), C(130,115,95), C(90,70,140), C(80,130,170),
        C(210,180,110), C(80,70,130), C(160,90,90), C(200,180,70),
        C(90,140,200)
    };
    draw_play();
    dim_rect(0, 0, LW, LH, 1, 4);
    panel(3, 2, 154, 116);
    text_outlined_c(24, 5, tr(TX_MAP), COL_GOLD, COL_SHADOW, 1);
    /* legenda de pontos de interesse */
    map_icon_boss(56, 9, 1);
    micro_text(61, 6, g.lang ? "BOSS" : "CHEFE", COL_DIM, 12);
    map_icon_shop(94, 9);
    micro_text(99, 6, g.lang ? "SHOP" : "LOJA", COL_DIM, 12);
    map_icon_chest(124, 9);
    micro_text(129, 6, g.lang ? "CHEST" : "BAU", COL_DIM, 12);
    camx = g.map_cx - 8; if (camx < 0) camx = 0; if (camx > 14) camx = 14;
    camy = g.map_cy - 3; if (camy < 0) camy = 0; if (camy > 1) camy = 1;
    /* fundo pontilhado do desconhecido */
    for (j = 0; j < 7; j++)
        for (i = 0; i < 16; i++)
            px(12 + i * 9, 22 + j * 9, C(40,44,72));
    /* conexoes (embaixo das celulas); segredo nao descoberto: nenhuma */
    for (i = 0; i < ROOM_COUNT; i++) {
        const RoomDef *r = &ROOMS[i];
        const ExitDef *ex[4];
        int si = game_map_room_shown(i), k;
        if (!si) continue;
        ex[0] = &r->exit_n; ex[1] = &r->exit_e;
        ex[2] = &r->exit_s; ex[3] = &r->exit_w;
        for (k = 0; k < 4; k++) {
            int to = ex[k]->to, sj, x1, y1, x2, y2;
            if (to < 0 || to >= ROOM_COUNT) continue;
            sj = game_map_room_shown(to);
            if (!sj) continue;
            if (ex[k]->lock == 4 && !flag_get(ex[k]->flag)) continue;
            x1 = 12 + (MAP_X[i] - camx) * 9; y1 = 22 + (MAP_Y[i] - camy) * 9;
            x2 = 12 + (MAP_X[to] - camx) * 9; y2 = 22 + (MAP_Y[to] - camy) * 9;
            line(x1, y1, x2, y2,
                 (si == 2 && sj == 2) ? C(150,124,64) : C(80,76,96));
        }
    }
    /* celulas */
    for (i = 0; i < ROOM_COUNT; i++) {
        int shown = game_map_room_shown(i), cx, cy;
        const RoomDef *r = &ROOMS[i];
        if (!shown) continue;
        cx = 12 + (MAP_X[i] - camx) * 9;
        cy = 22 + (MAP_Y[i] - camy) * 9;
        if (cx < 8 || cx > 152 || cy < 18 || cy > 82) continue;
        if (shown == 1) {           /* silhueta adjacente */
            rect(cx - 4, cy - 4, 9, 9, C(24,26,44));
            frame_rect(cx - 4, cy - 4, 9, 9, C(70,74,104));
            text_c(cx, cy - 3, "?", C(140,148,190), 1);
            continue;
        }
        {
            unsigned int tc = r->theme >= 0 &&
                r->theme < (int)(sizeof THEME_COL / sizeof THEME_COL[0])
                ? THEME_COL[r->theme] : C(100,100,120);
            rect(cx - 4, cy - 4, 9, 9, shade(tc, 3, 4));
            frame_rect(cx - 4, cy - 4, 9, 9, tc);
        }
        if (r->checkpoint) {        /* bandeirinha no canto */
            rect(cx - 4, cy - 4, 1, 4, COL_WHITE);
            px(cx - 3, cy - 4, COL_GOLD); px(cx - 2, cy - 4, COL_GOLD);
            px(cx - 3, cy - 3, COL_GOLD);
        }
        if (r->boss != BOSS_NONE)
            map_icon_boss(cx, cy, map_boss_defeated(i));
        else if (map_is_shop(r->npc))
            map_icon_shop(cx, cy);
        else if (r->npc != NPC_NONE)
            map_icon_npc(cx, cy);
        else if (map_important_chest(i))
            map_icon_chest(cx, cy);
        if (map_important_chest(i) &&
            (r->boss != BOSS_NONE || r->npc != NPC_NONE))
            rect(cx + 2, cy + 2, 2, 2, COL_GOLD_L);
        if (i == g.room) {          /* Sofia esta aqui */
            if ((g.frame / 12) & 1)
                frame_rect(cx - 5, cy - 5, 11, 11, COL_GOLD_L);
            else
                frame_rect(cx - 5, cy - 5, 11, 11, COL_GOLD);
            rect(cx - 2, cy - 4, 5, 2, C(120,80,45));   /* chapeu */
            disc(cx, cy - 1, 2, C(240,200,160));        /* rostinho */
            px(cx - 1, cy - 1, C(40,30,20)); px(cx + 1, cy - 1, C(40,30,20));
        }
    }
    /* cursor */
    {
        int cx = 12 + (g.map_cx - camx) * 9;
        int cy = 22 + (g.map_cy - camy) * 9;
        unsigned int c = ((g.frame / 10) & 1) ? COL_WHITE : COL_GOLD_L;
        line(cx - 6, cy - 6, cx - 3, cy - 6, c);
        line(cx - 6, cy - 6, cx - 6, cy - 3, c);
        line(cx + 6, cy - 6, cx + 3, cy - 6, c);
        line(cx + 6, cy - 6, cx + 6, cy - 3, c);
        line(cx - 6, cy + 6, cx - 3, cy + 6, c);
        line(cx - 6, cy + 6, cx - 6, cy + 3, c);
        line(cx + 6, cy + 6, cx + 3, cy + 6, c);
        line(cx + 6, cy + 6, cx + 6, cy + 3, c);
    }
    /* rodape: nome do local sob o cursor + ponto de interesse */
    {
        int sel = -1, shown = 0;
        const char *poi = "";
        for (i = 0; i < ROOM_COUNT; i++)
            if (MAP_X[i] == g.map_cx && MAP_Y[i] == g.map_cy &&
                game_map_room_shown(i)) { sel = i; shown = game_map_room_shown(i); break; }
        rect(8, 84, 144, 1, COL_PANEL_E);
        if (sel >= 0 && shown == 2) {
            const RoomDef *r = &ROOMS[sel];
            text_fit_c(80, 87, g.lang ? r->name_en : r->name_pt,
                       sel == g.room ? COL_GOLD_L : COL_CYAN, 144);
            if (r->boss != BOSS_NONE)
                poi = map_boss_defeated(sel)
                    ? (g.lang ? "Boss defeated" : "Chefe derrotado")
                    : (g.lang ? "Boss" : "Chefe");
            else if (map_is_shop(r->npc)) {
                snprintf(buf, sizeof buf, "%s: %s%s",
                         g.lang ? "Shop" : "Loja", map_npc_name(r->npc),
                         sel == R_VILA ? " + Lina" : "");
                poi = buf;
            } else if (r->npc != NPC_NONE) {
                snprintf(buf, sizeof buf, "NPC: %s", map_npc_name(r->npc));
                poi = buf;
            } else if (map_important_chest(sel))
                poi = g.lang ? "Important chest" : "Bau importante";
            else if (r->checkpoint)
                poi = "Checkpoint";
            if (r->checkpoint && poi != buf && r->boss == BOSS_NONE &&
                r->npc == NPC_NONE && !map_important_chest(sel))
                poi = "Checkpoint";
            text_c(80, 97, poi, COL_TEXT, 1);
        } else if (sel >= 0) {
            text_c(80, 87, "???", C(140,148,190), 1);
            text_c(80, 97, g.lang ? "Not explored yet"
                                  : "Ainda nao explorado", COL_DIM, 1);
        } else {
            text_fit_c(80, 87, game_objective(), COL_TEXT, 144);
        }
        {
            const char *h = g.lang ? "ARROWS: LOOK  A: SOFIA  B: BACK"
                                   : "SETAS: OLHAR  A: SOFIA  B: VOLTAR";
            micro_text(80 - micro_len(h) * 2, 109, h, COL_DIM, 40);
        }
    }
}
static void draw_pause(void) {
    int i;
    char buf[48];
    static const int PAUSE_TX[4] = { TX_RESUME, TX_MAP, -1, TX_MAIN_MENU };
    draw_play();
    dim_rect(0, 0, LW, LH, 2, 5);
    panel(14, 2, 132, 116);
    text_outlined_c(80, 6, tr(TX_PAUSED), COL_GOLD, COL_SHADOW, 1);
    /* equipamentos: icone aceso; pontinho dourado = melhoria ja pega,
     * pontinho escuro = melhoria ainda nao conseguida */
    draw_blade(21, 12, -0.8, 8, g.sword_level ? COL_GOLD_L : COL_CYAN);
    px(25, 16, g.sword_level ? COL_GOLD_L : C(52,56,76));
    draw_shield(34, 10, g.shield_level > (g.shield_reinforced ? 1 : 0)
                ? g.shield_level : (g.shield_reinforced ? 1 : 0));
    px(32, 16, g.shield_level >= 1 || g.shield_reinforced
       ? COL_GOLD_L : C(52,56,76));
    px(36, 16, g.shield_level >= 2 ? COL_GOLD_L : C(52,56,76));
    draw_rupee(45, 10, C(0,228,54), C(30,143,70));
    px(43, 16, g.rupee_bag >= 1 ? COL_GOLD_L : C(52,56,76));
    px(47, 16, g.rupee_bag >= 2 ? COL_GOLD_L : C(52,56,76));
    for (i = 0; i < 4; i++) {
        int y = 19 + i * 9;
        int sel = (i == g.pause_sel);
        const char *label = i == 2
            ? tr(g.music_vol > 0 ? TX_MUSIC_ON : TX_MUSIC_OFF)
            : tr(PAUSE_TX[i]);
        if (sel) {
            sel_band(20, y - 1, 120, 9);
            draw_cursor(22, y);
        }
        text_c(80, y, label, sel ? COL_GOLD_L : COL_MENU, 1);
    }
    /* objetivo atual (v16: aponta a ala pendente fora dela) */
    {
        const char *obj = game_objective();
        const char *rname = g.lang ? ROOMS[g.room].name_en : ROOMS[g.room].name_pt;
        rect(24, 56, 112, 1, COL_PANEL_E); px(80, 55, COL_GOLD); px(79, 56, COL_GOLD); px(81, 56, COL_GOLD); px(80, 57, COL_GOLD);
        text_fit_c(80, 59, rname, COL_CYAN, 116);
        if (render_text_w(obj, 1) <= 116) text_c(80, 69, obj, COL_TEXT, 1);
        else if (text_cond_w(obj) <= 116) text_cond_c(80, 69, obj, COL_TEXT);
        else text_wrap(24, 67, 112, obj, COL_TEXT, 1, 8, 2);
    }
    /* poderes (12): obtido aceso/colorido, nao obtido silhueta */
    for (i = 0; i < 12; i++) {
        int got = (g.powers & (1 << i)) != 0 ||
                  (i == 8 && flag_get(FL_POWER_VENTO_CALMO)) ||
                  (i == 9 && flag_get(FL_POWER_LUZ_ALVORADA)) ||
                  (i == 10 && flag_get(FL_POWER_PASSO_CRISTAL)) ||
                  (i == 11 && flag_get(FL_POWER_AURORA_ETERNA));
        rect(26 + i * 9, 80, 9, 12, got ? COL_PANEL2 : C(14,16,30));
        frame_rect(26 + i * 9, 80, 9, 12,
                   got ? COL_PANEL_E : C(52,56,76));
        draw_power_icon(30 + i * 9, 86, i, 1, got);
        if (got) px(28 + i * 9, 82, COL_GOLD_L);
    }
    /* itens em grade compacta: aceso (obtido) x apagado (nao obtido);
     * largura da celula se ajusta ao ITEM_COUNT (10 com a capa) */
    {
        int slot;
        int cell = 108 / ITEM_COUNT;         /* 12 c/ 9 itens, 10 c/ 10 */
        for (slot = 0; slot < ITEM_COUNT; slot++) {
            int sx = 26 + slot * cell, sy = 100;
            int got = g.has_item[slot] != 0;
            int lit = got;
            (void)sy;
            if (slot == ITEM_INVIS_CAPE && got && g.invis_cd > 0 &&
                g.invis_t <= 0)
                lit = (g.frame / 6) & 1;     /* recarga piscando */
            rect(sx - 1, 93, cell, 12, got ? COL_PANEL2 : C(14,16,30));
            frame_rect(sx - 1, 93, cell, 12,
                       slot == ITEM_INVIS_CAPE && g.invis_t > 0 ? COL_INVIS :
                       got && slot == g.selected ? COL_GOLD :
                       got ? C(150,124,64) : C(52,56,76));
            draw_item_icon_lit(sx + cell / 2 - 1, 98, slot, 1, lit, 1);
            if (got && (slot == ITEM_BOW || slot == ITEM_BOMB || slot == ITEM_POTION)) {
                int cnt = slot == ITEM_BOW ? g.arrows : slot == ITEM_BOMB ? g.bombs : g.potions + g.potions_big;
                snprintf(buf, sizeof buf, "%d", cnt);
                text_cond(sx + cell - 1 - text_cond_w(buf), 94, buf, COL_GOLD_L);
            }
        }
        draw_fragment_icon(118, 10, g.fragments > 0);
        snprintf(buf, sizeof buf, "%d/5", g.fragments);
        text_cond(124, 6, buf, COL_CYAN);
        if (g.twilight || g.arena) {
            char tb[24];
            if (g.arena) snprintf(tb, sizeof tb, "%d/12", g.arena_boss_idx + 1);
            else { int sec = g.timer_frames / 60; snprintf(tb, sizeof tb, "%d:%02d", sec/60, sec%60); }
            draw_power_icon(64, 10, g.arena ? 4 : 7, 1, 1);
            text_cond(70, 6, tb, C(255,180,120));
        }
    }
    /* controles v11 + escudo v12 no rodape do pause */
    {
        const char *c1 = g.lang ? "Y SWORD A ITEM B ROLL X SWAP"
                                : "Y ESPADA A ITEM B ROLA X TROCA";
        const char *c2 = g.lang ? "L ARROW  R SHIELD  SELECT MAP"
                                : "L FLECHA  R ESCUDO  SELECT MAPA";
        rect(16, 106, 128, 11, C(10,14,34));
        micro_text(80 - micro_len(c1) * 2, 107, c1, COL_TEXT, 40);
        micro_text(80 - micro_len(c2) * 2, 112, c2, COL_DIM, 40);
    }
    (void)buf;
}

/* Apresentacao de recompensa (bau ou atributo).
 * Contrato c/ a logica: MODE_REWARD + g.reward_power em 0..7 = atributo;
 * 100+RW_* = conteudo de bau. Fallbacks: ROOMS[g.room].chest_reward e
 * g.message_id (TX_*) mapeado abaixo. */
static int reward_chest_rw(void) {
    int rw;
    if (g.reward_power >= 100) return g.reward_power - 100; /* contrato logica */
    rw = (g.room >= 0 && g.room < ROOM_COUNT) ? ROOMS[g.room].chest_reward : RW_NONE;
    if (rw != RW_NONE) return rw;
    switch (g.message_id) {
    case TX_KEY_GOT: return RW_KEY;
    case TX_HEART_GOT: return RW_HEART_CONTAINER;
    case TX_FRAGMENT: return RW_FRAGMENT;
    case TX_HOOK: return RW_HOOK;
    case TX_CAPE: return RW_CAPE;
    case TX_HAMMER: return RW_HAMMER;
    case TX_LANTERN: return RW_LANTERN;
    case TX_ICE_BOOTS: return RW_ICE_BOOTS;
    case TX_INVIS_CAPE: return RW_INVIS_CAPE;
    case TX_SWORD_LONG: return RW_SWORD_LONG;
    case TX_SHIELD_STEEL: return RW_SHIELD_STEEL;
    case TX_RUPEE_BAG: return RW_RUPEE_BAG;
    case TX_POTION_BIG: return RW_POTION_BIG;
    default: return RW_RUPEES30;
    }
}
static void draw_reward_big_icon(int cx, int cy, int rw) {
    switch (rw) {
    case RW_KEY: draw_key_icon(cx, cy); ring(cx, cy, 12, COL_GOLD_D); break;
    case RW_RUPEES30: case RW_SECRET_TREASURE:
        draw_rupee(cx - 12, cy + 4, C(0,228,54), C(30,143,70));
        draw_rupee(cx + 12, cy + 4, C(41,173,255), C(29,78,158));
        draw_rupee(cx, cy - 6, COL_GOLD, COL_GOLD_D);
        draw_crystal(cx, cy + 10, 1, COL_CYAN); break;
    case RW_HEART_CONTAINER: case RW_SECRET_HEART:
        draw_heart(cx - 8, cy - 7, 2); draw_heart(cx - 4, cy - 3, 2);
        ring(cx, cy, 13, C(255,119,168)); break;
    case RW_FRAGMENT: draw_crystal(cx, cy, 3, COL_CYAN); break;
    case RW_BOOMERANG: draw_item_icon(cx, cy, ITEM_BOOMERANG, 2); break;
    case RW_BOW: case RW_ARROWS: draw_item_icon(cx, cy, ITEM_BOW, 2); break;
    case RW_BOMBS: draw_item_icon(cx, cy, ITEM_BOMB, 2); break;
    case RW_POTION: draw_item_icon(cx, cy, ITEM_POTION, 2); break;
    case RW_POTION_BIG: draw_item_icon(cx, cy, ITEM_POTION, 2);
        px(cx, cy - 14, COL_GOLD_L); ring(cx, cy, 14, COL_GOLD_D); break;
    case RW_HOOK: draw_item_icon(cx, cy, ITEM_HOOK, 2); break;
    case RW_CAPE: draw_item_icon(cx, cy, ITEM_CAPE, 2); break;
    case RW_HAMMER: draw_item_icon(cx, cy, ITEM_HAMMER, 2); break;
    case RW_LANTERN: draw_item_icon(cx, cy, ITEM_LANTERN, 2); break;
    case RW_ICE_BOOTS: draw_item_icon(cx, cy, ITEM_ICE_BOOTS, 2); break;
    case RW_INVIS_CAPE: draw_item_icon(cx, cy, ITEM_INVIS_CAPE, 2);
        ring(cx, cy, 14, COL_INVIS); break;
    case RW_SWORD_LONG: case RW_SECRET_BLADE:
        draw_blade(cx - 8, cy + 10, -0.9, 26, COL_CYAN); break;
    case RW_SHIELD_STEEL: draw_shield(cx, cy, 1); break;
    case RW_CRYSTAL_MANTLE: draw_shield(cx, cy, 2); break;
    case RW_CRYSTAL_BOOTS: draw_item_icon(cx, cy, ITEM_ICE_BOOTS, 1); break;
    case RW_RUPEE_BAG:
        ellipse(cx, cy + 2, 11, 13, C(201,147,10));
        ellipse(cx - 4, cy - 2, 5, 7, COL_GOLD);
        draw_rupee(cx, cy + 4, C(0,228,54), C(30,143,70)); break;
    default: draw_crystal(cx, cy, 2, COL_GOLD); break;
    }
}
static void reward_texts(int rw, const char **name, const char **desc) {
    int en = g.lang;
    switch (rw) {
    case RW_KEY: *name = en?"Small Key":"Chave Pequena";
        *desc = en?"Opens one locked door.":"Abre uma porta trancada."; break;
    case RW_RUPEES30: *name = en?"30 Rupees":"30 Rupias";
        *desc = en?"Shiny! Spend them in shops.":"Brilhantes! Gaste nas lojas."; break;
    case RW_HEART_CONTAINER: *name = en?"Heart Container":"Recipiente de Coração";
        *desc = en?"Your life grows by one heart!":"Sua vida cresce um coração!"; break;
    case RW_BOOMERANG: *name = en?"Boomerang":"Bumerangue";
        *desc = en?"Stuns enemies and fetches items.":"Atordoa inimigos e busca itens."; break;
    case RW_BOW: *name = en?"Bow":"Arco";
        *desc = en?"Shoot arrows at far targets.":"Atire flechas em alvos distantes."; break;
    case RW_BOMBS: *name = en?"Bombs":"Bombas";
        *desc = en?"Blow up cracked walls!":"Exploda paredes rachadas!"; break;
    case RW_POTION: *name = en?"Potion":"Poção";
        *desc = en?"Restores your hearts.":"Restaura seus corações."; break;
    case RW_ARROWS: *name = en?"Arrows":"Flechas";
        *desc = en?"Ammunition for your bow.":"Munição para o seu arco."; break;
    case RW_FRAGMENT: *name = en?"Dawn Fragment":"Fragmento da Aurora";
        *desc = en?"A shard of the Dawn Crystal!":"Um pedaço do Cristal da Aurora!"; break;
    case RW_SECRET_BLADE: *name = en?"Secret Blade":"Lâmina Secreta";
        *desc = en?"A glowing blade of legend.":"Uma lâmina brilhante de lenda."; break;
    case RW_SECRET_HEART: *name = en?"Secret Heart":"Coração Secreto";
        *desc = en?"Hidden life, just for you.":"Vida escondida, só para você."; break;
    case RW_SECRET_TREASURE: *name = en?"Secret Treasure":"Tesouro Secreto";
        *desc = en?"A fortune hidden away!":"Uma fortuna escondida!"; break;
    case RW_HOOK: *name = en?"Chain Hook":"Gancho de Corrente";
        *desc = en?"Pull yourself to posts and foes.":"Puxe-se até postes e inimigos."; break;
    case RW_CAPE: *name = en?"Wind Cape":"Capa do Vento";
        *desc = en?"Dash with a gust of wind!":"Avance com uma rajada de vento!"; break;
    case RW_HAMMER: *name = en?"Stone Hammer":"Martelo de Pedra";
        *desc = en?"Smash stakes and cracked stone.":"Esmague estacas e pedra rachada."; break;
    case RW_LANTERN: *name = en?"Dawn Lantern":"Lanterna da Aurora";
        *desc = en?"Lights the darkest places.":"Ilumina os lugares mais escuros."; break;
    case RW_ICE_BOOTS: *name = en?"Ice Boots":"Botas de Gelo";
        *desc = en?"Walk on ice without slipping.":"Ande no gelo sem escorregar."; break;
    case RW_INVIS_CAPE: *name = en?"Invisibility Cape":"Capa da Invisibilidade";
        *desc = en?"Vanish from enemies' sight!":"Some da vista dos inimigos!"; break;
    case RW_SWORD_LONG: *name = en?"Long Sword":"Espada Longa";
        *desc = en?"A longer, stronger blade.":"Uma lâmina maior e mais forte."; break;
    case RW_SHIELD_STEEL: *name = en?"Steel Shield":"Escudo de Aço";
        *desc = en?"Guarding negates light hits.":"Defendendo, anula golpe leve."; break;
    case RW_RUPEE_BAG: *name = en?"Rupee Bag":"Bolsa de Rupias";
        *desc = en?"Carry many more rupees.":"Carregue muito mais rupias."; break;
    case RW_POTION_BIG: *name = en?"Big Potion":"Poção Grande";
        *desc = en?"A big potion: full restore!":"Poção grande: restaura tudo!"; break;
    case RW_CRYSTAL_MANTLE: *name = en?"Crystal Mantle":"Manto de Cristal";
        *desc = en?"Heavy hits hurt less.":"Golpe pesado fere menos."; break;
    case RW_CRYSTAL_BOOTS: *name = en?"Crystal Boots":"Botas de Cristal";
        *desc = en?"Roll farther and faster!":"Role mais longe e rápido!"; break;
    default: *name = tr(TX_GOT_ITEM); *desc = ""; break;
    }
}

/* Bau: faixinha discreta sobre o jogo (icone pequeno + nome), sem
 * tela gigante. Fecha confirmando ou sozinha apos ~3,5s (logic.c).
 * A celebracao de atributo de chefe continua em draw_reward(). */
static void draw_chest_small_icon(int cx, int cy, int rw) {
    switch (rw) {
    case RW_KEY: draw_key_icon(cx, cy); break;
    case RW_RUPEES30: case RW_SECRET_TREASURE:
        draw_rupee(cx, cy, COL_GOLD, COL_GOLD_D); break;
    case RW_HEART_CONTAINER: case RW_SECRET_HEART:
        draw_heart(cx - 4, cy - 3, 2); break;
    case RW_FRAGMENT: draw_fragment_icon(cx, cy, 1); break;
    case RW_BOOMERANG: draw_item_icon(cx, cy, ITEM_BOOMERANG, 1); break;
    case RW_BOW: case RW_ARROWS: draw_item_icon(cx, cy, ITEM_BOW, 1); break;
    case RW_BOMBS: draw_item_icon(cx, cy, ITEM_BOMB, 1); break;
    case RW_POTION: case RW_POTION_BIG:
        draw_item_icon(cx, cy, ITEM_POTION, 1); break;
    case RW_HOOK: draw_item_icon(cx, cy, ITEM_HOOK, 1); break;
    case RW_CAPE: draw_item_icon(cx, cy, ITEM_CAPE, 1); break;
    case RW_HAMMER: draw_item_icon(cx, cy, ITEM_HAMMER, 1); break;
    case RW_LANTERN: draw_item_icon(cx, cy, ITEM_LANTERN, 1); break;
    case RW_ICE_BOOTS: draw_item_icon(cx, cy, ITEM_ICE_BOOTS, 1); break;
    case RW_INVIS_CAPE: draw_item_icon(cx, cy, ITEM_INVIS_CAPE, 1); break;
    case RW_SWORD_LONG: case RW_SECRET_BLADE:
        draw_blade(cx - 4, cy + 5, -0.9, 11, COL_CYAN); break;
    case RW_SHIELD_STEEL: draw_shield(cx, cy, 1); break;
    case RW_CRYSTAL_MANTLE: draw_shield(cx, cy, 2); break;
    case RW_CRYSTAL_BOOTS: draw_item_icon(cx, cy, ITEM_ICE_BOOTS, 1); break;
    case RW_RUPEE_BAG:
        ellipse(cx, cy + 1, 5, 6, C(201,147,10));
        draw_rupee(cx, cy + 2, C(0,228,54), C(30,143,70)); break;
    default: draw_fragment_icon(cx, cy, 1); break;
    }
}
/* faixinha de item estilo web (draw_chest_reward): caixa marinho
 * moldura dourada embaixo, icone a esquerda balancando, duas linhas
 * "Voce pegou:" dourado / nome branco. slide entra de baixo,
 * fade apaga no fim (dim), sparkle no comeco. */
static void draw_item_banner(int rw, const char *name, int slide,
                             int fade, int sparkle) {
    const char *pre = tr(TX_GOT_ITEM); /* "Você pegou:" / "You got:" */
    int adv = 6, w, x, y = 94 + slide, bob;
    int tw_pre = render_text_w(pre, 1), tw_name = render_text_w(name, 1);
    if (tw_name > 126) { adv = 5; tw_name = text_cond_w(name); }
    if (tw_name > 126) { adv = 4; tw_name = micro_len(name) * 4 - 1; }
    w = (tw_pre > tw_name ? tw_pre : tw_name) + 26;
    if (w < 72) w = 72;
    if (w > 154) w = 154;
    x = 80 - w / 2;
    banner_panel(x, y, w, 19);
    bob = (int[]){0, -1, -1, 0}[(g.frame / 7) % 4];
    if (rw == -2) { /* isca: peixinho */
        ellipse(x + 9, y + 9 + bob, 5, 3, C(41,173,255));
        px(x + 7, y + 8 + bob, COL_WHITE);
        px(x + 14, y + 7 + bob, C(41,173,255));
        px(x + 14, y + 11 + bob, C(41,173,255));
    } else if (rw == -3 || rw == -4) { /* flechas fogo/gelo */
        draw_item_icon(x + 9, y + 9 + bob, ITEM_BOW, 1);
        px(x + 14, y + 4 + bob, rw == -3 ? C(255,120,40) : COL_CYAN);
        px(x + 15, y + 5 + bob, rw == -3 ? COL_GOLD_L : COL_WHITE);
    } else draw_chest_small_icon(x + 9, y + 9 + bob, rw);
    if (sparkle) {
        px(x + 15, y + 3, COL_GOLD_L); px(x + 14, y + 3, COL_GOLD);
        px(x + 16, y + 3, COL_GOLD); px(x + 15, y + 2, COL_GOLD);
        px(x + 15, y + 4, COL_GOLD);
    }
    render_text(x + 18, y + 2, pre, COL_GOLD, 1);
    if (adv == 6) render_text(x + 18, y + 10, name, COL_WHITE, 1);
    else text_adv_draw(x + 18, y + 10, name, COL_WHITE, 1, adv);
    if (fade > 0) dim_rect(x, y, w, 19, fade > 12 ? 12 : fade, 18);
}
static void draw_chest_banner(void) {
    int rw = reward_chest_rw();
    const char *name, *desc;
    int slide = g.mode_t < 7 ? (7 - g.mode_t) / 2 : 0; /* entra (web) */
    int fade = g.mode_t > 192 ? (g.mode_t - 192) * 2 / 3 : 0; /* sai */
    reward_texts(rw, &name, &desc);
    draw_item_banner(rw, name, slide, fade, g.mode_t < 24);
}

/* celebracao de atributo estilo web: jogo escurecido atras, painel
 * marinho moldura dourada/losangos, titulo dourado, icone com halo,
 * nome amarelo, descricao branca, "A >" piscando */
static void draw_reward(void) {
    int power = g.reward_power, i, rw = RW_NONE;
    const char *name, *desc, *title;
    if (power >= 0 && power <= 11) {
        title = g.lang ? "New attribute!" : "Novo atributo!";
        if (power < 5) { name = tr(TX_POWER_GIRO + power * 2);
                         desc = tr(TX_POWER_GIRO_D + power * 2); }
        else if (power < 8) { name = tr(TX_POWER_MARES + (power - 5) * 2);
               desc = tr(TX_POWER_MARES_D + (power - 5) * 2); }
        else if (power < 10) { name = tr(TX_POWER_VENTO_CALMO + (power - 8) * 2);
               desc = tr(TX_POWER_VENTO_CALMO_D + (power - 8) * 2); }
        else { name = tr(TX_POWER_PASSO_CRISTAL + (power - 10) * 2);
               desc = tr(TX_POWER_PASSO_CRISTAL_D + (power - 10) * 2); }
    } else {
        rw = reward_chest_rw();
        reward_texts(rw, &name, &desc);
        title = tr(TX_GOT_ITEM);
    }
    draw_play();
    dim_rect(0, 0, LW, LH, 3, 5);            /* veu rgba(5,8,24,.55) */
    panel(20, 18, 120, 88);
    for (i = 0; i < 10; i++)                 /* estrelinhas douradas */
        px(26 + irnd(i * 7, power, 131, 108), 23 + irnd(i, power * 3, 137, 78),
           C(90,80,40));
    text_c(80, 24, title, COL_GOLD, 1);
    {
        int bob = (int[]){0, -1, -1, 0}[(g.frame / 7) % 4];
        int hx, hy;
        for (hy = -13; hy <= 13; hy++)       /* halo dourado */
            for (hx = -15; hx <= 15; hx++)
                if (hx * hx * 169 + hy * hy * 225 <= 225 * 169 &&
                    ((hx + hy) & 1) == 0)
                    px(80 + hx, 46 + bob + hy,
                       mix(getpx(80 + hx, 46 + bob + hy), COL_GOLD, 1, 4));
        if (power >= 0 && power <= 9) draw_power_icon(80, 46 + bob, power, 3, 1);
        else draw_reward_big_icon(80, 46 + bob, rw);
        if ((g.frame / 8) % 2) {             /* faisca no icone */
            px(92, 36 + bob, COL_WHITE); px(91, 36 + bob, COL_GOLD_L);
            px(93, 36 + bob, COL_GOLD_L); px(92, 35 + bob, COL_GOLD_L);
        }
    }
    {
        char short_name[48]; const char *colon = strchr(name, ':');
        snprintf(short_name, sizeof short_name, "%.*s",
                 colon ? (int)(colon - name) : 47, name);
        text_fit_c(80, 62, short_name, COL_GOLD_L, 108);
    }
    /* descricao centralizada (linhas da web), ciano se for "como usa" */
    {
        char dbuf[96]; char *nl;
        snprintf(dbuf, sizeof dbuf, "%s", desc);
        nl = strchr(dbuf, '\n');
        if (nl) {
            *nl = 0;
            text_fit_c(80, 73, dbuf, COL_WHITE, 108);
            text_fit_c(80, 81, nl + 1, COL_WHITE, 108);
        } else text_fit_c(80, 75, dbuf, COL_WHITE, 108);
    }
    if (g.mode_t > 18 && (g.frame / 12) % 2 == 0)
        text_c(80, 96, "A >", COL_DIM, 1);
}

static void draw_gameover(void) {
    int i, sel = g.menu_sel;
    rect(0, 0, LW, LH, C(10,8,20));
    /* vinheta vermelha */
    for (i = 0; i < 14; i++) {
        dim_rect(i, i, LW - 2 * i, 1, 1, 8);
        dim_rect(i, LH - 1 - i, LW - 2 * i, 1, 1, 8);
    }
    rect(0, 0, LW, 3, C(60,14,22)); rect(0, LH - 3, LW, 3, C(60,14,22));
    for (i = 0; i < 24; i++) {
        int sx = irnd(i, 17, 121, LW), sy = irnd(i, 19, 127, 60);
        if (((g.frame / 20) + i) % 3) px(sx, sy, C(120,110,150));
    }
    text_outlined_c(80, 16, tr(TX_GAME_OVER), COL_RED, COL_BLACK, 2);
    /* heroi caido */
    ellipse(80, 68, 18, 4, C(30,26,48));
    { /* heroi deitado: sprite rotacionado 90 graus */
        int r, c;
        pal_hero_skin = 1;
        for (r = 0; r < HERO_H; r++) for (c = 0; c < HERO_W; c++) {
            char ch = HERO_DOWN_A[r][c];
            if (ch == '.') continue;
            px(62 + r, 68 - c, shade(pal(ch), 3, 5));
        }
        pal_hero_skin = 0;
        px(68, 58, COL_RED); px(70, 58, COL_RED); px(69, 59, COL_RED);
        px(68, 60, COL_RED); px(70, 60, COL_RED);
    }
    draw_shield(94, 62, g.shield_reinforced);
    draw_blade(58, 66, 2.8, 11, 0);            /* espada caida */
    /* opcoes: tentar de novo / menu principal */
    {
        static const int GO_TX[2] = { TX_RETRY, TX_MAIN_MENU };
        if (sel < 0) sel = 0;
        if (sel > 1) sel = 1;
        panel(22, 76, 116, 30);
        for (i = 0; i < 2; i++) {
            int y = 82 + i * 11;
            if (i == sel) {
                sel_band(28, y - 2, 104, 11);
                draw_cursor(31, y);
            }
            text_c(84, y, tr(GO_TX[i]), i == sel ? COL_GOLD_L : COL_MENU, 1);
        }
    }
}

static void draw_ending(void) {
    int page = g.story_page;
    char buf[64];
    int secs, mm, ss;
    if (page < 0) page = 0;
        if (page > 5) page = 5;
    draw_dawn(62, 0);
    draw_tree_scene(30, 52);
    draw_tree_scene(116, 53);
    /* heroi erguendo o cristal restaurado */
    draw_crystal_scene(0, 0);
    shadow_ellipse(80, 66, 6);
    spr_hero_c(80, 57, HERO_DOWN_A, HERO_H, 0, COL_OUT_SOFT, 0);
    /* final feliz: sorriso (v6) */
    rect(80, 57, 2, 1, COL_HERO_SKIN_L);
    px(79, 56, C(74,46,26)); px(80, 57, C(74,46,26));
    px(81, 57, C(74,46,26)); px(82, 56, C(74,46,26));
    px(73, 51, COL_HERO_SKIN); px(87, 51, COL_HERO_SKIN);
    text_outlined_c(80, 2, tr(TX_ENDING_TITLE), COL_GOLD, COL_SHADOW, 1);
    panel(8, 70, 144, 36);
    text_wrap(15, 74, 130, page >= 3 ? tr(TX_END3_1 + page - 3) : tr(TX_END_1 + page),
              COL_TEXT, 1, 10, 2);
    /* estatisticas */
    secs = g.play_frames / 60;
    mm = secs / 60; ss = secs % 60;
    snprintf(buf, sizeof buf, "%s %d:%02d  %s %d  %s %d",
             tr(TX_TIME), mm, ss, tr(TX_KILLS), g.kills,
             tr(TX_DEATHS), g.deaths);
    micro_text(80 - micro_len(buf) * 2, 97, buf, COL_GOLD_L, 39);
    if ((g.frame / 24) % 2 == 0)
        text_c_shadow(80, 110, hint_continue(), COL_TEXT, 1);
}

static void draw_credits(void) {
    int i, t = g.credits_t > 0 ? g.credits_t : g.mode_t;
    int scroll = (t / 2) % 220;
    static const char *const LINES_PT[] = {
        "A LENDA DA ALVORADA", "", "Uma aventura de Sofia,", "guardia do Cristal da Aurora",
        "", "Dona Lina - Tomas - Marina", "Bia - Rui - Sora - Otto", "",
        "Aldan - Golem - Elio", "Naiara - Cavaleiro-Espelho",
        "Ondina - Verme de Vidro", "Rainha do Eclipse", "",
        "Feito com carinho", "para jogar no V90", "", "Obrigado por jogar!", 0
    };
    static const char *const LINES_EN[] = {
        "THE LEGEND OF THE DAWN", "", "An adventure of Sofia,", "guardian of the Dawn Crystal",
        "", "Lina - Tomas - Marina", "Bia - Rui - Sora - Otto", "",
        "Aldan - Golem - Elio", "Naiara - Mirror Knight",
        "Ondina - Glass Worm", "Eclipse Queen", "",
        "Made with love", "to play on the V90", "", "Thanks for playing!", 0
    };
    const char *const *lines = g.lang ? LINES_EN : LINES_PT;
    draw_dawn(64, 0);
    dim_rect(0, 0, LW, LH, 1, 3);
    text_outlined_c(80, 6, tr(TX_CREDITS), COL_GOLD, COL_SHADOW, 1);
    for (i = 0; lines[i]; i++) {
        int y = 118 - scroll + i * 11;
        if (y < 18 || y > 104) continue;
        if (i == 0) text_outlined_c(80, y, lines[i], COL_GOLD_L, COL_SHADOW, 1);
        else text_fit_c(80, y, lines[i], COL_TEXT, 150);
    }
    /* desfile: heroi + NPCs embaixo */
    draw_npc_sprite(24, 106, NPC_LINA);
    draw_npc_sprite(48, 106, NPC_BIA);
    spr_hero_c(80, 106, HERO_DOWN_A, HERO_H, 0, COL_OUT_SOFT, 0);
    rect(80, 106, 2, 1, COL_HERO_SKIN_L); /* desfile: sorriso (v6) */
    px(79, 105, C(74,46,26)); px(80, 106, C(74,46,26));
    px(81, 106, C(74,46,26)); px(82, 105, C(74,46,26));
    draw_npc_sprite(112, 106, NPC_SORA);
    draw_npc_sprite(136, 106, NPC_OTTO);
    if ((g.frame / 24) % 2 == 0) text_cond_c(80, 2, hint_back(), COL_DIM);
}
/* Creditos do menu principal (v12): 5 paginas, A avanca, B volta */
/* v16: Como jogar — botoes do V90, 2 paginas PT/EN alinhadas */
static void draw_howto(void) {
    static const char *const ROWS_PT[2][6][2] = {
        { { "DIRECIONAL", "ANDAR / NAVEGAR" },
          { "Y", "ESPADA (SEGURAR: GIRO)" },
          { "A", "ITEM / FALAR / CONFIRMAR" },
          { "B", "ROLAR / VOLTAR" },
          { "X", "TROCAR ITEM EQUIPADO" },
          { "L", "TROCAR TIPO DE FLECHA" } },
        { { "R (SEGURAR)", "ESCUDO / DEFESA ATIVA" },
          { "SELECT", "ABRIR O MAPA" },
          { "START", "PAUSE / OBJETIVO" },
          { "SEL+START", "SALVAR E SAIR" },
          { "NO MAPA", "SETAS OLHAM, A = SOFIA" },
          { "DIALOGO", "QUALQUER BOTAO AVANCA" } }
    };
    static const char *const ROWS_EN[2][6][2] = {
        { { "D-PAD", "MOVE / NAVIGATE" },
          { "Y", "SWORD (HOLD: SPIN)" },
          { "A", "ITEM / TALK / CONFIRM" },
          { "B", "ROLL / BACK" },
          { "X", "SWAP EQUIPPED ITEM" },
          { "L", "SWAP ARROW TYPE" } },
        { { "R (HOLD)", "SHIELD / ACTIVE GUARD" },
          { "SELECT", "OPEN THE MAP" },
          { "START", "PAUSE / OBJECTIVE" },
          { "SEL+START", "SAVE AND QUIT" },
          { "ON THE MAP", "ARROWS LOOK, A = SOFIA" },
          { "DIALOGUE", "ANY BUTTON ADVANCES" } }
    };
    int page = g.credits_page < 0 ? 0 : g.credits_page > 1 ? 1
               : g.credits_page;
    int i;
    char buf[16];
    draw_dawn(70, 0);
    dim_rect(0, 0, LW, LH, 2, 5);
    text_outlined_c(80, 6, tr(TX_HOWTO), COL_GOLD, COL_SHADOW, 1);
    panel(8, 18, 144, 84);
    for (i = 0; i < 6; i++) {
        int y = 24 + i * 13;
        const char *btn = g.lang ? ROWS_EN[page][i][0]
                                 : ROWS_PT[page][i][0];
        const char *act = g.lang ? ROWS_EN[page][i][1]
                                 : ROWS_PT[page][i][1];
        if (i & 1) rect(12, y - 2, 136, 12, C(16,20,44));
        micro_text(16, y + 2, btn, COL_GOLD_L, 14);
        micro_text(62, y + 2, act, COL_TEXT, 24);
    }
    snprintf(buf, sizeof buf, "%d/2", page + 1);
    text_c(80, 104, buf, COL_DIM, 1);
    {
        const char *h = g.lang ? "A: NEXT   B: BACK"
                               : "A: PROXIMA   B: VOLTAR";
        micro_text(80 - micro_len(h) * 2, 112, h, COL_DIM, 40);
    }
}
static void draw_credits_menu(void) {
    int page = g.credits_page, i;
    const char *head;
    static const char *const BODY_PT[5][5] = {
        { "Robson Vieira", "Nascimento, fã de", "Zelda. Nasceu de um",
          "jogo que o próprio", "Robson criou." },
        { "Virou aventura na web", "e ganhou vida no", "Powkiddy V90, com",
          "botões físicos.", "" },
        { "Cada versão nasceu dos", "testes e ideias dele:",
          "Sofia de chapéu do avô,", "chefes, Ato 3 e", "Modo Crepúsculo." },
        { "Desenvolvimento e", "pixel art: Muse,", "parceiro de criação.",
          "", "" },
        { "Menção honrosa:", "Gemini, que criou a", "primeira versão",
          "desta aventura.", "Obrigado por jogar!" },
    };
    static const char *const BODY_EN[5][5] = {
        { "Robson Vieira", "Nascimento, a Zelda", "fan. It was born from",
          "a game Robson", "created himself." },
        { "It became a web", "adventure, then came", "to life on the",
          "Powkiddy V90, with", "real buttons." },
        { "Every version grew", "from his tests and",
          "ideas: Sofia in her", "grandfather's hat,", "bosses, Act 3, Twilight." },
        { "Development and", "pixel art: Muse,", "his creation partner.",
          "", "" },
        { "Honorable mention:", "Gemini, who created", "the first version",
          "of this adventure.", "Thank you for playing!" },
    };
    const char *const *body;
    if (page < 0) page = 0;
    if (page > 4) page = 4;
    body = g.lang ? BODY_EN[page] : BODY_PT[page];
    head = g.lang ? (page == 0 ? "Created by" :
                     page >= 3 ? "Partnership" : "The journey")
                  : (page == 0 ? "Criado por" :
                     page >= 3 ? "Parceria" : "A jornada");
    draw_dawn(64, 0);
    dim_rect(0, 0, LW, LH, 1, 3);
    text_outlined_c(80, 6, tr(TX_CREDITS), COL_GOLD, COL_SHADOW, 1);
    panel(10, 18, 140, 82);
    text_outlined_c(80, 24, g.lang ? "THE LEGEND OF THE DAWN"
                                   : "A LENDA DA ALVORADA",
                    COL_GOLD_L, COL_SHADOW, 1);
    text_c(80, 35, head, COL_CYAN, 1);
    for (i = 0; i < 5; i++)
        if (body[i][0]) text_cond_c(80, 43 + i * 7, body[i], COL_TEXT);
    for (i = 0; i < 5; i++)
        disc(64 + i * 8, 82, 2, i == page ? COL_GOLD_L : C(70,76,104));
    {
        const char *hint = g.lang
            ? (page >= 4 ? "B: back" : "A: next   B: back")
            : (page >= 4 ? "B: voltar" : "A: próxima   B: voltar");
        text_cond_c(80, 87, hint, COL_DIM);
    }
    /* desfile embaixo do painel */
    draw_npc_sprite(24, 109, NPC_LINA);
    draw_npc_sprite(48, 109, NPC_BIA);
    shadow_ellipse(80, 115, 6);
    spr_hero_c(80, 109, HERO_DOWN_A, HERO_H, 0, COL_OUT_SOFT, 0);
    draw_npc_sprite(112, 109, NPC_SORA);
    draw_npc_sprite(136, 109, NPC_OTTO);
}
/* message_id de item pego -> icone RW_* da faixinha (-1 = aviso
 * comum, -2 isca, -3/-4 flechas de fogo/gelo) */
static int message_item_rw(int tx) {
    switch (tx) {
    case TX_KEY_GOT: return RW_KEY;
    case TX_HEART_GOT: case TX_TEMP_HEART: return RW_HEART_CONTAINER;
    case TX_FRAGMENT: return RW_FRAGMENT;
    case TX_SECRET_GOT: return RW_SECRET_TREASURE;
    case TX_GOT_ITEM: return RW_RUPEES30;
    case TX_HOOK: return RW_HOOK;
    case TX_CAPE: return RW_CAPE;
    case TX_HAMMER: return RW_HAMMER;
    case TX_LANTERN: return RW_LANTERN;
    case TX_ICE_BOOTS: return RW_ICE_BOOTS;
    case TX_INVIS_CAPE: return RW_INVIS_CAPE;
    case TX_SWORD_LONG: return RW_SWORD_LONG;
    case TX_SHIELD_STEEL: case TX_SHIELD_MIRROR: case TX_SHIELD_ITEM:
        return RW_SHIELD_STEEL;
    case TX_RUPEE_BAG: return RW_RUPEE_BAG;
    case TX_POTION_BIG: case TX_POTION_ITEM: return RW_POTION_BIG;
    case TX_ARROWS: return RW_ARROWS;
    case TX_BOMBS_ITEM: return RW_BOMBS;
    case TX_BAIT: return -2;
    case TX_FIRE_ARROWS: return -3;
    case TX_ICE_ARROWS: return -4;
    default: return -1;
    }
}
/* idade visual de uma faixinha (p/ slide-in): detecta reinicio do
 * contador; so visual, nao mexe na logica */
static int banner_age(int slot, int id, int t) {
    static int seen_id[2] = {-99, -99}, seen_t[2] = {0, 0}, start[2] = {0, 0};
    if (id != seen_id[slot] || t > seen_t[slot]) {
        seen_id[slot] = id; start[slot] = g.frame;
    }
    seen_t[slot] = t;
    return g.frame - start[slot];
}
static void draw_message_banner(void) {
    const char *msg;
    int rw, age, slide, fade;
    if (g.message_t <= 0 && g.mode != MODE_MESSAGE) return;
    if (g.message_id < 0 || g.message_id >= TX_COUNT) return;
    msg = tr(g.message_id);
    if (!msg || !msg[0]) return;
    age = banner_age(0, g.message_id, g.message_t);
    slide = age < 7 ? (7 - age) / 2 : 0;
    fade = (g.message_t > 0 && g.message_t < 18) ? (18 - g.message_t) * 2 / 3 : 0;
    rw = message_item_rw(g.message_id);
    if (rw != -1 && g.mode != MODE_DIALOG) {
        /* item pego no chao/loja: faixinha web de duas linhas,
         * nome = parte antes do ":" do texto (ex. "Chave") */
        char name[48]; const char *colon = strchr(msg, ':');
        if (g.message_id == TX_GOT_ITEM)
            snprintf(name, sizeof name, "%s", g.lang ? "Rupees" : "Rupias");
        else
            snprintf(name, sizeof name, "%.*s",
                     colon ? (int)(colon - msg) : 47, msg);
        draw_item_banner(rw, name, slide, fade, age < 24);
        return;
    }
    /* aviso comum (portas, salvo...): faixinha de uma linha embaixo;
     * no dialogo fica em cima p/ nao cobrir a caixa de fala */
    {
        int w = render_text_w(msg, 1) + 18, x, y;
        int adv = 6;
        if (w > 154) { adv = 5; w = text_cond_w(msg) + 18; }
        if (w > 154) w = 154;
        x = 80 - w / 2;
        y = g.mode == MODE_DIALOG ? PLAY_Y + 3 : 100 + slide;
        banner_panel(x, y, w, 13);
        px(x + 6, y + 5, COL_GOLD); px(x + 5, y + 6, COL_GOLD);
        px(x + 7, y + 6, COL_GOLD); px(x + 6, y + 7, COL_GOLD);
        if (adv == 6) text_c(80 + 4, y + 3, msg, COL_WHITE, 1);
        else text_cond_c(80 + 4, y + 3, msg, COL_WHITE);
        if (fade > 0) dim_rect(x, y, w, 13, fade > 12 ? 12 : fade, 18);
    }
}
/* toast contextual (g.toast/g.toast_t, contrato v13): faixinha
 * discreta embaixo, caixa marinho moldura dourada, texto branco
 * centralizado com losanguinho dourado; entra deslizando, some
 * com toast_t; sobe se a faixinha de item estiver na tela */
static void draw_toast(void) {
    int age, slide, fade, w, x, y, adv = 6;
    char line1[64], line2[64];
    if (g.toast_t <= 0 || !g.toast[0]) return;
    if (g.mode != MODE_PLAY && g.mode != MODE_MESSAGE) return;
    age = banner_age(1, 1000 + (int)(unsigned char)g.toast[0], g.toast_t);
    slide = age < 7 ? (7 - age) / 2 : 0;
    fade = g.toast_t < 18 ? (18 - g.toast_t) * 2 / 3 : 0;
    snprintf(line1, sizeof line1, "%s", g.toast);
    line2[0] = 0;
    if (render_text_w(line1, 1) > 132) { /* longo: quebra em 2 linhas */
        int n = (int)strlen(line1), cut = n / 2;
        while (cut > 0 && line1[cut] != ' ') cut--;
        if (cut > 4) {
            snprintf(line2, sizeof line2, "%s", line1 + cut + 1);
            line1[cut] = 0;
        }
    }
    w = render_text_w(line1, 1);
    if (render_text_w(line2, 1) > w) w = render_text_w(line2, 1);
    if (w > 138) { adv = 5; w = text_cond_w(line1);
                   if (text_cond_w(line2) > w) w = text_cond_w(line2); }
    w += 20;
    if (w < 56) w = 56;
    if (w > 154) w = 154;
    x = 80 - w / 2;
    y = (line2[0] ? 94 : 100) + slide;
    if (g.message_t > 0) y -= 22; /* nao cobre a faixinha de item */
    banner_panel(x, y, w, line2[0] ? 19 : 13);
    px(x + 6, y + (line2[0] ? 8 : 5), COL_GOLD);
    px(x + 5, y + (line2[0] ? 9 : 6), COL_GOLD);
    px(x + 7, y + (line2[0] ? 9 : 6), COL_GOLD);
    px(x + 6, y + (line2[0] ? 10 : 7), COL_GOLD);
    if (adv == 6) {
        text_c(80 + 4, y + (line2[0] ? 2 : 3), line1, COL_WHITE, 1);
        if (line2[0]) text_c(80 + 4, y + 10, line2, COL_WHITE, 1);
    } else {
        text_cond_c(80 + 4, y + (line2[0] ? 2 : 3), line1, COL_WHITE);
        if (line2[0]) text_cond_c(80 + 4, y + 10, line2, COL_WHITE);
    }
    if (fade > 0)
        dim_rect(x, y, w, line2[0] ? 19 : 13, fade > 12 ? 12 : fade, 18);
}

/* ============================================================== principal */
void render_frame(void) {
    switch (g.mode) {
    case MODE_TITLE:   draw_title(); break;
    case MODE_OPTIONS: draw_options(); break;
    case MODE_STORY:   draw_story(); break;
    case MODE_DIALOG:  draw_dialog(); draw_message_banner(); break;
    case MODE_SHOP:    draw_shop(); break;
    case MODE_PAUSE:   draw_pause(); break;
    case MODE_MAP:     draw_map(); break;
    case MODE_REWARD:
        if (g.reward_power >= 100) { draw_play(); draw_chest_banner(); }
        else draw_reward(); /* atributo de chefe: celebracao */
        break;
    case MODE_GAMEOVER: draw_gameover(); break;
    case MODE_ENDING:  draw_ending(); break;
    case MODE_CREDITS: draw_credits(); break;
    case MODE_CREDITS_MENU: draw_credits_menu(); break;
    case MODE_HOWTO: draw_howto(); break;
    case MODE_MESSAGE: draw_play(); draw_message_banner(); draw_toast(); break;
    case MODE_PLAY:
    default:
        draw_play();
        draw_message_banner();
        draw_toast();
        break;
    }
    /* fade de transicao: escurece conforme |fade_t| */
    if (g.fade_t != 0) {
        int t = g.fade_t < 0 ? -g.fade_t : g.fade_t;
        if (t > 16) t = 16;
        dim_rect(0, 0, LW, LH, t, 16);
    }
}
