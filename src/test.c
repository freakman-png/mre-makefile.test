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
    case 2: ok = exists(B_MARKET); break;
    case 3: ok = (day >= 11 && vn >= 2); break;
    case 4: ok = (vn >= 6 && exists_l3()); break;
    }
    if (ok) { chap++; dtext = chap; dlg = 1; }
}

static void reset(void) {
    i32 x, y;
    for (y = 0; y < MH; y++) for (x = 0; x < MW; x++) {
        i32 r = rnd(100); lv[y][x] = 0;
        map[y][x] = r < 14 ? T_TREE : r < 21 ? T_BUSH : r < 30 ? T_FLOWER : r < 33 ? T_POND : T_GRASS;
    }
    for (y = 4; y <= 6; y++) for (x = 3; x <= 6; x++) map[y][x] = T_GRASS;
    map[5][4] = B_HOUSE; lv[5][4] = 1; map[5][6] = B_FARM; lv[5][6] = 1;
    wood = 30; stone = 10; food = 12; gold = 0; cx = 5; cy = 5; menu = 0; vn = 0; namectr = 0;
    frame = 0; tickc = 8 * 60; deny = 0; chap = 0; dtext = 0; dlg = 1; info = 0; over = 0; toast_t = 0;
    recalc(); spawn_vil(); spawn_vil();
}

/* ---- save / load (file village.sav on memory card, else phone memory) ---- */
#define SAVE_MAGIC 0x56494C32u
typedef struct {
    u32 magic, seed;
    u8 map[MH][MW], lv[MH][MW];
    i32 wood, stone, food, gold, tickc, chap, namectr, vn, cx, cy, size;
    Vil vil[MAXV];
} Save;
static Save sv;

static VMFILE open_save(VMUINT mode) {
    VMINT drv[2]; i32 i, k; static const char nm[] = "village.sav";
    VMWCHAR path[24];
    drv[0] = vm_get_removeable_driver(); drv[1] = vm_get_system_driver();
    for (i = 0; i < 2; i++) {
        VMFILE f;
        if (drv[i] < 0) continue;
        path[0] = (VMWCHAR)drv[i]; path[1] = ':'; path[2] = '\\';
        for (k = 0; nm[k]; k++) path[3 + k] = nm[k];
        path[3 + k] = 0;
        f = vm_file_open(path, mode, TRUE);
        if (f >= 0) return f;
    }
    return -1;
}
static void save_game(void) {
    i32 i, x, y; VMFILE f; VMUINT n = 0;
    if (over || vn <= 0) return;
    sv.magic = SAVE_MAGIC; sv.seed = seed; sv.size = (i32)sizeof(Save);
    for (y = 0; y < MH; y++) for (x = 0; x < MW; x++) { sv.map[y][x] = map[y][x]; sv.lv[y][x] = lv[y][x]; }
    sv.wood = wood; sv.stone = stone; sv.food = food; sv.gold = gold; sv.tickc = tickc; sv.chap = chap;
    sv.namectr = namectr; sv.vn = vn; sv.cx = cx; sv.cy = cy;
    for (i = 0; i < MAXV; i++) sv.vil[i] = vil[i];
    f = open_save(MODE_CREATE_ALWAYS_WRITE);
    if (f < 0) return;
    vm_file_write(f, &sv, sizeof(Save), &n);
    vm_file_close(f);
}
static i32 load_game(void) {
    VMFILE f; VMUINT n = 0; i32 i, x, y;
    f = open_save(MODE_READ);
    if (f < 0) return 0;
    vm_file_read(f, &sv, sizeof(Save), &n);
    vm_file_close(f);
    if (n != sizeof(Save) || sv.magic != SAVE_MAGIC || sv.size != (i32)sizeof(Save)) return 0;
    if (sv.vn < 1 || sv.vn > MAXV || sv.chap < 0 || sv.chap > 5 || sv.tickc < 0) return 0;
    if (sv.cx < 0 || sv.cx >= MW || sv.cy < 0 || sv.cy >= MH) return 0;
    for (y = 0; y < MH; y++) for (x = 0; x < MW; x++) if (sv.map[y][x] > B_MARKET || sv.lv[y][x] > 3) return 0;
    for (i = 0; i < sv.vn; i++) {
        Vil *v = &sv.vil[i];
        if (v->tx < 0 || v->tx >= MW || v->ty < 0 || v->ty >= MH || v->name < 0 || v->name >= MAXV) return 0;
    }
    for (y = 0; y < MH; y++) for (x = 0; x < MW; x++) { map[y][x] = sv.map[y][x]; lv[y][x] = sv.lv[y][x]; }
    wood = sv.wood; stone = sv.stone; food = sv.food; gold = sv.gold; tickc = sv.tickc; chap = sv.chap;
    namectr = sv.namectr; vn = sv.vn; cx = sv.cx; cy = sv.cy; seed = sv.seed;
    for (i = 0; i < MAXV; i++) vil[i] = sv.vil[i];
    menu = 0; info = 0; over = 0; deny = 0; frame = 0; askreset = 0;
    dtext = chap; dlg = 1;                       /* show current chapter as a reminder */
    toast = "ИГРА ЗАГРУЖЕНА"; toast_t = 70;
    recalc();
    return 1;
}

/* ---- render ---- */
static void bar(i32 x, i32 y, i32 w, i32 h, i32 v) {
    u16 c = v > 50 ? RGB(80, 200, 80) : v > 25 ? RGB(230, 200, 60) : RGB(220, 60, 60);
    rect(x, y, x + w, y + h, RGB(25, 20, 15)); rect(x, y, x + w * v / 100, y + h, c);
}
static void darken(i32 mode) {
    i32 x, y;
    for (y = MY; y < PY; y++) {
        u16 *p = fb + y * SW;
        for (x = 0; x < SW; x++) { u16 c = p[x]; p[x] = (mode == 1) ? (u16)(c - ((c >> 2) & 0x39E7)) : (u16)((c >> 1) & 0x7BEF); }
    }
}
static void panel_cost(i32 x, i32 y, i32 w, i32 s, i32 g) {
    icon(0, x, y + 1); x = num(x + 10, y, w, 2, RGB(255, 255, 255)) + 6;
    icon(1, x, y + 1); x = num(x + 10, y, s, 2, RGB(255, 255, 255)) + 6;
    icon(3, x, y + 1); num(x + 10, y, g, 2, RGB(255, 255, 255));
}
static void render(void) {
    i32 x, y, i, h = (tickc / 60) % 24, day = tickc / 1440 + 1, cold = (day >= 7 && day <= 10);
    u16 bg = deny > 0 ? RGB(130, 40, 40) : PANELBG, W = RGB(255, 255, 255);
    /* HUD */
    rect(0, 0, SW, MY, PANELBG);
    icon(0, 3, 8);   num(13, 7, wood, 2, W);
    icon(1, 51, 8);  num(61, 7, stone, 2, W);
    icon(2, 99, 8);  num(109, 7, food, 2, W);
    icon(3, 147, 8); num(157, 7, gold, 2, W);
    icon(4, 195, 8); x = num(205, 7, vn, 2, W); x = text(x, 7, "/", 2, W); num(x, 7, cap > 99 ? 99 : cap, 2, W);
    /* world */
    for (y = 0; y < MH; y++) for (x = 0; x < MW; x++) draw_tile(x, y);
    for (i = 0; i < vn; i++) draw_vil(&vil[i]);
    if (h >= 22 || h < 5) darken(2); else if (h == 21 || h == 5) darken(1);
    { u16 cc = ((frame >> 3) & 1) ? RGB(255, 240, 80) : W; i32 px = cx * TS, py = MY + cy * TS;
      rect(px, py, px + TS, py + 2, cc); rect(px, py + TS - 2, px + TS, py + TS, cc);
      rect(px, py, px + 2, py + TS, cc); rect(px + TS - 2, py, px + TS, py + TS, cc); }
    if (toast_t > 0) { i32 w = tw(toast, 2); rect(0, MY, SW, MY + 16, RGB(30, 25, 20)); text((SW - w) / 2, MY + 3, toast, 2, RGB(255, 230, 80)); }
    /* bottom panel */
    rect(0, PY, SW, SH, bg);
    if (menu) {
        for (i = 0; i < 5; i++) {
            i32 sx = i * 48;
            num(sx + 3, PY + 8, i + 1, 2, RGB(255, 230, 80));
            rect(sx + 16, PY + 2, sx + 40, PY + 26, RGB(82, 160, 64)); draw_bld(B_HOUSE + i, sx + 16, PY + 2);
            icon(0, sx + 6, PY + 31);  num(sx + 16, PY + 29, cw[i], 2, W);
            icon(1, sx + 6, PY + 44);  num(sx + 16, PY + 42, cs[i], 2, W);
        }
    } else {
        i32 t = map[cy][cx]; Vil *v = vil_at(cx, cy);
        if (v) {
            text(4, PY + 3, names[v->name], 2, W); text(84, PY + 3, status(v), 2, RGB(255, 230, 80));
            for (i = 0; i < 4; i++) { i32 bx = 4 + (i & 1) * 80, by = PY + 22 + (i >> 1) * 16; icon(nic[i], bx, by); bar(bx + 11, by, 62, 8, v->need[i]); }
        } else if (t >= B_HOUSE) {
            static const char *bn[5] = { "ДОМ", "ФЕРМА", "ЛЕСОПИЛКА", "КАМЕНОЛОМНЯ", "РЫНОК" };
            i32 l = lv[cy][cx];
            rect(4, PY + 4, 28, PY + 28, RGB(82, 160, 64)); draw_bld(t, 4, PY + 4);
            text(34, PY + 3, bn[t - B_HOUSE], 2, W);
            text(34, PY + 19, "УР", 2, RGB(255, 230, 80)); num(58, PY + 19, l, 2, RGB(255, 230, 80));
            if (l < 3) panel_cost(4, PY + 38, 15 * l, 8 * l, 6 * l); else text(4, PY + 38, "МАКС", 2, RGB(120, 220, 120));
        } else if (t == T_GRASS || t == T_FLOWER) {
            text(4, PY + 6, "ОК - СТРОИТЬ", 2, W); text(4, PY + 24, "ЛЕВАЯ - ЖИТЕЛИ", 2, RGB(255, 230, 80));
        } else if (t == T_TREE) text(4, PY + 6, "ОК - РУБИТЬ +3", 2, W);
        else if (t == T_BUSH) text(4, PY + 6, "ОК - СОБРАТЬ +2", 2, W);
        else text(4, PY + 6, "ПРУД - РАДОСТЬ", 2, RGB(150, 200, 250));
        /* day / time */
        { char b[6]; b[0] = '0' + h / 10; b[1] = '0' + h % 10; b[2] = ':'; b[3] = '0'; b[4] = '0'; b[5] = 0;
          text(172, PY + 4, "ДЕНЬ", 2, W); num(208, PY + 4, day, 2, W);
          text(172, PY + 20, b, 2, W);
          if (cold) text(172, PY + 38, "ЗИМА", 2, RGB(150, 200, 250)); else text(172, PY + 38, "ТЕПЛО", 2, RGB(255, 200, 100)); }
    }
    /* story dialog */
    if (dlg) {
        rect(6, 34, 234, 276, RGB(30, 25, 20)); rect(6, 34, 234, 36, RGB(255, 210, 60)); rect(6, 274, 234, 276, RGB(255, 210, 60));
        rect(6, 34, 8, 276, RGB(255, 210, 60)); rect(232, 34, 234, 276, RGB(255, 210, 60));
        text(16, 46, ttl[dtext], 2, RGB(255, 225, 80));
        wrap(16, 72, txt[dtext], 2, W, 26, 14);
        text(16, 252, askreset ? "ОК - ДА" : "ОК - ДАЛЬШЕ", 2, RGB(120, 220, 120));
    }
    /* villagers screen */
    if (info) {
        char b[6]; i32 yy;
        rect(0, 0, SW, SH, RGB(35, 28, 22));
        b[0] = '0' + h / 10; b[1] = '0' + h % 10; b[2] = ':'; b[3] = '0'; b[4] = '0'; b[5] = 0;
        x = text(4, 4, "ДЕНЬ", 2, W); x = num(x + 6, 4, day, 2, W); text(x + 12, 4, b, 2, W);
        text(172, 4, "0-НОВАЯ", 2, RGB(150, 150, 150)); text(4, 20, "ЦЕЛЬ:", 2, RGB(255, 225, 80)); wrap(52, 20, goalt[chap], 2, W, 18, 12);
        if (!vn) text(4, 70, "НЕТ ЖИТЕЛЕЙ", 2, W);
        for (i = 0; i < vn; i++) {
            Vil *v = &vil[i]; yy = 50 + i * 33;
            text(4, yy, names[v->name], 2, W); text(84, yy, status(v), 2, RGB(255, 230, 80));
            { i32 k; for (k = 0; k < 4; k++) { icon(nic[k], 4 + k * 58, yy + 14); bar(4 + k * 58 + 10, yy + 15, 44, 7, v->need[k]); } }
        }
    }
}

static void frame_cb(VMINT tid) {
    i32 i;
    frame++; if (deny > 0) deny--; if (toast_t > 0) toast_t--;
    if (!dlg && !info) {
        tickc++; if (tickc % 60 == 0) hourly();
        if (tickc % 360 == 0) save_game();      /* autosave every 6 game hours (~18 s) */
        for (i = 0; i < vn; i++) move_vil(&vil[i]);
        check_story();
    }
    render();
    vm_graphic_flush_layer(&layer_h, 1);
}

static void key_cb(VMINT ev, VMINT key) {
    i32 t;
    if (ev != VM_KEY_EVENT_DOWN) return;
    if (key == VM_KEY_RIGHT_SOFTKEY) { vm_exit_app(); return; }
    if (dlg) {
        dlg = 0;
        if (askreset) { askreset = 0; if (key == VM_KEY_OK || key == VM_KEY_NUM5) reset(); return; }
        if (over) reset();
        return;
    }
    if (info) {
        info = 0;
        if (key == VM_KEY_NUM0) { askreset = 1; dtext = 7; dlg = 1; }
        return;
    }
    if (menu) {
        i32 b = -1;
        if (key == VM_KEY_NUM1) b = 0; else if (key == VM_KEY_NUM2) b = 1; else if (key == VM_KEY_NUM3) b = 2;
        else if (key == VM_KEY_NUM4) b = 3; else if (key == VM_KEY_NUM5) b = 4;
        if (b < 0) { menu = 0; return; }
        if (wood >= cw[b] && stone >= cs[b]) {
            wood -= cw[b]; stone -= cs[b]; map[cy][cx] = B_HOUSE + b; lv[cy][cx] = 1; menu = 0; recalc();
        } else deny = 12;
        return;
    }
    if (key == VM_KEY_LEFT_SOFTKEY) { info = 1; return; }
    if (key == VM_KEY_LEFT || key == VM_KEY_NUM4) { if (cx > 0) cx--; }
    else if (key == VM_KEY_RIGHT || key == VM_KEY_NUM6) { if (cx < MW - 1) cx++; }
    else if (key == VM_KEY_UP || key == VM_KEY_NUM2) { if (cy > 0) cy--; }
    else if (key == VM_KEY_DOWN || key == VM_KEY_NUM8) { if (cy < MH - 1) cy++; }
    else if (key == VM_KEY_OK || key == VM_KEY_NUM5) {
        t = map[cy][cx];
        if (t == T_GRASS || t == T_FLOWER) menu = 1;
        else if (t == T_TREE) { wood += 3; map[cy][cx] = T_GRASS; }
        else if (t == T_BUSH) { food += 2; map[cy][cx] = T_GRASS; }
        else if (t >= B_HOUSE && lv[cy][cx] < 3) {
            i32 l = lv[cy][cx];
            if (wood >= 15 * l && stone >= 8 * l && gold >= 6 * l) { wood -= 15 * l; stone -= 8 * l; gold -= 6 * l; lv[cy][cx]++; recalc(); }
            else deny = 12;
        }
    }
}

static void sysevt(VMINT ev, VMINT param) {
    switch (ev) {
    case VM_MSG_CREATE:
    case VM_MSG_ACTIVE:
        layer_h = vm_graphic_create_layer(0, 0, SW, SH, -1);
        fb = (u16 *)vm_graphic_get_layer_buffer(layer_h);
        if (timer_id < 0) timer_id = vm_create_timer_ex(50, frame_cb);
        break;
    case VM_MSG_PAINT:
        vm_graphic_flush_layer(&layer_h, 1);
        break;
    case VM_MSG_INACTIVE:
    case VM_MSG_QUIT:
        save_game();
        if (timer_id >= 0) { vm_delete_timer_ex(timer_id); timer_id = -1; }
        if (layer_h >= 0) { vm_graphic_delete_layer(layer_h); layer_h = -1; }
        break;
    }
}

void vm_main(void) {
    if (!load_game()) reset();
    vm_reg_sysevt_callback(sysevt);
    vm_reg_keyboard_callback(key_cb);
}
