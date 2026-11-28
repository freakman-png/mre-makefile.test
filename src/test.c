/* TINY VILLAGE v2 - original village builder for MRE (240x320).
   Arrows/2468 move cursor, OK/5 act, menu keys 1-5 build, LEFT softkey = villagers screen, RIGHT softkey = exit. */
#include "vmsys.h"
#include "vmio.h"
#include "vmgraph.h"
#include "vmtimer.h"
#include "vmstdlib.h"

typedef unsigned short u16; typedef unsigned char u8; typedef unsigned int u32; typedef int i32;

#define SW 240
#define SH 320
#define TS 24
#define MW 10
#define MH 10
#define MY 24
#define PY (MY + MH * TS)          /* bottom panel top = 264, height 56 */
#define MAXV 8
#define RGB(r,g,b) ((u16)((((r)&0xF8)<<8)|(((g)&0xFC)<<3)|((b)>>3)))
#define PANELBG RGB(50, 40, 30)

enum { T_GRASS, T_TREE, T_BUSH, T_FLOWER, T_POND, B_HOUSE, B_FARM, B_SAW, B_QUARRY, B_MARKET };

static u16 *fb; static VMINT layer_h = -1, timer_id = -1;
static u8 map[MH][MW], lv[MH][MW];
static i32 wood, stone, food, gold, cap, cx, cy, menu, frame, tickc, deny;
static i32 chap, dlg, dtext, info, over, toast_t, askreset; static const char *toast;
static u32 seed = 777;
static const i32 cw[5] = {15, 10, 8, 15, 20};
static const i32 cs[5] = {5, 0, 4, 0, 10};

static i32 rnd(i32 n) { seed = seed * 1103515245u + 12345u; return (i32)((seed >> 16) % (u32)n); }

static void rect(i32 x0, i32 y0, i32 x1, i32 y1, u16 c) {
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > SW) x1 = SW; if (y1 > SH) y1 = SH;
    for (; y0 < y1; y0++) { u16 *p = fb + y0 * SW + x0; i32 n = x1 - x0; while (n-- > 0) *p++ = c; }
}
static void trap(i32 y0, i32 l0, i32 r0, i32 y1, i32 l1, i32 r1, u16 c) {
    i32 y, h = y1 - y0; if (h <= 0) return;
    for (y = y0; y < y1; y++) { i32 t = ((y - y0) << 8) / h; rect(l0 + (((l1 - l0) * t) >> 8), y, r0 + (((r1 - r0) * t) >> 8), y + 1, c); }
}

/* ---- 3x5 font: digits, punctuation, Cyrillic (UTF-8 input) ---- */
#define G(a,b,c,d,e) (u16)(((a)<<12)|((b)<<9)|((c)<<6)|((d)<<3)|(e))
static u16 glyph(u32 c) {
    if (c >= 0x430 && c <= 0x44F) c -= 32;
    if (c == 0x451 || c == 0x401) c = 0x415;
    if (c == 0x419) c = 0x418;
    if (c == 0x42A) c = 0x42C;
    switch (c) {
    case '0': return G(7,5,5,5,7); case '1': return G(2,6,2,2,7); case '2': return G(6,1,2,4,7);
    case '3': return G(6,1,2,1,6); case '4': return G(5,5,7,1,1); case '5': return G(7,4,6,1,6);
    case '6': return G(3,4,7,5,7); case '7': return G(7,1,2,2,2); case '8': return G(7,5,7,5,7);
    case '9': return G(7,5,7,1,6);
    case '/': return G(1,1,2,4,4); case ':': return G(0,2,0,2,0); case '.': return G(0,0,0,0,2);
    case ',': return G(0,0,0,2,4); case '!': return G(2,2,2,0,2); case '?': return G(6,1,2,0,2);
    case '-': return G(0,0,7,0,0); case '+': return G(0,2,7,2,0);
    case 0x410: return G(2,5,7,5,5); case 0x411: return G(7,4,6,5,6); case 0x412: return G(6,5,6,5,6);
    case 0x413: return G(7,4,4,4,4); case 0x414: return G(3,5,5,7,5); case 0x415: return G(7,4,6,4,7);
    case 0x416: return G(5,2,7,2,5); case 0x417: return G(6,1,2,1,6); case 0x418: return G(5,5,3,5,5);
    case 0x41A: return G(5,5,6,5,5); case 0x41B: return G(3,5,5,5,5); case 0x41C: return G(5,7,7,5,5);
    case 0x41D: return G(5,5,7,5,5); case 0x41E: return G(2,5,5,5,2); case 0x41F: return G(7,5,5,5,5);
    case 0x420: return G(6,5,6,4,4); case 0x421: return G(3,4,4,4,3); case 0x422: return G(7,2,2,2,2);
    case 0x423: return G(5,5,3,1,6); case 0x424: return G(2,7,5,7,2); case 0x425: return G(5,5,2,5,5);
    case 0x426: return G(5,5,5,7,1); case 0x427: return G(5,5,3,1,1); case 0x428: return G(5,5,5,5,7);
    case 0x429: return G(5,5,5,7,7); case 0x42C: return G(4,6,5,5,6); case 0x42D: return G(6,1,3,1,6);
    case 0x42F: return G(3,5,3,5,5);
    default: return 0;
    }
}
static u32 nextcp(const char **ps) {
    const u8 *p = (const u8 *)*ps; u32 c = *p;
    if (c < 0x80) { *ps += 1; return c; }
    if ((c & 0xE0) == 0xC0 && p[1]) { *ps += 2; return ((c & 0x1F) << 6) | (p[1] & 0x3F); }
    *ps += 1; return '?';
}
static void draw_g(i32 x, i32 y, u16 g, i32 k, u16 c) {
    i32 r, q;
    for (r = 0; r < 5; r++) for (q = 0; q < 3; q++)
        if (g & (1 << (14 - r * 3 - q))) rect(x + q * k, y + r * k, x + q * k + k, y + r * k + k, c);
}
static i32 text(i32 x, i32 y, const char *s, i32 k, u16 col) {
    while (*s) {
        u32 c = nextcp(&s), u = (c >= 0x430 && c <= 0x44F) ? c - 32 : c;
        if (u == 0x42B) { draw_g(x, y, glyph(0x42C), k, col); rect(x + 4 * k, y, x + 5 * k, y + 5 * k, col); x += 6 * k; }
        else if (u == 0x42E) { rect(x, y, x + k, y + 5 * k, col); rect(x + k, y + 2 * k, x + 2 * k, y + 3 * k, col); draw_g(x + 2 * k, y, glyph(0x41E), k, col); x += 6 * k; }
        else { draw_g(x, y, glyph(c), k, col); x += 4 * k; }
    }
    return x;
}
static i32 tw(const char *s, i32 k) {
    i32 x = 0;
    while (*s) { u32 c = nextcp(&s), u = (c >= 0x430 && c <= 0x44F) ? c - 32 : c; x += (u == 0x42B || u == 0x42E) ? 6 * k : 4 * k; }
    return x;
}
static i32 num(i32 x, i32 y, i32 v, i32 k, u16 c) {
    char b[14]; i32 i = 13; b[i] = 0;
    if (v <= 0) b[--i] = '0';
    while (v > 0) { b[--i] = '0' + v % 10; v /= 10; }
    return text(x, y, b + i, k, c);
}
static void wrap(i32 x, i32 y, const char *s, i32 k, u16 col, i32 maxc, i32 lh) {
    char ln[100]; i32 lb = 0, lc = 0;
    while (*s) {
        const char *w = s; i32 wb = 0, wc = 0, j;
        while (w[wb] && w[wb] != ' ') { if (((u8)w[wb] & 0xC0) != 0x80) wc++; wb++; }
        if (lc > 0 && lc + 1 + wc > maxc) { ln[lb] = 0; text(x, y, ln, k, col); y += lh; lb = 0; lc = 0; }
        if (lc > 0 && lb < 96) { ln[lb++] = ' '; lc++; }
        for (j = 0; j < wb && lb < 96; j++) ln[lb++] = w[j];
        lc += wc; s += wb; while (*s == ' ') s++;
    }
    ln[lb] = 0; if (lb) text(x, y, ln, k, col);
}

/* ---- icons 8x8 ---- */
static void icon(i32 i, i32 x, i32 y) {
    if (i == 0) { rect(x, y + 2, x + 8, y + 7, RGB(130, 85, 45)); rect(x + 6, y + 2, x + 8, y + 7, RGB(210, 170, 110)); }
    else if (i == 1) { rect(x + 1, y + 3, x + 8, y + 8, RGB(130, 130, 140)); rect(x + 2, y + 1, x + 6, y + 4, RGB(190, 190, 200)); }
    else if (i == 2) { rect(x + 1, y + 2, x + 7, y + 8, RGB(210, 40, 40)); rect(x + 3, y, x + 5, y + 2, RGB(60, 160, 60)); }
    else if (i == 3) { rect(x + 1, y + 1, x + 7, y + 7, RGB(250, 210, 40)); rect(x + 3, y + 3, x + 5, y + 5, RGB(220, 150, 20)); }
    else if (i == 4) { rect(x + 2, y, x + 6, y + 3, RGB(240, 190, 150)); rect(x + 1, y + 3, x + 7, y + 8, RGB(60, 90, 200)); }
    else if (i == 5) { rect(x + 2, y, x + 7, y + 8, RGB(240, 230, 120)); rect(x + 4, y + 1, x + 8, y + 7, PANELBG); }   /* moon: sleep */
    else if (i == 6) { rect(x + 2, y + 3, x + 6, y + 8, RGB(240, 120, 30)); rect(x + 3, y, x + 5, y + 4, RGB(240, 120, 30)); rect(x + 3, y + 5, x + 5, y + 8, RGB(255, 220, 70)); } /* flame: warmth */
    else { rect(x, y + 1, x + 3, y + 4, RGB(230, 60, 90)); rect(x + 4, y + 1, x + 7, y + 4, RGB(230, 60, 90)); rect(x + 1, y + 4, x + 6, y + 6, RGB(230, 60, 90)); rect(x + 2, y + 6, x + 5, y + 7, RGB(230, 60, 90)); } /* heart: joy */
}
static const i32 nic[4] = {2, 5, 6, 7};

/* ---- buildings (no grass), x,y = top-left of 24x24 ---- */
static void draw_bld(i32 t, i32 x, i32 y) {
    i32 i;
    if (t == B_HOUSE) {
        rect(x + 16, y + 3, x + 19, y + 8, RGB(150, 80, 60));
        trap(y + 4, x + 10, x + 14, y + 11, x + 2, x + 22, RGB(190, 60, 50));
        rect(x + 4, y + 11, x + 20, y + 21, RGB(240, 225, 190));
        rect(x + 10, y + 14, x + 14, y + 21, RGB(120, 70, 40));
        rect(x + 5, y + 13, x + 8, y + 16, RGB(120, 190, 240));
        rect(x + 16, y + 13, x + 19, y + 16, RGB(120, 190, 240));
    } else if (t == B_FARM) {
        rect(x + 1, y + 3, x + 23, y + 22, RGB(120, 85, 50));
        for (i = 0; i < 4; i++) {
            i32 yy = y + 5 + i * 4, k;
            rect(x + 2, yy, x + 22, yy + 3, RGB(200, 190, 70));
            rect(x + 2, yy + 3, x + 22, yy + 4, RGB(90, 150, 50));
            for (k = 0; k < 5; k++) rect(x + 3 + k * 4, yy - 1, x + 4 + k * 4, yy, RGB(235, 215, 90));
        }
    } else if (t == B_SAW) {
        trap(y + 5, x + 4, x + 20, y + 10, x + 2, x + 22, RGB(110, 70, 50));
        rect(x + 3, y + 10, x + 21, y + 21, RGB(170, 120, 70));
        rect(x + 3, y + 14, x + 21, y + 15, RGB(130, 90, 50));
        rect(x + 6, y + 13, x + 11, y + 20, RGB(190, 190, 200));
        rect(x + 6, y + 12, x + 7, y + 13, RGB(190, 190, 200)); rect(x + 9, y + 12, x + 10, y + 13, RGB(190, 190, 200));
        rect(x + 13, y + 16, x + 21, y + 19, RGB(150, 100, 55)); rect(x + 13, y + 19, x + 21, y + 22, RGB(130, 85, 45));
        rect(x + 19, y + 16, x + 21, y + 19, RGB(215, 175, 115)); rect(x + 19, y + 19, x + 21, y + 22, RGB(215, 175, 115));
    } else if (t == B_QUARRY) {
        rect(x + 2, y + 12, x + 12, y + 22, RGB(130, 130, 140));
        rect(x + 11, y + 8, x + 22, y + 22, RGB(160, 160, 170));
        rect(x + 13, y + 9, x + 17, y + 12, RGB(205, 205, 215));
        rect(x + 14, y + 15, x + 19, y + 22, RGB(50, 45, 45));
        rect(x + 3, y + 10, x + 5, y + 18, RGB(130, 85, 45));
        rect(x + 1, y + 9, x + 8, y + 11, RGB(120, 120, 130));
    } else if (t == B_MARKET) {
        for (i = 0; i < 6; i++) rect(x + 3 + i * 3, y + 6, x + 6 + i * 3, y + 11, (i & 1) ? RGB(245, 245, 245) : RGB(210, 50, 50));
        rect(x + 3, y + 11, x + 5, y + 21, RGB(130, 85, 45)); rect(x + 19, y + 11, x + 21, y + 21, RGB(130, 85, 45));
        rect(x + 4, y + 15, x + 20, y + 21, RGB(150, 100, 60));
        rect(x + 6, y + 13, x + 9, y + 15, RGB(210, 40, 40));
        rect(x + 11, y + 13, x + 15, y + 15, RGB(225, 175, 90));
        rect(x + 16, y + 13, x + 19, y + 15, RGB(250, 210, 40));
    }
}

static void draw_tile(i32 tx, i32 ty) {
    i32 x = tx * TS, y = MY + ty * TS, t = map[ty][tx], h = (tx * 7 + ty * 13 + tx * ty * 3) & 15, i;
    rect(x, y, x + TS, y + TS, ((tx + ty) & 1) ? RGB(88, 168, 70) : RGB(82, 160, 64));
    if (h & 1) rect(x + 4, y + 6, x + 6, y + 9, RGB(60, 130, 50));
    if (h & 2) rect(x + 16, y + 14, x + 18, y + 17, RGB(60, 130, 50));
    if (h & 4) rect(x + 9, y + 19, x + 11, y + 22, RGB(60, 130, 50));
    if (t == T_TREE) {
        u16 dk = (h & 8) ? RGB(35, 110, 55) : RGB(45, 125, 45);
        rect(x + 10, y + 15, x + 14, y + 22, RGB(110, 75, 45));
        rect(x + 4, y + 5, x + 20, y + 16, dk); rect(x + 7, y + 2, x + 17, y + 18, dk);
        rect(x + 8, y + 4, x + 14, y + 9, RGB(75, 165, 75)); rect(x + 6, y + 8, x + 10, y + 12, RGB(75, 165, 75));
    } else if (t == T_BUSH) {
        rect(x + 5, y + 12, x + 19, y + 21, RGB(50, 130, 60)); rect(x + 7, y + 10, x + 17, y + 21, RGB(50, 130, 60));
        rect(x + 8, y + 12, x + 12, y + 14, RGB(85, 175, 85));
        rect(x + 8, y + 16, x + 10, y + 18, RGB(210, 40, 60)); rect(x + 14, y + 14, x + 16, y + 16, RGB(210, 40, 60));
        rect(x + 12, y + 18, x + 14, y + 20, RGB(210, 40, 60));
    } else if (t == T_FLOWER) {
        static const u16 fc[4] = { RGB(240, 70, 90), RGB(250, 240, 250), RGB(240, 150, 40), RGB(160, 100, 230) };
        for (i = 0; i < 3; i++) {
            i32 fx = x + 4 + i * 7 + (h & 3), fy = y + 7 + ((h >> i) & 3) * 3;
            rect(fx + 1, fy + 3, fx + 2, fy + 8, RGB(50, 130, 50));
            rect(fx, fy, fx + 3, fy + 3, fc[(h + i) & 3]);
            rect(fx + 1, fy + 1, fx + 2, fy + 2, RGB(250, 220, 60));
        }
    } else if (t == T_POND) {
        rect(x + 2, y + 5, x + 22, y + 20, RGB(60, 130, 210)); rect(x + 4, y + 3, x + 20, y + 22, RGB(60, 130, 210));
        rect(x + 6, y + 8, x + 12, y + 9, RGB(150, 200, 250)); rect(x + 13, y + 14, x + 18, y + 15, RGB(150, 200, 250));
    } else if (t >= B_HOUSE) {
        draw_bld(t, x, y);
        for (i = 0; i < lv[ty][tx]; i++) rect(x + 2 + i * 4, y + 1, x + 5 + i * 4, y + 4, RGB(255, 225, 60));
    }
}

/* ---- villagers with needs: 0 food, 1 sleep, 2 warmth, 3 joy ---- */
typedef struct { i32 px, py, tx, ty, wait, mv, need[4], health, name, inside, sleepout; u16 shirt, hair; } Vil;
static Vil vil[MAXV]; static i32 vn, namectr;
static const u16 shirts[MAXV] = { RGB(60,90,200), RGB(200,60,60), RGB(230,180,50), RGB(150,70,170), RGB(50,160,120), RGB(220,120,60), RGB(80,80,90), RGB(200,100,150) };
static const u16 hairs[4] = { RGB(60,40,25), RGB(30,30,30), RGB(190,140,60), RGB(150,60,30) };
static const char *names[MAXV] = { "ТИМ", "АННА", "ЛЕВ", "МАРТА", "ОЛЕГ", "ЗОЯ", "ИВАН", "НИНА" };

static i32 walkable(i32 x, i32 y) {
    i32 t; if (x < 0 || y < 0 || x >= MW || y >= MH) return 0;
    t = map[y][x]; return t == T_GRASS || t == T_FLOWER;
}
static void spawn_vil(void) {
    i32 tries, x, y, i;
    if (vn >= MAXV) return;
    for (tries = 0; tries < 40; tries++) {
        x = rnd(MW); y = rnd(MH);
        if (walkable(x, y)) {
            Vil *v = &vil[vn];
            v->tx = x; v->ty = y; v->px = x * TS + 12; v->py = MY + y * TS + 18;
            v->wait = rnd(30); v->mv = 0; v->inside = 0; v->sleepout = 0; v->health = 100;
            for (i = 0; i < 4; i++) v->need[i] = 70 + rnd(25);
            v->name = namectr++ % MAXV; v->shirt = shirts[v->name]; v->hair = hairs[rnd(4)];
            vn++; return;
        }
    }
}
static void move_vil(Vil *v) {
    static const i32 dx[4] = {1, 0, -1, 0}, dy[4] = {0, 1, 0, -1};
    i32 gx = v->tx * TS + 12, gy = MY + v->ty * TS + 18;
    if (v->inside || v->sleepout) { v->mv = 0; return; }
    if (v->wait > 0) { v->wait--; v->mv = 0; return; }
    if (v->px == gx && v->py == gy) {
        i32 d = rnd(4), i;
        v->mv = 0;
        for (i = 0; i < 4; i++) {
            i32 k = (d + i) & 3;
            if (walkable(v->tx + dx[k], v->ty + dy[k])) { v->tx += dx[k]; v->ty += dy[k]; break; }
        }
        if (rnd(3) == 0) v->wait = 10 + rnd(40);
        return;
    }
    v->mv = 1;
    if (frame & 1) {
        if (v->px < gx) v->px++; else if (v->px > gx) v->px--;
        else if (v->py < gy) v->py++; else if (v->py > gy) v->py--;
    }
}
static void draw_vil(Vil *v) {
    i32 x = v->px, y = v->py, a = v->mv ? ((frame >> 2) & 1) : 0;
    if (v->inside) return;
    rect(x - 4, y - 1, x + 5, y + 1, RGB(60, 125, 50));
    if (v->sleepout) {
        rect(x - 7, y - 5, x + 6, y - 1, v->shirt);
        rect(x - 11, y - 6, x - 6, y - 1, RGB(240, 190, 150)); rect(x - 11, y - 7, x - 6, y - 5, v->hair);
        rect(x + 6, y - 14, x + 11, y - 13, RGB(255, 255, 255)); rect(x + 8, y - 13, x + 9, y - 12, RGB(255, 255, 255)); rect(x + 6, y - 12, x + 11, y - 11, RGB(255, 255, 255));
        return;
    }
    rect(x - 2, y - 4, x, y - a, RGB(70, 55, 45)); rect(x + 1, y - 4, x + 3, y - (1 - a) * (v->mv ? 1 : 0), RGB(70, 55, 45));
    rect(x - 3, y - 9, x + 4, y - 4, v->shirt);
    rect(x - 4, y - 9 + a, x - 3, y - 5 + a, RGB(240, 190, 150)); rect(x + 4, y - 9 + (1 - a), x + 5, y - 5 + (1 - a), RGB(240, 190, 150));
    rect(x - 2, y - 13, x + 3, y - 9, RGB(240, 190, 150));
    rect(x - 2, y - 14, x + 3, y - 12, v->hair);
    rect(x - 1, y - 11, x, y - 10, RGB(30, 30, 40)); rect(x + 1, y - 11, x + 2, y - 10, RGB(30, 30, 40));
}
static Vil *vil_at(i32 x, i32 y) {
    i32 i; for (i = 0; i < vn; i++) if (!vil[i].inside && vil[i].tx == x && vil[i].ty == y) return &vil[i];
    return 0;
}
static const char *status(Vil *v) {
    i32 i, mn = 0;
    if (v->inside || v->sleepout) return "СПИТ";
    for (i = 1; i < 4; i++) if (v->need[i] < v->need[mn]) mn = i;
    if (v->need[mn] >= 20) return "ХОРОШО";
    return mn == 0 ? "ГОЛОДЕН" : mn == 1 ? "УСТАЛ" : mn == 2 ? "ЗАМЁРЗ" : "ГРУСТИТ";
}

/* ---- world logic ---- */
static i32 exists(i32 t) { i32 x, y; for (y = 0; y < MH; y++) for (x = 0; x < MW; x++) if (map[y][x] == t) return 1; return 0; }
static i32 exists_l3(void) { i32 x, y; for (y = 0; y < MH; y++) for (x = 0; x < MW; x++) if (map[y][x] >= B_HOUSE && lv[y][x] >= 3) return 1; return 0; }
static void recalc(void) {
    i32 x, y; cap = 2;
    for (y = 0; y < MH; y++) for (x = 0; x < MW; x++) if (map[y][x] == B_HOUSE) cap += 2 * lv[y][x];
}
static i32 avg_well(void) {
    i32 i, k, s = 0; if (!vn) return 0;
    for (i = 0; i < vn; i++) for (k = 0; k < 4; k++) s += vil[i].need[k];
    return s / (vn * 4);
}
static i32 near_joy(Vil *v) {
    i32 d, dx[5] = {0, 1, 0, -1, 0}, dy[5] = {0, 0, 1, 0, -1};
    for (d = 0; d < 5; d++) {
        i32 x = v->tx + dx[d], y = v->ty + dy[d];
        if (x >= 0 && y >= 0 && x < MW && y < MH && (map[y][x] == T_FLOWER || map[y][x] == T_POND)) return 1;
    }
    return 0;
}
static i32 clampi(i32 v) { return v < 0 ? 0 : (v > 100 ? 100 : v); }

static void hourly(void) {
    i32 h = (tickc / 60) % 24, day = tickc / 1440 + 1, night = (h >= 22 || h < 6), cold = (day >= 7 && day <= 10);
    i32 x, y, i, k, mult, markets = 0;
    recalc();
    mult = (avg_well() >= 25) ? 2 : 1;
    for (y = 0; y < MH; y++) for (x = 0; x < MW; x++) {
        i32 t = map[y][x], l = lv[y][x];
        if (t == B_FARM) food += 2 * l * mult / 2;
        else if (t == B_SAW) wood += 4 * l * mult / 2;
        else if (t == B_QUARRY) stone += 2 * l * mult / 2;
        else if (t == B_MARKET) { markets += l; if (wood >= 2) { wood -= 1; gold += 4 * l * mult / 2; } }
    }
    if (food > 9999) food = 9999; if (wood > 9999) wood = 9999; if (stone > 9999) stone = 9999; if (gold > 9999) gold = 9999;
    for (i = 0; i < vn; i++) {
        Vil *v = &vil[i]; i32 indoors = (i < cap), mn;
        if (night) {
            v->inside = indoors; v->sleepout = !indoors;
            v->need[1] += indoors ? 12 : 4; v->need[0] -= 2;
            v->need[2] += indoors ? (cold ? 3 : 6) : (cold ? -10 : -6);
            v->need[3] -= 1;
        } else {
            v->inside = 0; v->sleepout = 0;
            v->need[1] -= 3; v->need[0] -= 4;
            v->need[2] += cold ? -3 : 2; v->need[3] -= 2;
            if (near_joy(v)) v->need[3] += 8;
            v->need[3] += (markets * 2 > 6) ? 6 : markets * 2;
            if (v->need[0] < 50 && food >= 1) { food--; v->need[0] += 35; }
        }
        mn = 100; for (k = 0; k < 4; k++) { v->need[k] = clampi(v->need[k]); if (v->need[k] < mn) mn = v->need[k]; }
        if (mn < 10) v->health -= 4; else if (mn > 50 && v->health < 100) v->health += 2;
        if (v->health > 100) v->health = 100;
    }
    for (i = vn - 1; i >= 0; i--) if (vil[i].health <= 0) {
        for (k = i; k < vn - 1; k++) vil[k] = vil[k + 1];
        vn--; toast = "ЖИТЕЛЬ УШЁЛ"; toast_t = 70;
    }
    if (h == 8 && vn < MAXV && vn < cap && food >= 10 && avg_well() >= 50) { spawn_vil(); toast = "НОВЫЙ ЖИТЕЛЬ"; toast_t = 70; }
    if (h == 0 && day == 7) { toast = "НАЧАЛАСЬ ЗИМА"; toast_t = 90; }
    if (h == 0 && day == 11) { toast = "ЗИМА ПРОШЛА"; toast_t = 90; }
    if (vn == 0) { over = 1; dtext = 6; dlg = 1; }
}

/* ---- story ---- */
static const char *ttl[8] = { "ТИХАЯ ДОЛИНА", "ПЕРВЫЕ ГОСТИ", "КАРАВАН", "ЗИМА", "ВЕСНА", "ДОЛИНА ЖИВЁТ", "КОНЕЦ", "НОВАЯ ИГРА" };
static const char *txt[8] = {
    "ПОСЛЕ ДОЛГОГО ПУТИ ВЫ НАШЛИ ТИХУЮ ДОЛИНУ У РУЧЬЯ. ЗДЕСЬ МОЖНО НАЧАТЬ ЖИЗНЬ ЗАНОВО. ЛЮДЯМ НУЖНЫ ЕДА, КРЫША И СОН. ЛЕВАЯ КЛАВИША - ЖИТЕЛИ.",
    "БРЁВНА ЕСТЬ! СЛУХ О ДОЛИНЕ ПОШЁЛ ПО ДОРОГАМ. ЛЮДИ ПРИДУТ, ЕСЛИ ЕСТЬ ДОМ И ЕДА. ДОЖДИТЕСЬ ЧЕТВЁРТОГО ЖИТЕЛЯ.",
    "ВАС ЗНАЮТ! С ГОР ИДЁТ ТОРГОВЫЙ КАРАВАН. ПОСТРОЙТЕ РЫНОК, ЧТОБЫ ВСТРЕТИТЬ ГОСТЕЙ. ЦВЕТЫ И ПРУД РАДУЮТ ЛЮДЕЙ.",
    "ТОРГОВЦЫ ПРЕДУПРЕДИЛИ: ЗИМА БУДЕТ ЛЮТОЙ. НА 7 ДЕНЬ ПРИДЁТ СТУЖА. ЗАПАСИТЕ ЕДУ И ПОСТРОЙТЕ ДОМА - В ДОМЕ ТЕПЛО.",
    "ВЕСНА! ДЕРЕВНЯ ВЫСТОЯЛА. СТАРЕЙШИНА ПРОСИТ ДОВЕСТИ ДОЛИНУ ДО ШЕСТИ ЖИТЕЛЕЙ И ПОСТРОИТЬ ЗДАНИЕ ТРЕТЬЕГО УРОВНЯ.",
    "ДОЛИНА ОЖИЛА! СЛАВА О ТИХОМ МЕСТЕ ИДЁТ ПО ВСЕЙ ЗЕМЛЕ. ДЕРЕВНЯ СТАЛА ДОМОМ. ИГРАЙТЕ ДАЛЬШЕ СВОБОДНО.",
    "ВСЕ ЖИТЕЛИ УШЛИ, ДЕРЕВНЯ ОПУСТЕЛА. НО ДОЛИНА ЖДЁТ НОВЫХ ПЕРВОПРОХОДЦЕВ. НАЧНИТЕ ЗАНОВО.",
    "НАЧАТЬ ЗАНОВО? ТЕКУЩЕЕ СОХРАНЕНИЕ БУДЕТ ПЕРЕЗАПИСАНО. ОК - ДА, ЛЮБАЯ ДРУГАЯ КЛАВИША - НЕТ." };
static const char *goalt[6] = { "ПОСТРОЙ ЛЕСОПИЛКУ", "ДОЖДИСЬ 4 ЖИТЕЛЕЙ", "ПОСТРОЙ РЫНОК", "ПЕРЕЖИТЬ ЗИМУ (11 ДЕНЬ)", "6 ЖИТЕЛЕЙ И ЗДАНИЕ УР.3", "СВОБОДНАЯ ИГРА" };

static void check_story(void) {
    i32 day = tickc / 1440 + 1, ok = 0;
    if (dlg || over || chap >= 5) return;
    switch (chap) {
    case 0: ok = exists(B_SAW); break;
    case 1: ok = (vn >= 4); break;
    case 2: o
