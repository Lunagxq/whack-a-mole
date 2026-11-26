/*
 * main.c —— 总开关：开一个窗口，不停地算一帧、画一帧，处理鼠标和键盘。
 * 画面和规则都在 mole.c 里，这里只管"窗口 + 循环 + 按键"。
 */
#include "game.h"
#include <stdio.h>
#include <string.h>

static const wchar_t *TITLE     = L"\x6253\x5730\x9f20";        /* 打地鼠 */
static const wchar_t *CLASSNAME = L"MyLittleGameWnd";           /* 辅助工具靠这个名字找窗口，别改 */

static Game    g;
static HDC     back_dc  = NULL;      /* 先画在内存里再一次贴上去，画面不闪 */
static HBITMAP back_bmp = NULL;
static HBITMAP back_old = NULL;

/* 每一帧都画一遍 */
static void Paint(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC dc;
    RECT cr;

    dc = BeginPaint(hwnd, &ps);
    GetClientRect(hwnd, &cr);

    if (back_dc == NULL) {
        back_dc  = CreateCompatibleDC(dc);
        back_bmp = CreateCompatibleBitmap(dc, WIN_W * SS, WIN_H * SS);
        back_old = (HBITMAP)SelectObject(back_dc, back_bmp);
    }

    /* 图形：画在放大 SS 倍的画布上（边缘更细腻） */
    Scene_Draw(back_dc, &g);

    /* 缩回窗口大小，顺便把锯齿磨平 */
    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, NULL);
    StretchBlt(dc, 0, 0, WIN_W, WIN_H,
               back_dc, 0, 0, WIN_W * SS, WIN_H * SS, SRCCOPY);

    /* 文字：直接画在正常尺寸上才清楚 */
    Scene_Text(dc, &g);

    EndPaint(hwnd, &ps);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
        case WM_PAINT:
            Paint(hwnd);
            return 0;

        case WM_ERASEBKGND:
            return 1;                 /* 背景自己画，别闪 */

        case WM_MOUSEMOVE:
            g.mouse_x = (int)(short)LOWORD(l);
            g.mouse_y = (int)(short)HIWORD(l);
            return 0;

        case WM_LBUTTONDOWN:
            g.mouse_x = (int)(short)LOWORD(l);
            g.mouse_y = (int)(short)HIWORD(l);
            Game_Click(&g, g.mouse_x, g.mouse_y);
            return 0;

        case WM_KEYDOWN:
            if (w == VK_ESCAPE) {
                g.running = 0;
                DestroyWindow(hwnd);
            } else if (w == VK_SPACE) {
                if (g.phase != 1) Game_Start(&g);
            }
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, w, l);
}

int WINAPI WinMain(HINSTANCE hinst, HINSTANCE hprev, LPSTR cmdline, int show)
{
    WNDCLASSW wc;
    RECT rc;
    MSG msg;
    int width, height, dt;
    DWORD last_tick, start_tick, now_tick;

    memset(&wc, 0, sizeof(wc));
    memset(&g, 0, sizeof(g));
    g.selftest = (strstr(cmdline, "--selftest") != NULL);

    /* 把当前文件夹切到 exe 自己所在的文件夹，从哪双击都能找到自己的文件 */
    {
        wchar_t exe_path[MAX_PATH];
        int i, last = -1;
        GetModuleFileNameW(NULL, exe_path, MAX_PATH);
        for (i = 0; exe_path[i] != 0; i++) {
            if (exe_path[i] == L'\\') last = i;
        }
        if (last >= 0) {
            exe_path[last + 1] = 0;
            SetCurrentDirectoryW(exe_path);
        }
    }

    g.best = Best_Load();
    g.mouse_x = WIN_W / 2;
    g.mouse_y = WIN_H / 2;
    g.phase = 0;

    Scene_Init();
    if (g.selftest) Game_Start(&g);   /* 自检时直接开一局，把地鼠、计分也跑一遍 */

    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hinst;
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = CLASSNAME;
    if (!RegisterClassW(&wc)) return 3;

    rc.left = 0; rc.top = 0;
    rc.right = WIN_W;
    rc.bottom = WIN_H;
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX, FALSE);
    width = rc.right - rc.left;
    height = rc.bottom - rc.top;

    g.hwnd = CreateWindowW(CLASSNAME, TITLE,
                           WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX,
                           CW_USEDEFAULT, CW_USEDEFAULT, width, height,
                           NULL, NULL, hinst, NULL);
    if (g.hwnd == NULL) return 4;

    ShowWindow(g.hwnd, show);
    UpdateWindow(g.hwnd);

    g.running = 1;
    start_tick = GetTickCount();
    last_tick = start_tick;

    while (g.running) {
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { g.running = 0; break; }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!g.running) break;
        if (g.selftest && GetTickCount() - start_tick > 1200) break;

        now_tick = GetTickCount();
        dt = (int)(now_tick - last_tick);
        last_tick = now_tick;
        if (dt > 120) dt = 120;       /* 切出去再回来别一下跳太多 */

        Game_Update(&g, dt);

        if (g.selftest) {           /* 自检时自己动手砸，确认"命中 - 加分"这条路是通的 */
            int k;
            for (k = 0; k < HOLE_N; k++) {
                if (g.mole[k].state == M_UP) {
                    int cx, cy;
                    Hole_Pos(k, &cx, &cy);
                    Game_Click(&g, cx, cy - 20);
                    break;
                }
            }
        }

        InvalidateRect(g.hwnd, NULL, FALSE);
        UpdateWindow(g.hwnd);
        Sleep(16);
    }

    if (g.selftest) {
        FILE *f = fopen("selftest_ok.txt", "w");
        if (f) { fprintf(f, "ok score=%d hits=%d miss=%d combo=%d", g.score, g.hits, g.misses, g.max_combo); fclose(f); }
    }

    if (back_dc) {
        SelectObject(back_dc, back_old);
        DeleteObject(back_bmp);
        DeleteDC(back_dc);
        back_dc = NULL;
    }
    Scene_Cleanup();
    return 0;
}
