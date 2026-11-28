/* TINY VILLAGE - original village builder for MRE (240x320).
   Arrows/2468 move cursor, OK/5 act. Menu: keys 1-5 build. Left softkey cancels, right softkey exits. */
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
#define MH 11
#define MY 24
#define PY (MY + MH * TS)          /* bottom panel top = 288 */
#define RGB(r,g,b) ((u16)((((r)&0xF8)<<8)|(((g)&0xFC)<<3)|((b)>>3)))

enum { T_GRASS, T_TREE, T_BUSH, T_FLOWER, T_POND, B_HOUSE, B_FARM, B_SAW, B_QUARRY, B_MARKET };

static u16 *fb; static VMINT layer_h = -1, timer_id = -1;
static u8 map[MH][MW], lv[MH][MW];
static i32 wood, stone, food, gold, pop, cap, cx, cy, menu, frame, tickc, deny;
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

/* ---- 3x5 font (digits and slash) ---- */
#define G(a,b,c,d,e) (u16)(((a)<<12)|((b)<<9)|((c)<<6)|((d)<<3)|(e))
static u16 glyph(char ch) {
    switch (ch) {
    case '0': return G(7,5,5,5,7); case '1': return G(2,6,2,2,7); case '2': return G(6,1,2,4,7);
    case '3': return G(6,1,2,1,6); case '4': return G(5,5,7,1,1); case '5': return G(7,4,6,1,6);
    case '6': return G(3,4,7,5,7); case '7': return G(7,1,2,2,2); case '8': return G(7,5,7,5,7);
    case '9': return G(7,5,7,1,6); case '/': return G(1,1,2,4,4);
    default: return 0;
    }
}
static void text(i32 x, i32 y, const char *s, i32 k, u16 c) {
    for (; *s; s++, x += 4 * k) {
        u16 g = glyph(*s); i32 r, q;
        for (r = 0; r < 5; r++) for (q = 0; q < 3; q++)
            if (g & (1 << (14 - r * 3 - q))) rect(x + q * k, y + r * k, x + q * k + k, y + r * k + k, c);
    }
}
static void num(i32 x, i32 y, i32 v, i32 k, u16 c) {
    char b[14]; i32 i = 13; b[i] = 0;
    if (v <= 0) b[--i] = '0';
    while (v > 0) { b[--i] = '0' + v % 10; v /= 10; }
    text(x, y, b + i, k, c);
}

/* ---- icons 8x8 ---- */
static void icon(i32 i, i32 x, i32 y) {
    if (i == 0) { rect(x, y + 2, x + 8, y + 7, RGB(130, 85, 45)); rect(x + 6, y + 2, x + 8, y + 7, RGB(210, 170, 110)); }
    else if (i == 1) { rect(x + 1, y + 3, x + 8, y + 8, RGB(130, 130, 140)); rect(x + 2, y + 1, x + 6, y + 4, RGB(190, 190, 200)); }
    else if (i == 2) { rect(x + 1, y + 2, x + 7, y + 8, RGB(210, 40, 40)); rect(x + 3, y, x + 5, y + 2, RGB(60, 160, 60)); }
    else if (i == 3) { rect(x + 1, y + 1, x + 7, y + 7, RGB(250, 210, 40)); rect(x + 3, y + 3, x + 5, y + 5, RGB(220, 150, 20)); }
    else { rect(x + 2, y, x + 6, y + 3, RGB(240, 190, 150)); rect(x + 1, y + 3, x + 7, y + 8, RGB(60, 90, 200)); }
}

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

/* ---- villagers ---- */
#define MAXV 8
typedef struct { i32 px, py, tx, ty, wait, mv; u16 shirt, hair; } Vil;
static Vil vil[MAXV]; static i32 vn;
static const u16 shirts[MAXV] = { RGB(60,90,200), RGB(200,60,60), RGB(230,180,50), RGB(150,70,170), RGB(50,160,120), RGB(220,120,60), RGB(80,80,90), RGB(200,100,150) };
static const u16 hairs[4] = { RGB(60,40,25), RGB(30,30,30), RGB(190,140,60), RGB(150,60,30) };

static i32 walkable(i32 x, i32 y) {
    i32 t; if (x < 0 || y < 0 || x >= MW || y >= MH) return 0;
    t = map[y][x]; return t == T_GRASS || t == T_FLOWER;
}
static void spawn_vil(void) {
    i32 tries, x, y; Vil *v;
    for (tries = 0; tries < 40; tries++) {
        x = rnd(MW); y = rnd(MH);
        if (walkable(x, y)) {
            v = &vil[vn]; v->tx = x; v->ty = y; v->px = x * TS + 12; v->py = MY + y * TS + 18;
            v->wait = rnd(30); v->mv = 0; v->shirt = shirts[vn]; v->hair = hairs[rnd(4)]; vn++; return;
        }
    }
}
static void move_vil(Vil *v) {
    static const i32 dx[4] = {1, 0, -1, 0}, dy[4] = {0, 1, 0, -1};
    i32 gx = v->tx * TS + 12, gy = MY + v->ty * TS + 18;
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
    rect(x - 4, y - 1, x + 5, y + 1, RGB(60, 125, 50));
    rect(x - 2, y - 4, x, y - a, RGB(70, 55, 45)); rect(x + 1, y - 4, x + 3, y - (1 - a) * (v->mv ? 1 : 0), RGB(70, 55, 45));
    rect(x - 3, y - 9, x + 4, y - 4, v->shirt);
    rect(x - 4, y - 9 + a, x - 3, y - 5 + a, RGB(240, 190, 150)); rect(x + 4, y - 9 + (1 - a), x + 5, y - 5 + (1 - a), RGB(240, 190, 150));
    rect(x - 2, y - 13, x + 3, y - 9, RGB(240, 190, 150));
    rect(x - 2, y - 14, x + 3, y - 12, v->hair);
    rect(x - 1, y - 11, x, y - 10, RGB(30, 30, 40)); rect(x + 1, y - 11, x + 2, y - 10, RGB(30, 30, 40));
}

/* ---- economy ---- */
static void recalc(void) {
    i32 x, y; cap = 2;
    for (y = 0; y < MH; y++) for (x = 0; x < MW; x++) if (map[y][x] == B_HOUSE) cap += 2 * lv[y][x];
}
static void economy(void) {
    i32 x, y;
    for (y = 0; y < MH; y++) for (x = 0; x < MW; x++) {
        i32 t = map[y][x], l = lv[y][x];
        if (t == B_FARM) food += 2 * l;
        else if (t == B_SAW) wood += 2 * l;
        else if (t == B_QUARRY) stone += l;
        else if (t == B_MARKET && food >= 2) { food -= 1; gold += 2 * l; }
    }
    food -= (pop + 1) / 2;
    if (food < 0) { food = 0; if (pop > 1 && (tickc & 3) == 0) pop--; }
    else if (pop < cap && food >= 4) { pop++; food -= 2; }
    if (food > 9999) food = 9999; if (wood > 9999) wood = 9999; if (stone > 9999) stone = 9999; if (gold > 9999) gold = 9999;
    while (vn < pop && vn < MAXV) { i32 before = vn; spawn_vil(); if (vn == before) break; }
    while (vn > pop && vn > 0) vn--;
}

static void reset(void) {
    i32 x, y;
    for (y = 0; y < MH; y++) for (x = 0; x < MW; x++) {
        i32 r = rnd(100); lv[y][x] = 0;
        map[y][x] = r < 14 ? T_TREE : r < 21 ? T_BUSH : r < 30 ? T_FLOWER : r < 33 ? T_POND : T_GRASS;
    }
    for (y = 4; y <= 6; y++) for (x = 3; x <= 6; x++) map[y][x] = T_GRASS;
    map[5][4] = B_HOUSE; lv[5][4] = 1; map[5][6] = B_FARM; lv[5][6] = 1;
    wood = 30; stone = 10; food = 10; gold = 0; pop = 2; cx = 5; cy = 5; menu = 0; vn = 0; frame = 0; tickc = 0; deny = 0;
    recalc(); spawn_vil(); spawn_vil();
}

/* ---- render ---- */
static void panel_cost(i32 x, i32 w, i32 s, i32 g) {
    if (w) { icon(0, x, PY + 12); num(x + 10, PY + 13, w, 1, RGB(255, 255, 255)); x += 36; }
    if (s) { icon(1, x, PY + 12); num(x + 10, PY + 13, s, 1, RGB(255, 255, 255)); x += 36; }
    if (g) { icon(3, x, PY + 12); num(x + 10, PY + 13, g, 1, RGB(255, 255, 255)); }
}
static void render(void) {
    i32 x, y, i; u16 bg = deny > 0 ? RGB(130, 40, 40) : RGB(50, 40, 30);
    rect(0, 0, SW, MY, RGB(50, 40, 30));
    icon(0, 3, 8);   num(13, 7, wood, 2, RGB(255, 255, 255));
    icon(1, 51, 8);  num(61, 7, stone, 2, RGB(255, 255, 255));
    icon(2, 99, 8);  num(109, 7, food, 2, RGB(255, 255, 255));
    icon(3, 147, 8); num(157, 7, gold, 2, RGB(255, 255, 255));
    icon(4, 195, 8); { char b[2] = "/"; num(205, 10, pop, 1, RGB(255, 255, 255)); text(205 + 4 * (pop >= 10 ? 2 : 1), 10, b, 1, RGB(255, 255, 255)); num(205 + 4 * (pop >= 10 ? 3 : 2), 10, cap, 1, RGB(255, 255, 255)); }
    for (y = 0; y < MH; y++) for (x = 0; x < MW; x++) draw_tile(x, y);
    for (i = 0; i < vn; i++) draw_vil(&vil[i]);
    { u16 cc = ((frame >> 3) & 1) ? RGB(255, 240, 80) : RGB(255, 255, 255); i32 px = cx * TS, py = MY + cy * TS;
      rect(px, py, px + TS, py + 2, cc); rect(px, py + TS - 2, px + TS, py + TS, cc);
      rect(px, py, px + 2, py + TS, cc); rect(px + TS - 2, py, px + TS, py + TS, cc); }
    rect(0, PY, SW, SH, bg);
    if (menu) {
        for (i = 0; i < 5; i++) {
            i32 sx = i * 48;
            rect(sx + 2, PY + 4, sx + 26, PY + 28, RGB(82, 160, 64));
            draw_bld(B_HOUSE + i, sx + 2, PY + 4);
            icon(0, sx + 28, PY + 4);  num(sx + 37, PY + 5, cw[i], 1, RGB(255, 255, 255));
            icon(1, sx + 28, PY + 14); num(sx + 37, PY + 15, cs[i], 1, RGB(255, 255, 255));
            num(sx + 30, PY + 24, i + 1, 1, RGB(255, 230, 80));
        }
    } else {
        i32 t = map[cy][cx];
        if (t >= B_HOUSE) {
            i32 l = lv[cy][cx];
            rect(4, PY + 4, 28, PY + 28, RGB(82, 160, 64)); draw_bld(t, 4, PY + 4);
            for (i = 0; i < l; i++) rect(34 + i * 6, PY + 4, 38 + i * 6, PY + 8, RGB(255, 225, 60));
            if (l < 3) { rect(120, PY + 12, 132, PY + 14, RGB(255, 230, 80)); rect(125, PY + 7, 127, PY + 19, RGB(255, 230, 80)); panel_cost(140, 15 * l, 8 * l, 6 * l); }
        } else if (t == T_GRASS || t == T_FLOWER) {
            rect(104, PY + 14, 136, PY + 18, RGB(255, 230, 80)); rect(118, PY + 4, 122, PY + 28, RGB(255, 230, 80));
        }
    }
}

static void frame_cb(VMINT tid) {
    i32 i;
    frame++; if (deny > 0) deny--;
    if (++tickc % 60 == 0) economy();
    for (i = 0; i < vn; i++) move_vil(&vil[i]);
    render();
    vm_graphic_flush_layer(&layer_h, 1);
}

static void key_cb(VMINT ev, VMINT key) {
    i32 t;
    if (ev != VM_KEY_EVENT_DOWN) return;
    if (key == VM_KEY_RIGHT_SOFTKEY) { vm_exit_app(); return; }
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
        if (timer_id >= 0) { vm_delete_timer_ex(timer_id); timer_id = -1; }
        if (layer_h >= 0) { vm_graphic_delete_layer(layer_h); layer_h = -1; }
        break;
    }
}

void vm_main(void) {
    reset();
    vm_reg_sysevt_callback(sysevt);
    vm_reg_keyboard_callback(key_cb);
}
