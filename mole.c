/*
 * mole.c —— 打地鼠的画面和规则都在这儿。
 *   · 背景（天空、太阳、云、草地、小花）画一次存起来，每帧直接贴
 *   · 地鼠、洞、锤子是每帧现画的
 *   · 分数、时间、开始/结束的字放在 Scene_Text 里（文字单独画在正常尺寸上才清楚）
 */
#include "game.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

#define HORIZON 200          /* 地平线在哪一行 */

#define HOLE_RX 100          /* 洞口椭圆横向半径 */
#define HOLE_RY 44           /* 洞口椭圆纵向半径 */

#define IMPACT_MS 280        /* 砸下去那团特效持续多久 */

/* ===== 颜色：想换画风，改这里 ===== */
#define C_SKY_TOP  RGB(170, 226, 255)
#define C_SKY_BOT  RGB(240, 252, 255)
#define C_SUN      RGB(255, 221, 108)
#define C_SUN_HALO RGB(255, 245, 190)
#define C_CLOUD    RGB(255, 255, 255)
#define C_CLOUD_SH RGB(214, 236, 250)
#define C_GRASS    RGB(160, 222, 116)
#define C_GRASS_D  RGB(126, 200, 84)
#define C_GRASS_L  RGB(190, 238, 148)
#define C_BUSH     RGB(126, 198, 86)
#define C_SOIL     RGB(208, 168, 118)
#define C_SOIL_D   RGB(168, 126, 80)
#define C_HOLE     RGB(74, 50, 31)
#define C_HOLE_D   RGB(48, 31, 18)
#define C_MOLE     RGB(176, 128, 87)
#define C_MOLE_D   RGB(138, 96, 62)
#define C_BELLY    RGB(255, 233, 204)
#define C_EAR      RGB(247, 178, 195)
#define C_NOSE     RGB(245, 140, 160)
#define C_BLUSH    RGB(255, 184, 203)
#define C_EYE      RGB(58, 38, 24)
#define C_WOOD     RGB(247, 190, 106)     /* 锤头的木头色，比土黄更亮更橙，才不会跟土混在一起 */
#define C_WOOD_D   RGB(206, 142, 58)
#define C_WOOD_L   RGB(255, 236, 190)
#define C_WOOD_E   RGB(122, 76, 30)       /* 锤子外圈那圈深边，压住底色 */
#define C_STAR     RGB(255, 216, 77)

static HBITMAP bg_bmp;
static HDC     bg_dc;
static HBITMAP bg_old;

static unsigned int g_seed = 20261126u;   /* 固定种子：背景每次长得一样 */

static int rnd(int n)
{
    g_seed = g_seed * 1103515245u + 12345u;
    if (n <= 1) return 0;
    return (int)((g_seed >> 16) % (unsigned)n);
}

/* ================= 画图小工具 ================= */

static void cset(HDC dc)
{
    SetMapMode(dc, MM_ANISOTROPIC);
    SetWindowExtEx(dc, WIN_W, WIN_H, NULL);
    SetViewportExtEx(dc, WIN_W * SS, WIN_H * SS, NULL);
}

static void ell(HDC dc, int cx, int cy, int rx, int ry, COLORREF c)
{
    HBRUSH br = CreateSolidBrush(c);
    HBRUSH ob = (HBRUSH)SelectObject(dc, br);
    HPEN   op = (HPEN)SelectObject(dc, GetStockObject(NULL_PEN));
    Ellipse(dc, cx - rx, cy - ry, cx + rx, cy + ry);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(br);
}

static void ell2(HDC dc, int cx, int cy, int rx, int ry, COLORREF fill, COLORREF edge, int pw)
{
    HBRUSH br = CreateSolidBrush(fill);
    HPEN   pn = CreatePen(PS_SOLID, pw, edge);
    HBRUSH ob = (HBRUSH)SelectObject(dc, br);
    HPEN   op = (HPEN)SelectObject(dc, pn);
    Ellipse(dc, cx - rx, cy - ry, cx + rx, cy + ry);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(br);
    DeleteObject(pn);
}

static void box(HDC dc, int x, int y, int w, int h, COLORREF c)
{
    RECT r;
    HBRUSH br = CreateSolidBrush(c);
    r.left = x; r.top = y; r.right = x + w; r.bottom = y + h;
    FillRect(dc, &r, br);
    DeleteObject(br);
}

static void rbox(HDC dc, int x, int y, int w, int h, int rad, COLORREF fill, COLORREF edge, int pw)
{
    HBRUSH br = CreateSolidBrush(fill);
    HPEN   pn = CreatePen(PS_SOLID, pw, edge);
    HBRUSH ob = (HBRUSH)SelectObject(dc, br);
    HPEN   op = (HPEN)SelectObject(dc, pn);
    RoundRect(dc, x, y, x + w, y + h, rad, rad);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(br);
    DeleteObject(pn);
}

static void line2(HDC dc, int x1, int y1, int x2, int y2, COLORREF c, int pw)
{
    HPEN pn = CreatePen(PS_SOLID, pw, c);
    HPEN op = (HPEN)SelectObject(dc, pn);
    MoveToEx(dc, x1, y1, NULL);
    LineTo(dc, x2, y2);
    SelectObject(dc, op);
    DeleteObject(pn);
}

/* ================= 背景 ================= */

static void draw_sky(HDC dc)
{
    int y;
    for (y = 0; y < HORIZON; y += 2) {
        int r = (GetRValue(C_SKY_TOP) * (HORIZON - y) + GetRValue(C_SKY_BOT) * y) / HORIZON;
        int g = (GetGValue(C_SKY_TOP) * (HORIZON - y) + GetGValue(C_SKY_BOT) * y) / HORIZON;
        int b = (GetBValue(C_SKY_TOP) * (HORIZON - y) + GetBValue(C_SKY_BOT) * y) / HORIZON;
        box(dc, 0, y, WIN_W, 2, RGB(r, g, b));
    }
}

static void draw_sun(HDC dc)
{
    int sx = 400, sy = 152, r = 42, i;
    int dx[8] = {0, 34, 48, 34, 0, -34, -48, -34};
    int dy[8] = {-48, -34, 0, 34, 48, 34, 0, -34};

    for (i = 3; i >= 1; i--) {
        ell(dc, sx, sy, r + i * 9, r + i * 9, C_SUN_HALO);
    }
    for (i = 0; i < 8; i++) {
        line2(dc, sx + dx[i] * (r + 4) / 48, sy + dy[i] * (r + 4) / 48,
              sx + dx[i] * (r + 20) / 48, sy + dy[i] * (r + 20) / 48, C_SUN, 5);
    }
    ell2(dc, sx, sy, r, r, C_SUN, RGB(246, 200, 84), 3);
    /* 笑脸 */
    ell(dc, sx - 14, sy - 6, 5, 6, RGB(226, 160, 60));
    ell(dc, sx + 14, sy - 6, 5, 6, RGB(226, 160, 60));
    {
        HBRUSH br = (HBRUSH)GetStockObject(NULL_BRUSH);
        HPEN pn = CreatePen(PS_SOLID, 4, RGB(226, 160, 60));
        HBRUSH ob = (HBRUSH)SelectObject(dc, br);
        HPEN op = (HPEN)SelectObject(dc, pn);
        Arc(dc, sx - 16, sy - 4, sx + 16, sy + 20, sx - 16, sy + 8, sx + 16, sy + 8);
        SelectObject(dc, ob);
        SelectObject(dc, op);
        DeleteObject(pn);
    }
}

static void draw_bird(HDC dc, int x, int y, int s)
{
    line2(dc, x - 10 * s / 100, y, x - 3 * s / 100, y - 6 * s / 100, RGB(120, 160, 190), 3);
    line2(dc, x - 3 * s / 100, y - 6 * s / 100, x + 4 * s / 100, y, RGB(120, 160, 190), 3);
    line2(dc, x + 4 * s / 100, y, x + 11 * s / 100, y - 6 * s / 100, RGB(120, 160, 190), 3);
}

static void draw_cloud(HDC dc, int x, int y, int s)
{
    ell(dc, x, y + 10, 70 * s / 100, 26 * s / 100, C_CLOUD_SH);
    ell(dc, x - 34, y, 34 * s / 100, 30 * s / 100, C_CLOUD);
    ell(dc, x + 2, y - 16, 42 * s / 100, 38 * s / 100, C_CLOUD);
    ell(dc, x + 40, y + 2, 30 * s / 100, 26 * s / 100, C_CLOUD);
    ell(dc, x - 8, y + 4, 52 * s / 100, 26 * s / 100, C_CLOUD);
}

static void draw_grass(HDC dc)
{
    int i;

    box(dc, 0, HORIZON, WIN_W, WIN_H - HORIZON, C_GRASS);

    /* 远处一层起伏的小山包：画圆的顶，再把下半截用草地色盖掉 */
    for (i = -1; i < 9; i++) {
        ell(dc, i * 110 + 40, HORIZON + 18, 78, 32, C_BUSH);
    }
    box(dc, 0, HORIZON + 22, WIN_W, WIN_H - HORIZON - 22, C_GRASS);

    /* 深浅两层大斑块，让草地不呆板 */
    for (i = 0; i < 14; i++) {
        int x = rnd(WIN_W + 200) - 100;
        int y = HORIZON + 40 + rnd(WIN_H - HORIZON - 60);
        ell(dc, x, y, 70 + rnd(60), 26 + rnd(18), C_GRASS_L);
    }
    for (i = 0; i < 10; i++) {
        int x = rnd(WIN_W + 200) - 100;
        int y = HORIZON + 50 + rnd(WIN_H - HORIZON - 60);
        ell(dc, x, y, 60 + rnd(50), 22 + rnd(14), C_GRASS_D);
    }

    /* 小草叶 */
    for (i = 0; i < 190; i++) {
        int x = rnd(WIN_W);
        int y = HORIZON + 20 + rnd(WIN_H - HORIZON - 20);
        int h = 6 + rnd(12);
        POINT p[3];
        HBRUSH br = CreateSolidBrush(rnd(2) ? C_GRASS_D : C_GRASS_L);
        HBRUSH ob = (HBRUSH)SelectObject(dc, br);
        HPEN   op = (HPEN)SelectObject(dc, GetStockObject(NULL_PEN));
        p[0].x = x;     p[0].y = y;
        p[1].x = x + 4; p[1].y = y - h;
        p[2].x = x + 8; p[2].y = y;
        Polygon(dc, p, 3);
        SelectObject(dc, ob);
        SelectObject(dc, op);
        DeleteObject(br);
    }

    /* 小石子 */
    for (i = 0; i < 14; i++) {
        int x = 20 + rnd(WIN_W - 40);
        int y = HORIZON + 30 + rnd(WIN_H - HORIZON - 50);
        ell(dc, x, y, 7 + rnd(5), 5 + rnd(3), RGB(206, 214, 198));
    }

    /* 小花：白 / 粉 / 黄三种 */
    for (i = 0; i < 26; i++) {
        int x = 24 + rnd(WIN_W - 48);
        int y = HORIZON + 24 + rnd(WIN_H - HORIZON - 40);
        COLORREF petal = (i % 3 == 0) ? RGB(255, 255, 255)
                       : (i % 3 == 1) ? RGB(255, 190, 213) : RGB(255, 232, 140);
        int k;
        for (k = 0; k < 5; k++) {
            int px[5] = {0, 8, 5, -5, -8};
            int py[5] = {-9, -3, 8, 8, -3};
            ell(dc, x + px[k], y + py[k], 6, 6, petal);
        }
        ell(dc, x, y, 4, 4, RGB(255, 198, 74));
    }
}

void Scene_Init(void)
{
    HDC screen = GetDC(NULL);

    bg_dc  = CreateCompatibleDC(screen);
    bg_bmp = CreateCompatibleBitmap(screen, WIN_W * SS, WIN_H * SS);
    bg_old = (HBITMAP)SelectObject(bg_dc, bg_bmp);
    ReleaseDC(NULL, screen);

    SaveDC(bg_dc);
    cset(bg_dc);
    g_seed = 20261126u;
    draw_sky(bg_dc);
    draw_sun(bg_dc);
    draw_cloud(bg_dc, 132, 132, 96);
    draw_cloud(bg_dc, 674, 126, 78);
    draw_bird(bg_dc, 246, 92, 110);
    draw_bird(bg_dc, 556, 78, 88);
    draw_grass(bg_dc);
    RestoreDC(bg_dc, -1);
}

void Scene_Cleanup(void)
{
    if (bg_dc) {
        SelectObject(bg_dc, bg_old);
        DeleteObject(bg_bmp);
        DeleteDC(bg_dc);
        bg_dc = NULL;
    }
}

/* ================= 洞和地鼠 ================= */

void Hole_Pos(int i, int *x, int *y)
{
    /* 九个洞故意歪着摆：同一行高低不齐，行与行之间左右也错开，
       没有一条直线可循，眼睛得自己找，难度自然就上来了。
       位置是写死的（不是每局乱跳），不然玩家会记不住。 */
    static const int hx[HOLE_N] = { 152, 404, 664,
                                    262, 516, 684,
                                    142, 392, 648 };
    static const int hy[HOLE_N] = { 300, 318, 288,
                                    438, 446, 420,
                                    556, 572, 578 };
    if (i < 0) i = 0;
    if (i >= HOLE_N) i = HOLE_N - 1;
    *x = hx[i];
    *y = hy[i];
}

/* 地鼠脚底在哪个 y：t=100 全露出来，t=0 全缩回去 */
static int mole_foot(int cy, int t)
{
    return cy + 20 + (100 - t) * 12 / 10;
}

static void draw_hole_back(HDC dc, int cx, int cy)
{
    /* 洞口周围一圈松土 */
    ell2(dc, cx, cy + 4, HOLE_RX + 20, HOLE_RY + 16, C_SOIL, C_SOIL_D, 4);
    ell2(dc, cx, cy, HOLE_RX, HOLE_RY, C_HOLE, C_HOLE_D, 4);
    /* 洞里上沿再压一层深色，看着有深度 */
    ell(dc, cx, cy - 4, HOLE_RX - 10, HOLE_RY - 8, C_HOLE_D);
    ell(dc, cx, cy + 2, HOLE_RX - 12, HOLE_RY - 6, C_HOLE);
}

static void draw_hole_front(HDC dc, int cx, int cy)
{
    /* 洞口前沿：椭圆的下半截里再切掉上面一截，只留一条土的厚度，
       这样洞看起来是"凹"下去的，不是一只碗 */
    HRGN r1 = CreateEllipticRgn(cx - HOLE_RX, cy - HOLE_RY, cx + HOLE_RX, cy + HOLE_RY);
    HRGN r2 = CreateRectRgn(cx - HOLE_RX - 6, cy + 14, cx + HOLE_RX + 6, cy + HOLE_RY + 6);
    HBRUSH br;

    CombineRgn(r1, r1, r2, RGN_AND);
    br = CreateSolidBrush(C_SOIL);
    FillRgn(dc, r1, br);
    DeleteObject(br);
    DeleteObject(r2);
    DeleteObject(r1);
}

static void draw_star(HDC dc, int cx, int cy, int r, COLORREF c)
{
    POINT p[8];
    int i;
    int ox[8] = {0, 4, 14, 4, 0, -4, -14, -4};
    int oy[8] = {-14, -4, 0, 4, 14, 4, 0, -4};
    for (i = 0; i < 8; i++) {
        p[i].x = cx + ox[i] * r / 14;
        p[i].y = cy + oy[i] * r / 14;
    }
    {
        HBRUSH br = CreateSolidBrush(c);
        HPEN   pn = CreatePen(PS_SOLID, 2, RGB(232, 168, 58));
        HBRUSH ob = (HBRUSH)SelectObject(dc, br);
        HPEN   op = (HPEN)SelectObject(dc, pn);
        Polygon(dc, p, 8);
        SelectObject(dc, ob);
        SelectObject(dc, op);
        DeleteObject(br);
        DeleteObject(pn);
    }
}

/* 画一只地鼠。cy 是它所在洞的中心，t 是冒出进度 */
static void draw_mole(HDC dc, int cx, int cy, int t, int state, int timer)
{
    int foot = mole_foot(cy, t);
    int bh = 126, bw = 112;
    int top = foot - bh;
    int eye_x = 26;
    int eye_y = top + 58;
    int dizzy = (state == M_HIT);

    if (state == M_HIT) {
        /* 被打中：往下缩一点，跟弹簧似的一沉 */
        foot += 8;
        top  += 8;
        eye_y = top + 58;
    }

    /* 手（画在身子后面一点点） */
    ell2(dc, cx - 54, foot - 44, 17, 17, C_MOLE, C_MOLE_D, 3);
    ell2(dc, cx + 54, foot - 44, 17, 17, C_MOLE, C_MOLE_D, 3);

    /* 耳朵 */
    ell2(dc, cx - 40, top + 14, 21, 21, C_MOLE, C_MOLE_D, 3);
    ell2(dc, cx + 40, top + 14, 21, 21, C_MOLE, C_MOLE_D, 3);
    ell(dc, cx - 40, top + 14, 11, 11, C_EAR);
    ell(dc, cx + 40, top + 14, 11, 11, C_EAR);

    /* 身体 */
    ell2(dc, cx, foot - bh / 2, bw / 2, bh / 2, C_MOLE, C_MOLE_D, 4);

    /* 肚皮 */
    ell(dc, cx, foot - bh / 2 + 22, 38, 40, C_BELLY);

    /* 腮红 */
    ell(dc, cx - 50, top + 84, 15, 10, C_BLUSH);
    ell(dc, cx + 50, top + 84, 15, 10, C_BLUSH);

    /* 眼睛 */
    if (dizzy) {
        line2(dc, cx - eye_x - 10, eye_y - 10, cx - eye_x + 10, eye_y + 10, C_EYE, 5);
        line2(dc, cx - eye_x + 10, eye_y - 10, cx - eye_x - 10, eye_y + 10, C_EYE, 5);
        line2(dc, cx + eye_x - 10, eye_y - 10, cx + eye_x + 10, eye_y + 10, C_EYE, 5);
        line2(dc, cx + eye_x + 10, eye_y - 10, cx + eye_x - 10, eye_y + 10, C_EYE, 5);
    } else {
        ell(dc, cx - eye_x, eye_y, 14, 16, C_EYE);
        ell(dc, cx + eye_x, eye_y, 14, 16, C_EYE);
        ell(dc, cx - eye_x - 4, eye_y - 6, 6, 6, RGB(255, 255, 255));
        ell(dc, cx + eye_x - 4, eye_y - 6, 6, 6, RGB(255, 255, 255));
        ell(dc, cx - eye_x + 6, eye_y + 7, 3, 3, RGB(255, 255, 255));
        ell(dc, cx + eye_x + 6, eye_y + 7, 3, 3, RGB(255, 255, 255));
    }

    /* 鼻子 */
    ell2(dc, cx, top + 88, 14, 10, C_NOSE, RGB(224, 112, 134), 3);
    ell(dc, cx - 5, top + 88, 2, 2, RGB(190, 90, 110));
    ell(dc, cx + 5, top + 88, 2, 2, RGB(190, 90, 110));

    /* 嘴和门牙 */
    if (dizzy) {
        HBRUSH br = (HBRUSH)GetStockObject(NULL_BRUSH);
        HPEN   pn = CreatePen(PS_SOLID, 4, RGB(120, 74, 42));
        HBRUSH ob = (HBRUSH)SelectObject(dc, br);
        HPEN   op = (HPEN)SelectObject(dc, pn);
        Ellipse(dc, cx - 10, top + 100, cx + 10, top + 118);
        SelectObject(dc, ob);
        SelectObject(dc, op);
        DeleteObject(pn);
    } else {
        rbox(dc, cx - 11, top + 98, 10, 13, 4, RGB(255, 255, 255), RGB(214, 178, 148), 2);
        rbox(dc, cx + 1, top + 98, 10, 13, 4, RGB(255, 255, 255), RGB(214, 178, 148), 2);
    }

    /* 胡须 */
    line2(dc, cx - 40, top + 78, cx - 70, top + 70, RGB(150, 108, 74), 2);
    line2(dc, cx - 40, top + 90, cx - 70, top + 94, RGB(150, 108, 74), 2);
    line2(dc, cx + 40, top + 78, cx + 70, top + 70, RGB(150, 108, 74), 2);
    line2(dc, cx + 40, top + 90, cx + 70, top + 94, RGB(150, 108, 74), 2);

    /* 转晕的星星 */
    if (dizzy) {
        int k = (timer / 70) % 8;
        int sx[8] = {0, 34, 48, 34, 0, -34, -48, -34};
        int sy[8] = {-48, -34, 0, 34, 48, 34, 0, -34};
        int j;
        for (j = 0; j < 3; j++) {
            int idx = (k + j * 3) % 8;
            draw_star(dc, cx + sx[idx] * 44 / 48, top - 12 + sy[idx] * 44 / 48, 12, C_STAR);
        }
    }
}

/* ================= 锤子 ================= */

#define SWING_MS   200       /* 一锤从抬到砸一共多少毫秒 */
#define SWING_DOWN 76        /* 动画剩这么多毫秒时，锤子正好砸到底 */

/* 把一个点绕原点转 deg 度（屏幕坐标 y 朝下，正角度看着是顺时针） */
static void rotp(int *x, int *y, int deg)
{
    double a = deg * 3.14159265358979 / 180.0;
    double c = cos(a), s = sin(a);
    double nx = *x * c - *y * s;
    double ny = *x * s + *y * c;
    *x = (int)(nx >= 0 ? nx + 0.5 : nx - 0.5);
    *y = (int)(ny >= 0 ? ny + 0.5 : ny - 0.5);
}

static void poly(HDC dc, POINT *p, int n, COLORREF fill, COLORREF edge, int pw)
{
    HBRUSH br = CreateSolidBrush(fill);
    HPEN   pn = CreatePen(PS_SOLID, pw, edge);
    HBRUSH ob = (HBRUSH)SelectObject(dc, br);
    HPEN   op = (HPEN)SelectObject(dc, pn);
    Polygon(dc, p, n);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(br);
    DeleteObject(pn);
}

static void off_pts(POINT *p, int n, int dx, int dy)
{
    int i;
    for (i = 0; i < n; i++) { p[i].x += dx; p[i].y += dy; }
}

/* 圆角矩形拆成一圈点，顺手转 deg 度 */
static int rrect_pts(POINT *p, int x, int y, int w, int h, int r, int deg)
{
    int ccx[4], ccy[4], a0[4];
    int i, k, n = 0;
    if (w < 4) w = 4;
    if (h < 4) h = 4;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    ccx[0] = x + r;     ccy[0] = y + r;     a0[0] = 180;
    ccx[1] = x + w - r; ccy[1] = y + r;     a0[1] = 270;
    ccx[2] = x + w - r; ccy[2] = y + h - r; a0[2] = 0;
    ccx[3] = x + r;     ccy[3] = y + h - r; a0[3] = 90;
    for (i = 0; i < 4; i++) {
        for (k = 0; k <= 4; k++) {
            double a = (a0[i] + k * 22.5) * 3.14159265358979 / 180.0;
            int px = ccx[i] + (int)(cos(a) * r + (cos(a) >= 0 ? 0.5 : -0.5));
            int py = ccy[i] + (int)(sin(a) * r + (sin(a) >= 0 ? 0.5 : -0.5));
            rotp(&px, &py, deg);
            p[n].x = px; p[n].y = py; n++;
        }
    }
    return n;
}

/* 一根粗木棍的四个角，顺手转 deg 度 */
static void seg_pts(POINT *p, int x1, int y1, int x2, int y2, int hw, int deg)
{
    double dx = x2 - x1, dy = y2 - y1;
    double len = sqrt(dx * dx + dy * dy);
    double ux, uy;
    int i;
    if (len < 1) len = 1;
    ux = -dy / len * hw;
    uy =  dx / len * hw;
    p[0].x = (int)(x1 + ux); p[0].y = (int)(y1 + uy);
    p[1].x = (int)(x2 + ux); p[1].y = (int)(y2 + uy);
    p[2].x = (int)(x2 - ux); p[2].y = (int)(y2 - uy);
    p[3].x = (int)(x1 - ux); p[3].y = (int)(y1 - uy);
    for (i = 0; i < 4; i++) {
        int px = (int)p[i].x, py = (int)p[i].y;
        rotp(&px, &py, deg);
        p[i].x = px;
        p[i].y = py;
    }
}

/* 锤子举起来多少：0 = 贴着手砸到底，100 = 抡到最高 */
static int swing_raise(int swing)
{
    int p;
    if (swing <= 0) return 0;
    p = (SWING_MS - swing) * 100 / SWING_MS;
    if (p < 30) return p * 100 / 30;          /* 前半段：抬手 */
    p = (p - 30) * 100 / 32;
    if (p > 100) p = 100;
    return 100 - p;                           /* 后半段：一口气砸下来 */
}

/* 圆头木锤：锤头横着，木柄从中间往下伸。mx,my 是砸到底时锤头的位置 */
static void draw_hammer(HDC dc, int mx, int my, int swing)
{
    int raise = swing_raise(swing);
    int deg   = -raise * 20 / 100;             /* 抡起来时整把锤子往右后方侧一下 */
    int hx    = mx + raise * 8 / 100;          /* 锤头中心 */
    int hy    = my - raise * 40 / 100;
    int sq    = 0;                             /* 砸到底那一下压扁多少（百分比） */
    int hh, lp;
    POINT p[40];
    int n;

    /* 只有真的在挥、而且快到最底下的时候才压扁，平时是圆鼓鼓的 */
    if (swing > 0 && raise < 25) sq = (25 - raise) * 9 / 25;
    hh  = 62 - 62 * sq / 100;
    lp  = -32 + (62 - hh) / 2;         /* 锤头顶边，相对锤头中心 */

    /* ---- 影子：整体往右下错一点，锤子才不会跟草地糊在一起 ---- */
    seg_pts(p, -4, 18, 18, 108, 12, deg);
    off_pts(p, 4, hx + 5, hy + 8);
    poly(dc, p, 4, RGB(96, 122, 66), RGB(96, 122, 66), 1);

    n = rrect_pts(p, -47, lp - 3, 94, hh + 6, 24, deg);
    off_pts(p, n, hx + 5, hy + 8);
    poly(dc, p, n, RGB(96, 122, 66), RGB(96, 122, 66), 1);

    /* ---- 木柄：从锤头中间往下伸 ---- */
    seg_pts(p, -4, 16, 18, 108, 11, deg);
    off_pts(p, 4, hx, hy);
    poly(dc, p, 4, RGB(206, 148, 84), C_WOOD_E, 5);

    /* 靠手那一截深一点，看着像握把 */
    seg_pts(p, 6, 86, 18, 108, 12, deg);
    off_pts(p, 4, hx, hy);
    poly(dc, p, 4, RGB(178, 116, 56), C_WOOD_E, 3);

    /* 柄上一道亮面 */
    seg_pts(p, -1, 30, 13, 98, 3, deg);
    off_pts(p, 4, hx, hy);
    poly(dc, p, 4, RGB(240, 190, 128), RGB(240, 190, 128), 1);

    /* ---- 锤头：三层圆角矩形摞出鼓鼓的木头感 ---- */
    n = rrect_pts(p, -44, lp, 88, hh, 22, deg);
    off_pts(p, n, hx, hy);
    poly(dc, p, n, C_WOOD_D, C_WOOD_E, 6);

    n = rrect_pts(p, -41, lp + 4, 82, hh - 9, 19, deg);
    off_pts(p, n, hx, hy);
    poly(dc, p, n, C_WOOD, C_WOOD_D, 2);

    /* 左上角那块亮面 */
    n = rrect_pts(p, -33, lp + 7, 52, 10, 5, deg);
    off_pts(p, n, hx, hy);
    poly(dc, p, n, RGB(253, 222, 165), RGB(253, 222, 165), 1);

    /* 木头纹路，两道横的 */
    n = rrect_pts(p, -24, lp + hh - 22, 46, 3, 1, deg);
    off_pts(p, n, hx, hy);
    poly(dc, p, n, C_WOOD_D, C_WOOD_D, 1);

    n = rrect_pts(p, -16, lp + hh - 13, 32, 3, 1, deg);
    off_pts(p, n, hx, hy);
    poly(dc, p, n, C_WOOD_D, C_WOOD_D, 1);
}

/* ================= 砸下去那一下的特效 ================= */

static COLORREF mixc(COLORREF a, COLORREF b, int t)
{
    int r, g, bl;
    if (t < 0) t = 0;
    if (t > 100) t = 100;
    r  = (int)GetRValue(a) + ((int)GetRValue(b) - (int)GetRValue(a)) * t / 100;
    g  = (int)GetGValue(a) + ((int)GetGValue(b) - (int)GetGValue(a)) * t / 100;
    bl = (int)GetBValue(a) + ((int)GetBValue(b) - (int)GetBValue(a)) * t / 100;
    return RGB(r, g, bl);
}

/* life 从 IMPACT_MS 减到 0；hit = 1 是砸中地鼠，0 是砸在土上 */
static void draw_impact(HDC dc, int x, int y, int life, int hit)
{
    int t = 100 - life * 100 / IMPACT_MS;
    int r = 16 + t * 92 / 100;
    COLORREF hot  = hit ? RGB(255, 212, 84) : RGB(206, 184, 150);
    COLORREF ring = mixc(hot, C_GRASS, t * 75 / 100);
    int i;

    /* 朝外扩开的一圈 */
    {
        HBRUSH br = (HBRUSH)GetStockObject(NULL_BRUSH);
        HPEN   pn = CreatePen(PS_SOLID, 4 - t / 40, ring);
        HBRUSH ob = (HBRUSH)SelectObject(dc, br);
        HPEN   op = (HPEN)SelectObject(dc, pn);
        Ellipse(dc, x - r, y - r * 42 / 100, x + r, y + r * 42 / 100);
        SelectObject(dc, ob);
        SelectObject(dc, op);
        DeleteObject(pn);
    }

    /* 八根放射的劲儿 */
    for (i = 0; i < 8; i++) {
        double a = i * 45 * 3.14159265358979 / 180.0;
        int r1 = r * 82 / 100, r2 = r * 120 / 100;
        int x1 = x + (int)(cos(a) * r1);
        int y1 = y + (int)(sin(a) * r1 * 0.42);
        int x2 = x + (int)(cos(a) * r2);
        int y2 = y + (int)(sin(a) * r2 * 0.42);
        line2(dc, x1, y1, x2, y2, ring, 5 - t / 26);
    }

    /* 溅起来的碎土 / 小亮点 */
    for (i = 0; i < 6; i++) {
        double a = (i * 60 + 24) * 3.14159265358979 / 180.0;
        int d  = r * 92 / 100;
        int dx = x + (int)(cos(a) * d);
        int dy = y + (int)(sin(a) * d * 0.55) - t * 30 / 100;
        int rr = 5 - t / 30;
        if (rr < 2) rr = 2;
        ell(dc, dx, dy, rr, rr,
            mixc(hit ? RGB(255, 236, 160) : RGB(190, 154, 110), C_GRASS, t * 80 / 100));
    }

    /* 砸中的话，正中间再闪一下白光 */
    if (hit && t < 32) {
        int k = 18 - t * 18 / 32;
        ell(dc, x, y - 4, k, k * 6 / 10,
            mixc(RGB(255, 255, 240), RGB(255, 226, 120), t * 100 / 32));
    }
}

/* ================= 一帧的画面 ================= */

void Scene_Draw(HDC back, Game *g)
{
    int i;

    SaveDC(back);
    cset(back);

    /* 背景一次贴上去。这里必须按"真实像素"对拷，不能走缩放坐标系，
       否则背景会被当成 1 倍图再拉大，太阳和云会跑偏到右边去 */
    SaveDC(back);
    SetMapMode(back, MM_TEXT);
    BitBlt(back, 0, 0, WIN_W * SS, WIN_H * SS, bg_dc, 0, 0, SRCCOPY);
    RestoreDC(back, -1);

    /* 第一遍：所有洞口（在地鼠后面） */
    for (i = 0; i < HOLE_N; i++) {
        int cx, cy;
        Hole_Pos(i, &cx, &cy);
        draw_hole_back(back, cx, cy);
    }

    /* 第二遍：地鼠。裁到洞口中心线以上，看起来就是从洞里钻出来 */
    for (i = 0; i < HOLE_N; i++) {
        Mole *m = &g->mole[i];
        int cx, cy;
        if (m->state == M_HIDDEN || m->t <= 0) continue;
        Hole_Pos(i, &cx, &cy);
        SaveDC(back);
        IntersectClipRect(back, 0, 0, WIN_W, cy + 20);
        draw_mole(back, cx, cy, m->t, m->state, m->timer);
        RestoreDC(back, -1);
    }

    /* 还没开始时，左下角先放一只探头的小地鼠，画面不至于空空的 */
    if (g->phase == 0) {
        int cx, cy;
        Hole_Pos(6, &cx, &cy);
        SaveDC(back);
        IntersectClipRect(back, 0, 0, WIN_W, cy + 20);
        draw_mole(back, cx, cy, 90, M_UP, 0);
        RestoreDC(back, -1);
    }

    /* 第三遍：洞口前沿，把地鼠的脚压住 */
    for (i = 0; i < HOLE_N; i++) {
        int cx, cy;
        Hole_Pos(i, &cx, &cy);
        draw_hole_front(back, cx, cy);
    }

    /* 砸下去那一团劲儿，画在锤子底下 */
    if (g->fx_life > 0) {
        draw_impact(back, g->fx_x, g->fx_y, g->fx_life, g->fx_hit);
    }

    if (g->phase == 1) {
        draw_hammer(back, g->mouse_x, g->mouse_y, g->swing);
    }

    RestoreDC(back, -1);
}

/* ================= 文字（画在正常尺寸上） ================= */

static void wcat_s(wchar_t *d, const wchar_t *s)
{
    while (*d) d++;
    while (*s) *d++ = *s++;
    *d = 0;
}

static void wcat_n(wchar_t *d, int v)
{
    wchar_t tmp[16];
    int i = 0;
    if (v < 0) v = 0;
    if (v == 0) tmp[i++] = L'0';
    while (v > 0) { tmp[i++] = (wchar_t)(L'0' + v % 10); v /= 10; }
    while (*d) d++;
    while (i > 0) *d++ = tmp[--i];
    *d = 0;
}

static void put(HDC dc, int x, int y, const wchar_t *s, COLORREF col, COLORREF shadow)
{
    SetBkMode(dc, TRANSPARENT);
    if (shadow != (COLORREF)0xFFFFFFFF) {
        SetTextColor(dc, shadow);
        TextOutW(dc, x + 2, y + 3, s, lstrlenW(s));
    }
    SetTextColor(dc, col);
    TextOutW(dc, x, y, s, lstrlenW(s));
}

static int tw(HDC dc, const wchar_t *s)
{
    SIZE sz;
    GetTextExtentPoint32W(dc, s, lstrlenW(s), &sz);
    return sz.cx;
}

static HFONT mkfont(int h, int bold)
{
    return CreateFontW(-h, 0, 0, 0, bold ? 700 : 400,
                       0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS,
                       CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                       DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei");
}

void Scene_Text(HDC dc, Game *g)
{
    static HFONT f_big, f_mid, f_num;
    static HFONT f_title;
    wchar_t buf[128];

    if (!f_big) {
        f_big   = mkfont(26, 1);
        f_mid   = mkfont(20, 0);
        f_num   = mkfont(30, 1);
        f_title = mkfont(76, 1);
    }
    SetBkMode(dc, TRANSPARENT);

    /* ---- 顶部三个小牌子 ---- */
    rbox(dc, 18, 12, 214, 64, 24, RGB(255, 255, 255), RGB(255, 206, 222), 3);
    SelectObject(dc, f_mid);
    put(dc, 36, 16, L"\x5f97\x5206", RGB(160, 122, 88), 0xFFFFFFFF);   /* 得分 */
    SelectObject(dc, f_num);
    buf[0] = 0;
    wcat_n(buf, g->score);
    put(dc, 36, 40, buf, RGB(255, 130, 96), RGB(255, 226, 214));

    rbox(dc, 250, 12, 320, 64, 24, RGB(255, 255, 255), RGB(206, 232, 255), 3);
    SelectObject(dc, f_mid);
    {
        int shown = (g->phase == 0) ? ROUND_TIME * 1000 : g->time_left;
        int tx;
        buf[0] = 0;
        wcat_s(buf, L"\x5269\x4f59 ");            /* 剩余 */
        wcat_n(buf, (shown + 999) / 1000);
        wcat_s(buf, L" \x79d2");                  /* 秒 */
        tx = 250 + (320 - tw(dc, buf)) / 2;
        put(dc, tx, 18, buf, RGB(96, 140, 190), 0xFFFFFFFF);

        /* 时间条 */
        {
            int full = 320 - 48;
            int left = full * shown / (ROUND_TIME * 1000);
            if (left < 0) left = 0;
            if (left > full) left = full;
            rbox(dc, 274, 52, full, 10, 5, RGB(228, 238, 248), RGB(228, 238, 248), 1);
            if (left > 4) {
                COLORREF bar = (shown > 10000 || g->phase == 0) ? RGB(120, 208, 120) : RGB(255, 140, 120);
                rbox(dc, 274, 52, left, 10, 5, bar, bar, 1);
            }
        }
    }

    rbox(dc, 588, 12, 214, 64, 24, RGB(255, 255, 255), RGB(255, 232, 190), 3);
    SelectObject(dc, f_mid);
    put(dc, 606, 16, L"\x6700\x9ad8", RGB(160, 122, 88), 0xFFFFFFFF);  /* 最高 */
    SelectObject(dc, f_num);
    buf[0] = 0;
    wcat_n(buf, g->best);
    put(dc, 606, 40, buf, RGB(240, 170, 60), RGB(255, 236, 200));

    /* ---- 连击 ---- */
    if (g->phase == 1 && g->combo >= 2) {
        SelectObject(dc, f_big);
        buf[0] = 0;
        wcat_s(buf, L"\x8fde\x51fb ");        /* 连击 */
        wcat_n(buf, g->combo);
        wcat_s(buf, L" !");
        put(dc, (WIN_W - tw(dc, buf)) / 2, 92, buf,
            RGB(255, 108, 150), RGB(255, 255, 255));
    }

    /* ---- 飘起来的 +10 ---- */
    {
        int i;
        SelectObject(dc, f_big);
        for (i = 0; i < 16; i++) {
            if (g->flife[i] <= 0) continue;
            buf[0] = 0;
            wcat_s(buf, L"+");
            wcat_n(buf, g->fval[i]);
            put(dc, g->fx[i] - tw(dc, buf) / 2, g->fy[i], buf,
                RGB(255, 160, 60), RGB(255, 255, 255));
        }
    }

    /* ---- 还没开始 ---- */
    if (g->phase == 0) {
        rbox(dc, 170, 196, 480, 244, 30, RGB(255, 255, 255), RGB(255, 206, 222), 4);
        SelectObject(dc, f_title);
        put(dc, (WIN_W - tw(dc, L"\x6253\x5730\x9f20")) / 2, 208,
            L"\x6253\x5730\x9f20", RGB(255, 122, 150), RGB(255, 220, 230));
        SelectObject(dc, f_big);
        put(dc, (WIN_W - tw(dc, L"\x6309\x7a7a\x683c\x5f00\x59cb")) / 2, 320,
            L"\x6309\x7a7a\x683c\x5f00\x59cb", RGB(120, 96, 80), 0xFFFFFFFF);
        SelectObject(dc, f_mid);
        put(dc, (WIN_W - tw(dc, L"\x9f20\x6807\x5de6\x952e\x7838\x4e0b\x53bb")) / 2, 376,
            L"\x9f20\x6807\x5de6\x952e\x7838\x4e0b\x53bb", RGB(150, 128, 108), 0xFFFFFFFF);
    }

    /* ---- 结算 ---- */
    if (g->phase == 2) {
        int y = 168;
        int total = g->hits + g->misses;
        int acc = total > 0 ? g->hits * 100 / total : 0;
        rbox(dc, 150, y, 520, 330, 28, RGB(255, 255, 255), RGB(255, 206, 222), 4);

        SelectObject(dc, f_title);
        put(dc, 150 + (520 - tw(dc, L"\x65f6\x95f4\x5230")) / 2, y + 16,
            L"\x65f6\x95f4\x5230", RGB(255, 122, 150), RGB(255, 222, 232));

        SelectObject(dc, f_num);
        buf[0] = 0;
        wcat_s(buf, L"\x5f97\x5206 ");
        wcat_n(buf, g->score);
        put(dc, 150 + (520 - tw(dc, buf)) / 2, y + 116, buf, RGB(255, 130, 96), RGB(255, 232, 220));

        SelectObject(dc, f_mid);
        buf[0] = 0;
        wcat_s(buf, L"\x547d\x4e2d ");
        wcat_n(buf, g->hits);
        wcat_s(buf, L" \x002f \x6253\x7a7a ");
        wcat_n(buf, g->misses);
        wcat_s(buf, L" \x0028");
        wcat_n(buf, acc);
        wcat_s(buf, L"%\x0029");
        put(dc, 150 + (520 - tw(dc, buf)) / 2, y + 176, buf, RGB(120, 100, 84), 0xFFFFFFFF);

        buf[0] = 0;
        wcat_s(buf, L"\x6700\x5927\x8fde\x51fb ");
        wcat_n(buf, g->max_combo);
        put(dc, 150 + (520 - tw(dc, buf)) / 2, y + 212, buf, RGB(120, 100, 84), 0xFFFFFFFF);

        if (g->score >= g->best && g->score > 0) {
            SelectObject(dc, f_big);
            put(dc, 150 + (520 - tw(dc, L"\x65b0\x7eaa\x5f55\xff01")) / 2, y + 248,
                L"\x65b0\x7eaa\x5f55\xff01", RGB(255, 176, 60), RGB(255, 240, 210));
        }

        SelectObject(dc, f_big);
        put(dc, 150 + (520 - tw(dc, L"\x6309\x7a7a\x683c\x518d\x6765\x4e00\x5c40")) / 2, y + 288,
            L"\x6309\x7a7a\x683c\x518d\x6765\x4e00\x5c40", RGB(120, 96, 80), 0xFFFFFFFF);
    }
}

/* ================= 规则 ================= */

int Best_Load(void)
{
    FILE *f = fopen("best.txt", "r");
    int v = 0;
    if (f) { if (fscanf(f, "%d", &v) != 1) v = 0; fclose(f); }
    if (v < 0) v = 0;
    return v;
}

void Best_Save(int v)
{
    FILE *f = fopen("best.txt", "w");
    if (f) { fprintf(f, "%d", v); fclose(f); }
}

void Game_Start(Game *g)
{
    int i;
    g->score = 0;
    g->combo = 0;
    g->max_combo = 0;
    g->hits = 0;
    g->misses = 0;
    g->phase = 1;
    g->time_left = ROUND_TIME * 1000;
    g->spawn_timer = 500;
    g->spawn_gap = 780;
    g->swing = 0;
    g->swing_fired = 1;
    g->fx_life = 0;
    for (i = 0; i < HOLE_N; i++) {
        g->mole[i].state = M_HIDDEN;
        g->mole[i].t = 0;
        g->mole[i].timer = 0;
        g->mole[i].stay = 1000;
    }
    for (i = 0; i < 16; i++) g->flife[i] = 0;
    g_seed = GetTickCount() | 1u;
}

static void push_score_fx(Game *g, int x, int y, int val)
{
    int i;
    for (i = 0; i < 16; i++) {
        if (g->flife[i] <= 0) {
            g->fx[i] = x;
            g->fy[i] = y;
            g->fval[i] = val;
            g->flife[i] = 700;
            return;
        }
    }
}

/* 锤子落地：真的砸下去的那一下才算数 */
static void do_strike(Game *g)
{
    int i, hit = 0;
    int mx = g->swing_x, my = g->swing_y;

    for (i = 0; i < HOLE_N && !hit; i++) {
        Mole *m = &g->mole[i];
        int cx, cy, foot;
        if (m->state != M_RISING && m->state != M_UP) continue;
        if (m->t < 35) continue;
        Hole_Pos(i, &cx, &cy);
        foot = mole_foot(cy, m->t);
        if (mx > cx - 62 && mx < cx + 62 && my > foot - 132 && my < foot + 6) {
            int add = 10 + g->combo * 2;
            if (add > 40) add = 40;
            g->score += add;
            g->combo++;
            if (g->combo > g->max_combo) g->max_combo = g->combo;
            g->hits++;
            m->state = M_HIT;
            m->timer = 0;
            m->t = 100;
            push_score_fx(g, cx, foot - 140, add);
            hit = 1;
        }
    }

    if (!hit) {
        g->misses++;
        g->combo = 0;
    }

    /* 砸在哪儿就在哪儿留一团劲儿 */
    g->fx_x = mx;
    g->fx_y = my;
    g->fx_hit = hit;
    g->fx_life = IMPACT_MS;
}

void Game_Update(Game *g, int dt)
{
    int i, alive = 0, dif;

    /* 挥锤：动画走到"落地"那一帧才开始判定，手感才对得上画面 */
    if (g->swing > 0) {
        int before = g->swing;
        g->swing -= dt;
        if (g->swing < 0) g->swing = 0;
        if (!g->swing_fired && before > SWING_DOWN && g->swing <= SWING_DOWN) {
            g->swing_fired = 1;
            if (g->phase == 1) do_strike(g);
        }
    }

    /* 砸出来的那团劲儿慢慢散掉 */
    if (g->fx_life > 0) {
        g->fx_life -= dt;
        if (g->fx_life < 0) g->fx_life = 0;
    }

    /* 飘字往上走 */
    for (i = 0; i < 16; i++) {
        if (g->flife[i] > 0) {
            g->flife[i] -= dt;
            g->fy[i] -= dt * 32 / 1000;
        }
    }

    if (g->phase != 1) return;

    g->time_left -= dt;
    if (g->time_left <= 0) {
        g->time_left = 0;
        g->phase = 2;
        if (g->score > g->best) {
            g->best = g->score;
            Best_Save(g->best);
        }
        return;
    }

    dif = (ROUND_TIME * 1000 - g->time_left) * 100 / (ROUND_TIME * 1000);

    for (i = 0; i < HOLE_N; i++) {
        Mole *m = &g->mole[i];
        switch (m->state) {
            case M_RISING:
                m->t += dt * 100 / 150;
                if (m->t >= 100) { m->t = 100; m->state = M_UP; m->timer = 0; }
                break;
            case M_UP:
                m->timer += dt;
                if (m->timer >= m->stay) { m->state = M_FALLING; m->timer = 0; }
                break;
            case M_FALLING:
                m->t -= dt * 100 / 120;
                if (m->t <= 0) { m->t = 0; m->state = M_HIDDEN; }
                break;
            case M_HIT:
                m->timer += dt;
                if (m->timer >= 420) { m->state = M_FALLING; m->timer = 0; m->t = 100; }
                break;
        }
        if (m->state != M_HIDDEN) alive++;
    }

    /* 该冒新的了 */
    g->spawn_gap = 780 - dif * 4;
    if (g->spawn_gap < 360) g->spawn_gap = 360;

    {
        int max_alive = (dif < 35) ? 1 : (dif < 70) ? 2 : 3;
        g->spawn_timer -= dt;
        if (g->spawn_timer <= 0 && alive < max_alive) {
            int pick = -1, k;
            int cand[HOLE_N], n = 0;
            for (k = 0; k < HOLE_N; k++) {
                if (g->mole[k].state == M_HIDDEN) cand[n++] = k;
            }
            if (n > 0) {
                pick = cand[rnd(n)];
                g->mole[pick].state = M_RISING;
                g->mole[pick].t = 0;
                g->mole[pick].timer = 0;
                g->mole[pick].stay = 1100 - dif * 5;
                if (g->mole[pick].stay < 520) g->mole[pick].stay = 520;
            }
            g->spawn_timer = g->spawn_gap + rnd(220);
        }
    }
}

void Game_Click(Game *g, int mx, int my)
{
    /* 没在玩的时候，点一下就开一局 */
    if (g->phase != 1) Game_Start(g);

    /* 手快连点时，上一锤还没落地就再按了：让它先把这一下砸完，别白按 */
    if (g->swing > 0 && !g->swing_fired) do_strike(g);

    /* 抡起锤子来。真正打没打中，等 Game_Update 里锤子砸到底那一刻再算 */
    g->swing = SWING_MS;
    g->swing_fired = 0;
    g->swing_x = mx;
    g->swing_y = my;
}
