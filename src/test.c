/* RAIL RUN - original 2.5D endless runner for MRE (240x320), software renderer, integer math only.
   Controls: LEFT/RIGHT (4/6) lane, UP (2) jump, DOWN (8) slide, OK (5) start, right softkey = exit. */
#include "vmsys.h"
#include "vmio.h"
#include "vmgraph.h"
#include "vmtimer.h"
#include "vmstdlib.h"

typedef unsigned short u16; typedef unsigned char u8; typedef unsigned int u32; typedef int i32;

#define SW 240
#define SH 320
#define HOR 110          /* horizon line */
#define ZMAX 255
#define FOC 40
#define LANEW 62
#define PZ 8             /* player depth */
#define NOBJ 48
#define RGB(r,g,b) ((u16)((((r)&0xF8)<<8)|(((g)&0xFC)<<3)|((b)>>3)))

static u16 *fb; static VMINT layer_h = -1, timer_id = -1;
static i32 tab[ZMAX + 2];

typedef struct { i32 z; u8 type, lane, alive; } Obj;   /* 0 low barrier, 1 overhead bar, 2 train, 3 coin */
static Obj obj[NOBJ];
static i32 state, dist, speed, score, coins, best, spawn_t, frame;
static i32 lane, px256, jy, vy, slide;
static u32 seed = 12345;

static i32 rnd(i32 n) { seed = seed * 1103515245u + 12345u; return (i32)((seed >> 16) % (u32)n); }
static i32 cz(i32 z) { return z < 0 ? 0 : (z > ZMAX ? ZMAX : z); }
static i32 sy(i32 z) { return HOR + (((SH - HOR) * tab[cz(z)]) >> 8); }
static i32 sc(i32 z, i32 v) { return (v * tab[cz(z)]) >> 8; }
static i32 sx(i32 wx, i32 z) { return 120 + ((wx * tab[cz(z)]) >> 8); }

static void rect(i32 x0, i32 y0, i32 x1, i32 y1, u16 c) {
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > SW) x1 = SW; if (y1 > SH) y1 = SH;
    for (; y0 < y1; y0++) { u16 *p = fb + y0 * SW + x0; i32 n = x1 - x0; while (n-- > 0) *p++ = c; }
}
/* horizontal-edged trapezoid, y0<y1 */
static void trap(i32 y0, i32 l0, i32 r0, i32 y1, i32 l1, i32 r1, u16 c) {
    i32 y, h = y1 - y0; if (h <= 0) return;
    for (y = y0; y < y1; y++) {
        i32 t = ((y - y0) << 8) / h;
        rect(l0 + (((l1 - l0) * t) >> 8), y, r0 + (((r1 - r0) * t) >> 8), y + 1, c);
    }
}
/* box: centre wx, depth z..z+len, heights h0..h1, half-width hw */
static void box(i32 wx, i32 z, i32 len, i32 h0, i32 h1, i32 hw, u16 cf, u16 ct) {
    i32 zf = z < 0 ? 0 : z, ze = z + len; if (zf > ZMAX) return; if (ze > ZMAX) ze = ZMAX;
    trap(sy(ze) - sc(ze, h1), sx(wx - hw, ze), sx(wx + hw, ze),
         sy(zf) - sc(zf, h1), sx(wx - hw, zf), sx(wx + hw, zf), ct);
    rect(sx(wx - hw, zf), sy(zf) - sc(zf, h1), sx(wx + hw, zf), sy(zf) - sc(zf, h0), cf);
}

/* ---- tiny 3x5 font ---- */
#define G(a,b,c,d,e) (u16)(((a)<<12)|((b)<<9)|((c)<<6)|((d)<<3)|(e))
static u16 glyph(char ch) {
    switch (ch) {
    case '0': return G(7,5,5,5,7); case '1': return G(2,6,2,2,7); case '2': return G(6,1,2,4,7);
    case '3': return G(6,1,2,1,6); case '4': return G(5,5,7,1,1); case '5': return G(7,4,6,1,6);
    case '6': return G(3,4,7,5,7); case '7': return G(7,1,2,2,2); case '8': return G(7,5,7,5,7);
    case '9': return G(7,5,7,1,6);
    case 'A': return G(2,5,7,5,5); case 'B': return G(6,5,6,5,6); case 'C': return G(3,4,4,4,3);
    case 'E': return G(7,4,6,4,7); case 'G': return G(3,4,5,5,3); case 'K': return G(5,5,6,5,5);
    case 'M': return G(5,7,7,5,5); case 'N': return G(7,5,5,5,5); case 'O': return G(2,5,5,5,2);
    case 'P': return G(6,5,6,4,4); case 'R': return G(6,5,6,5,5); case 'S': return G(3,4,2,1,6);
    case 'T': return G(7,2,2,2,2); case 'U': return G(5,5,5,5,7); case 'V': return G(5,5,5,5,2);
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
    char b[12]; i32 i = 11; b[i] = 0;
    if (v <= 0) b[--i] = '0';
    while (v > 0) { b[--i] = '0' + v % 10; v /= 10; }
    text(x, y, b + i, k, c);
}

/* ---- game ---- */
static void reset(void) {
    i32 i; for (i = 0; i < NOBJ; i++) obj[i].alive = 0;
    dist = 0; speed = 3; score = 0; coins = 0; spawn_t = 40; frame = 0;
    lane = 1; px256 = 256; jy = 0; vy = 0; slide = 0;
}
static void add(i32 type, i32 ln, i32 z) {
    i32 i; for (i = 0; i < NOBJ; i++) if (!obj[i].alive) { obj[i].alive = 1; obj[i].type = type; obj[i].lane = ln; obj[i].z = z; return; }
}
static void spawn_row(void) {
    i32 f = rnd(3), l, i, kind = rnd(4);
    for (l = 0; l < 3; l++) {
        if (l == f) { if (kind != 3) for (i = 0; i < 5; i++) add(3, l, ZMAX + i * 12); continue; }
        if (rnd(100) < 55) add(rnd(3) == 0 ? 2 : (rnd(2) ? 0 : 1), l, ZMAX);
    }
    if (kind == 3) add(1, f, ZMAX);                    /* overhead bar must be slid under */
}
static void update(void) {
    i32 i, target = lane * 256;
    frame++;
    if (state != 1) return;
    speed = 3 + dist / 900; if (speed > 7) speed = 7;
    dist += speed; score = dist / 10;
    if (px256 < target) { px256 += 64; if (px256 > target) px256 = target; }
    if (px256 > target) { px256 -= 64; if (px256 < target) px256 = target; }
    if (jy > 0 || vy > 0) { jy += vy; vy -= 1; if (jy <= 0) { jy = 0; vy = 0; } }
    if (slide > 0) slide--;
    spawn_t -= speed; if (spawn_t <= 0) { spawn_row(); spawn_t = 90 + rnd(50); }
    for (i = 0; i < NOBJ; i++) {
        Obj *o = &obj[i]; i32 len; if (!o->alive) continue;
        o->z -= speed; len = (o->type == 2) ? 60 : 6;
        if (o->z + len < -6) { o->alive = 0; continue; }
        if (o->lane == lane && o->z <= PZ + 3 && o->z + len >= PZ - 3) {
            if (o->type == 3) { o->alive = 0; coins++; }
            else if (o->type == 0 && jy < 24) state = 2;
            else if (o->type == 1 && !slide) state = 2;
            else if (o->type == 2) state = 2;
        }
    }
    if (state == 2 && score > best) best = score;
}

static void draw_player(void) {
    i32 x = 120 + ((((px256 - 256) * LANEW) >> 8) * tab[PZ] >> 8), base = sy(PZ), y0 = base - sc(PZ, jy);
    i32 s14 = sc(PZ, 14), step = (frame & 4) ? 3 : -3;
    rect(x - s14, base - 2, x + s14, base + 2, RGB(40, 90, 40));
    if (slide) {
        rect(x - sc(PZ, 16), y0 - sc(PZ, 18), x + sc(PZ, 16), y0, RGB(230, 110, 30));
        rect(x + sc(PZ, 6), y0 - sc(PZ, 26), x + sc(PZ, 18), y0 - sc(PZ, 16), RGB(250, 200, 160));
    } else {
        rect(x - sc(PZ, 9), y0 - sc(PZ, 16), x - sc(PZ, 2) + sc(PZ, step), y0, RGB(40, 50, 130));
        rect(x + sc(PZ, 2), y0 - sc(PZ, 16), x + sc(PZ, 9) - sc(PZ, step), y0, RGB(40, 50, 130));
        rect(x - sc(PZ, 11), y0 - sc(PZ, 36), x + sc(PZ, 11), y0 - sc(PZ, 16), RGB(230, 110, 30));
        rect(x - sc(PZ, 7), y0 - sc(PZ, 46), x + sc(PZ, 7), y0 - sc(PZ, 36), RGB(250, 200, 160));
        rect(x - sc(PZ, 8), y0 - sc(PZ, 52), x + sc(PZ, 8), y0 - sc(PZ, 46), RGB(200, 30, 40));
    }
}

static void render(void) {
    i32 z, y, i, n, idx[NOBJ], t;
    /* sky */
    for (y = 0; y < HOR; y++) rect(0, y, SW, y + 1, RGB(70 + y / 2, 140 + y / 3, 230));
    /* ground + road bands */
    for (z = ZMAX - 3; z >= 0; z -= 4) {
        i32 y1 = sy(z), y0 = sy(z + 4), par = ((z + dist) >> 5) & 1, rx0 = sx(-100, z), rx1 = sx(100, z), cw = sc(z, 8) + 1;
        rect(0, y0, SW, y1, par ? RGB(60, 150, 60) : RGB(50, 135, 50));
        rect(rx0 - cw, y0, rx1 + cw, y1, par ? RGB(210, 60, 60) : RGB(240, 240, 240));
        rect(rx0, y0, rx1, y1, par ? RGB(95, 95, 105) : RGB(80, 80, 90));
        if (par) {
            i32 w = 1 + sc(z, 2) / 2;
            rect(sx(-31, z) - w, y0, sx(-31, z) + w, y1, RGB(230, 230, 230));
            rect(sx(31, z) - w, y0, sx(31, z) + w, y1, RGB(230, 230, 230));
        }
    }
    /* buildings, far to near */
    for (i = 4; i >= 0; i--) {
        i32 id = i + dist / 56, bz = i * 56 - (dist % 56), h = 70 + (id * 37 % 5) * 25;
        u16 c = (id % 3 == 0) ? RGB(150, 110, 90) : (id % 3 == 1) ? RGB(110, 120, 150) : RGB(170, 160, 120);
        if (bz < 0) bz = 0;
        rect(sx(-215, bz), sy(bz) - sc(bz, h), sx(-115, bz), sy(bz), c);
        rect(sx(115, bz), sy(bz) - sc(bz, h), sx(215, bz), sy(bz), c);
        rect(sx(-215, bz), sy(bz) - sc(bz, h), sx(-115, bz), sy(bz) - sc(bz, h) + 2 + sc(bz, 4), RGB(60, 60, 70));
        rect(sx(115, bz), sy(bz) - sc(bz, h), sx(215, bz), sy(bz) - sc(bz, h) + 2 + sc(bz, 4), RGB(60, 60, 70));
    }
    /* objects, sorted far -> near */
    n = 0; for (i = 0; i < NOBJ; i++) if (obj[i].alive) idx[n++] = i;
    for (i = 1; i < n; i++) { t = idx[i]; z = i - 1; while (z >= 0 && obj[idx[z]].z < obj[t].z) { idx[z + 1] = idx[z]; z--; } idx[z + 1] = t; }
    {
        i32 pdone = 0;
        for (i = 0; i <= n; i++) {
            Obj *o; i32 wx;
            if (!pdone && (i == n || obj[idx[i]].z <= PZ)) { draw_player(); pdone = 1; }
            if (i == n) break;
            o = &obj[idx[i]]; wx = (o->lane - 1) * LANEW;
            if (o->z > ZMAX) continue;
            if (o->type == 0) box(wx, o->z, 6, 0, 22, 26, RGB(240, 180, 30), RGB(255, 220, 90));
            else if (o->type == 1) {
                box(wx - 26, o->z, 6, 0, 30, 3, RGB(180, 180, 190), RGB(220, 220, 230));
                box(wx + 26, o->z, 6, 0, 30, 3, RGB(180, 180, 190), RGB(220, 220, 230));
                box(wx, o->z, 6, 26, 40, 29, RGB(210, 40, 50), RGB(250, 90, 90));
            } else if (o->type == 2) {
                box(wx, o->z, 60, 4, 70, 27, RGB(50, 110, 190), RGB(110, 170, 240));
                if (o->z >= 0 && o->z < ZMAX) rect(sx(wx - 18, o->z), sy(o->z) - sc(o->z, 58), sx(wx + 18, o->z), sy(o->z) - sc(o->z, 40), RGB(190, 230, 255));
            } else {
                i32 r = sc(o->z, 7) + 1, cy = sy(o->z) - sc(o->z, 22);
                rect(sx(wx, o->z) - r, cy - r, sx(wx, o->z) + r, cy + r, RGB(255, 210, 40));
            }
        }
    }
    /* HUD */
    num(6, 6, score, 2, RGB(255, 255, 255));
    num(SW - 50, 6, coins, 2, RGB(255, 220, 60));
    if (state == 0) {
        text(60, 130, "RAIL RUN", 4, RGB(255, 255, 255));
        text(70, 200, "PRESS OK", 3, RGB(255, 230, 80));
    } else if (state == 2) {
        text(40, 130, "GAME OVER", 4, RGB(255, 80, 80));
        text(48, 180, "BEST", 3, RGB(255, 255, 255)); num(120, 180, best, 3, RGB(255, 255, 255));
        text(70, 220, "PRESS OK", 3, RGB(255, 230, 80));
    }
}

static void frame_cb(VMINT tid) {
    update(); render();
    vm_graphic_flush_layer(&layer_h, 1);
}

static VMINT key_cb(VMINT ev, VMINT key) {
    if (ev != VM_KEY_EVENT_DOWN) return 0;
    if (key == VM_KEY_RIGHT_SOFTKEY) { vm_exit_app(); return 0; }
    if (state != 1) { if (key == VM_KEY_OK || key == VM_KEY_NUM5) { reset(); state = 1; } return 0; }
    if ((key == VM_KEY_LEFT || key == VM_KEY_NUM4) && lane > 0) lane--;
    else if ((key == VM_KEY_RIGHT || key == VM_KEY_NUM6) && lane < 2) lane++;
    else if ((key == VM_KEY_UP || key == VM_KEY_NUM2) && jy == 0) { vy = 9; jy = 1; slide = 0; }
    else if (key == VM_KEY_DOWN || key == VM_KEY_NUM8) { slide = 14; if (jy > 0) vy = -9; }
    return 0;
}

static void sysevt(VMINT ev) {
    switch (ev) {
    case VM_MSG_CREATE:
    case VM_MSG_ACTIVE:
        layer_h = vm_graphic_create_layer(0, 0, SW, SH, -1);
        fb = (u16 *)vm_graphic_get_layer_buffer(layer_h);
        if (timer_id < 0) timer_id = vm_create_timer_ex(40, frame_cb);   /* ~25 fps */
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
    i32 z;
    for (z = 0; z <= ZMAX + 1; z++) tab[z] = (256 * FOC) / (FOC + z);
    state = 0; best = 0; reset();
    vm_reg_sysevt_callback(sysevt);
    vm_reg_keyboard_callback(key_cb);
}
