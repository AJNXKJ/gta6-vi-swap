/* VI-Swap overlay: external transparent menu for GTA VI appearance swap mod.
 * Style inspired by worldsmith (dark purple panels, cyan/magenta accents).
 * No hooks into the game: layered topmost window + global key polling. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <tlhelp32.h>
#include <stdlib.h>

#define W 1440
#define H 1150

static uint32_t px[W * H];
static HWND g_win;
static int g_visible = 1;
static HMONITOR g_mon;

/* palette (from worldsmith) */
#define COL_TITLE_BG   0x1a0f26u
#define COL_ROW        0x0c0612u
#define COL_PANEL      0x1a0f26u
#define COL_BAR        0x150a1fu
#define COL_CYAN       0x40eeffu
#define COL_MAGENTA    0xff20d9u
#define COL_PINK       0xff2c76u
#define COL_ORANGE     0xff7406u
#define COL_DIM        0xa898bcu
#define COL_TEXT       0xe8e0f4u

/* state */
static int sel = 0;
static int target = 0;      /* 0 mandy 1 vicki */
static int loop = 0;
static int interval = 1500;
static int outfit_idx = 0;
static char outfits[64][9];
static int outfit_count = 0;
static char cur_outfit[9] = "--------";
static char status[256] = "就绪";
static int game_running = 0;
static int need_outfits = 0;

static int key_down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }
static int key_hit(int vk) {
    static int prev[256];
    int now = key_down(vk);
    int was = prev[vk & 255];
    prev[vk & 255] = now;
    return now && !was;
}

static void argb_fill(int x, int y, int w, int h, uint32_t c, int a) {
    for (int j = y; j < y + h; j++) {
        if (j < 0 || j >= H) continue;
        for (int i = x; i < x + w; i++) {
            if (i < 0 || i >= W) continue;
            uint32_t d = px[j * W + i];
            int dr = (d >> 16) & 255, dg = (d >> 8) & 255, db = d & 255;
            int sr = (c >> 16) & 255, sg = (c >> 8) & 255, sb = c & 255;
            int r = (sr * a + dr * (255 - a)) / 255;
            int g = (sg * a + dg * (255 - a)) / 255;
            int b = (sb * a + db * (255 - a)) / 255;
            px[j * W + i] = 0xff000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        }
    }
}

static void round_rect(int x, int y, int w, int h, int rad, uint32_t c, int a) {
    argb_fill(x + rad, y, w - 2 * rad, h, c, a);
    argb_fill(x, y + rad, w, h - 2 * rad, c, a);
    for (int j = 0; j < rad; j++) {
        for (int i = 0; i < rad; i++) {
            if ((i - rad) * (i - rad) + (j - rad) * (j - rad) <= rad * rad) {
                argb_fill(x + rad - 1 - i, y + rad - 1 - j, 1, 1, c, a);
                argb_fill(x + w - rad + i, y + rad - 1 - j, 1, 1, c, a);
                argb_fill(x + rad - 1 - i, y + h - rad + j, 1, 1, c, a);
                argb_fill(x + w - rad + i, y + h - rad + j, 1, 1, c, a);
            }
        }
    }
}

/* text via GDI luma-alpha: draw white on black temp DIB, composite with colour */
static void draw_text(int x, int y, const wchar_t *s, int size, int bold, uint32_t color, int alpha) {
    int tw = 420, th = 40;
    HDC hdc = CreateCompatibleDC(NULL);
    BITMAPINFO bi = {0};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = tw;
    bi.bmiHeader.biHeight = -th;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void *bits = NULL;
    HBITMAP bmp = CreateDIBSection(hdc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!bmp) { DeleteDC(hdc); return; }
    HGDIOBJ oldb = SelectObject(hdc, bmp);
    memset(bits, 0, (size_t)tw * th * 4);
    HFONT f = CreateFontW(size, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, 0, 0, 0,
                          DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                          CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
    HGDIOBJ oldf = SelectObject(hdc, f);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(255, 255, 255));
    RECT rc = {0, 0, tw, th};
    DrawTextW(hdc, s, -1, &rc, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
    uint32_t *src = (uint32_t *)bits;
    int r = (color >> 16) & 255, g = (color >> 8) & 255, b = color & 255;
    for (int j = 0; j < th; j++) {
        for (int i = 0; i < tw; i++) {
            int lum = src[j * tw + i] & 255;
            if (!lum) continue;
            int a = lum * alpha / 255;
            int dx = x + i, dy = y + j;
            if (dx < 0 || dy < 0 || dx >= W || dy >= H) continue;
            uint32_t d = px[dy * W + dx];
            int dr = (d >> 16) & 255, dg = (d >> 8) & 255, db = d & 255;
            int nr = (r * a + dr * (255 - a)) / 255;
            int ng = (g * a + dg * (255 - a)) / 255;
            int nb = (b * a + db * (255 - a)) / 255;
            px[dy * W + dx] = 0xff000000u | ((uint32_t)nr << 16) | ((uint32_t)ng << 8) | (uint32_t)nb;
        }
    }
    SelectObject(hdc, oldf); DeleteObject(f);
    SelectObject(hdc, oldb); DeleteObject(bmp); DeleteDC(hdc);
}

static void text_utf8(int x, int y, const char *utf8, int size, int bold, uint32_t color, int alpha) {
    wchar_t wb[512];
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, wb, 512);
    draw_text(x, y, wb, size, bold, color, alpha);
}

static void clear(uint32_t c, int a) { argb_fill(0, 0, W, H, c, a); }

static void read_file(const char *path, char *buf, int cap) {
    buf[0] = 0;
    FILE *f = fopen(path, "rb");
    if (!f) return;
    int n = (int)fread(buf, 1, cap - 1, f);
    fclose(f);
    if (n < 0) n = 0;
    buf[n] = 0;
}

static const char *base_dir(void) {
    const char *env = getenv("VISWAP_LOCALAPPDATA");
    if (env && env[0]) return env;
    if (GetFileAttributesA("E:\\DSHWORK\\nv\\appdata\\darner") != INVALID_FILE_ATTRIBUTES)
        return "E:\\DSHWORK\\nv\\appdata";
    const char *p = getenv("LOCALAPPDATA");
    return (p && p[0]) ? p : "E:\\DSHWORK\\nv\\appdata";
}

static void write_cmd(const char *text) {
    const char *p = base_dir();
    char path[MAX_PATH], tmp[MAX_PATH];
    snprintf(path, sizeof(path), "%s\\darner\\modswap.cmd", p);
    snprintf(tmp, sizeof(tmp), "%s\\darner\\modswap.tmp", p);
    FILE *f = fopen(tmp, "wb");
    if (!f) return;
    fwrite(text, 1, strlen(text), f);
    fclose(f);
    MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING);
}

static void write_cfg(void) {
    const char *p = base_dir();
    char path[MAX_PATH];
    snprintf(path, sizeof(path), "%s\\darner\\modswap.cfg", p);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "target=%s\ninterval=%d\nauto=%d\n", target ? "vicki" : "mandy", interval, loop ? 1 : 0);
    fprintf(f, "hookid=0x2DFE46C8D8A0DAA1\n");
    if (loop && outfit_count > 0) fprintf(f, "wearauto=0x%s\n", outfits[outfit_idx]);
    fclose(f);
}

static void request_outfits(void);

static void refresh_outfits(void) {
    const char *p = base_dir();
    char path[MAX_PATH];
    snprintf(path, sizeof(path), "%s\\darner\\outfits.txt", p);
    char buf[8192];
    read_file(path, buf, sizeof(buf));
    const char *want = target ? "63073d1ee4a0783a" : "95460bfdb3907738";
    char *first = strchr(buf, '\n');
    if (buf[0] && first && strncmp(buf, want, 16) != 0) {
        /* list is for the other character: ask again, keep old until then */
        request_outfits();
        return;
    }
    outfit_count = 0;
    char *line = buf;
    int line_no = 0;
    while (line && *line) {
        char *eol = strchr(line, '\n');
        if (eol) *eol = 0;
        int len = (int)strlen(line);
        if (line_no > 0 && len == 8) {
            if (outfit_count < 64) { memcpy(outfits[outfit_count], line, 9); outfit_count++; }
        }
        line_no++;
        if (!eol) break;
        line = eol + 1;
    }
    if (outfit_idx >= outfit_count) outfit_idx = 0;
    need_outfits = 0;
    snprintf(status, sizeof(status), "已加载 %d 套服装", outfit_count);
}

static void refresh_state(void) {
    const char *p = base_dir();
    char path[MAX_PATH];
    snprintf(path, sizeof(path), "%s\\darner\\current_outfit.txt", p);
    char b[32]; read_file(path, b, sizeof(b));
    if (strlen(b) >= 8) { memcpy(cur_outfit, b, 8); cur_outfit[8] = 0; }
    game_running = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32 pe; pe.dwSize = sizeof(pe);
        if (Process32First(snap, &pe)) do {
            if (_stricmp(pe.szExeFile, "darner.exe") == 0) { game_running = 1; break; }
        } while (Process32Next(snap, &pe));
        CloseHandle(snap);
    }
}

static void apply_all(int once) {
    char cmd[512] = {0};
    snprintf(cmd, sizeof(cmd), "target=%s\ninterval=%d\n", target ? "vicki" : "mandy", interval);
    if (loop) strcat(cmd, "modelswapauto\n");
    else strcat(cmd, "modelswapoff\n");
    if (loop) { char t[64]; snprintf(t, sizeof(t), "wearauto=0x%s\n", outfit_count ? outfits[outfit_idx] : "0"); strcat(cmd, t); }
    if (once) strcat(cmd, "modelswap\n");
    if (once && outfit_count) { char t[64]; snprintf(t, sizeof(t), "wear=0x%s\n", outfits[outfit_idx]); strcat(cmd, t); }
    write_cmd(cmd);
    write_cfg();
    snprintf(status, sizeof(status), "已发送（%s，间隔 %dms）", target ? "维吉" : "曼迪", interval);
}

static void request_outfits(void) {
    char cmd[256];
    snprintf(cmd, sizeof(cmd), "target=%s\ninterval=%d\nsaveoutfits\n", target ? "vicki" : "mandy", interval);
    write_cmd(cmd);
    need_outfits = 1;
    snprintf(status, sizeof(status), "正在读取服装列表…");
}

static void render(void) {
    memset(px, 0, sizeof(px));
    /* panel */
    round_rect(16, 16, W - 32, H - 32, 24, COL_PANEL, 238);
    /* title */
    round_rect(16, 16, W - 32, 108, 24, COL_BAR, 250);
    text_utf8(48, 40, "VI-SWAP", 46, 1, COL_CYAN, 255);
    text_utf8(330, 48, "· GTA6 外观替换", 36, 0, COL_DIM, 235);
    text_utf8(W - 340, 52, game_running ? "已连接" : "游戏未运行", 30, 0, game_running ? COL_CYAN : COL_ORANGE, 235);

    const char *labels[7] = {
        "目标角色", "自动循环", "循环间隔", "服装", "立即应用一次", "刷新服装列表", "恢复露西亚"
    };
    char vals[7][200];
    snprintf(vals[0], 200, "%s", target ? "维吉 (Vicki)" : "曼迪 (Mandy)");
    snprintf(vals[1], 200, "%s", loop ? "开" : "关");
    snprintf(vals[2], 200, "%d ms", interval);
    if (outfit_count) {
        const char *nick = (outfit_idx == 0) ? "默认装扮" : "套装";
        snprintf(vals[3], 200, "%s %d/%d  [%s]", nick, outfit_idx + 1, outfit_count, outfits[outfit_idx]);
    } else snprintf(vals[3], 200, "（列表为空，先刷新）");
    snprintf(vals[4], 200, "Enter");
    snprintf(vals[5], 200, "Enter");
    snprintf(vals[6], 200, "Enter");
    (void)labels;

    int y = 150;
    for (int i = 0; i < 7; i++) {
        int rh = 96;
        uint32_t bg = (i == sel) ? 0x2a1440u : COL_ROW;
        int a = (i == sel) ? 245 : 200;
        round_rect(26, y, W - 52, rh, 8, bg, a);
        if (i == sel) {
            round_rect(26, y, 4, rh, 2, COL_PINK, 255);
            round_rect(34, y, W - 68, rh, 8, COL_PINK, 18);
        }
        uint32_t lc = (i == sel) ? COL_CYAN : COL_TEXT;
        text_utf8(84, y + 30, labels[i], 36, i == sel, lc, 255);
        if (i < 4) {
            text_utf8(W - 760, y + 30, vals[i], 34, 1, (i == sel) ? COL_MAGENTA : COL_DIM, 250);
        } else {
            text_utf8(W - 240, y + 30, vals[i], 32, 1, (i == sel) ? COL_MAGENTA : COL_DIM, 250);
        }
        y += rh + 12;
    }

    /* status + footer */
    char st[300];
    snprintf(st, sizeof(st), "当前服装: %s    %s", cur_outfit, status);
    text_utf8(56, H - 150, st, 28, 0, COL_DIM, 235);
    text_utf8(56, H - 96, "F9 显示/隐藏   PgUp/PgDn 选择   Home/End 修改   Enter/Ins 执行", 26, 0, COL_DIM, 205);

    /* present */
    HDC hdc_screen = GetDC(NULL);
    HDC hdc = CreateCompatibleDC(hdc_screen);
    BITMAPINFO bi = {0};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = W;
    bi.bmiHeader.biHeight = -H;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void *bits = NULL;
    HBITMAP bmp = CreateDIBSection(hdc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (bmp) {
        HGDIOBJ old = SelectObject(hdc, bmp);
        memcpy(bits, px, sizeof(px));
        RECT r; GetWindowRect(g_win, &r);
        POINT pt = {r.left, r.top};
        SIZE sz = {W, H};
        POINT src = {0, 0};
        BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        HDC screen = GetDC(NULL);
        UpdateLayeredWindow(g_win, screen, &pt, &sz, hdc, &src, 0, &bf, ULW_ALPHA);
        ReleaseDC(NULL, screen);
        SelectObject(hdc, old);
        DeleteObject(bmp);
    }
    DeleteDC(hdc);
    ReleaseDC(NULL, hdc_screen);
}

static void dispatch_key(int vk) {
    if (vk == VK_UP || vk == VK_PRIOR) { sel = (sel + 6) % 7; return; }
    if (vk == VK_DOWN || vk == VK_NEXT) { sel = (sel + 1) % 7; return; }
    if (vk == VK_LEFT || vk == VK_HOME) {
        if (sel == 0) { target = target ? 0 : 1; outfit_idx = 0; request_outfits(); }
        else if (sel == 1) { loop = loop ? 0 : 1; apply_all(0); }
        else if (sel == 2) { interval -= 500; if (interval < 500) interval = 500; apply_all(0); }
        else if (sel == 3 && outfit_count) { outfit_idx = (outfit_idx + outfit_count - 1) % outfit_count; apply_all(1); }
        else if (sel > 3) { snprintf(status, sizeof(status), "请用 Enter"); }
    }
    if (vk == VK_RIGHT || vk == VK_END) {
        if (sel == 0) { target = target ? 0 : 1; outfit_idx = 0; request_outfits(); }
        else if (sel == 1) { loop = loop ? 0 : 1; apply_all(0); }
        else if (sel == 2) { interval += 500; if (interval > 10000) interval = 10000; apply_all(0); }
        else if (sel == 3 && outfit_count) { outfit_idx = (outfit_idx + 1) % outfit_count; apply_all(1); }
        else if (sel > 3) { snprintf(status, sizeof(status), "请用 Enter"); }
    }
    if (vk == VK_RETURN || vk == VK_INSERT) {
        if (sel == 4) apply_all(1);
        else if (sel == 5) request_outfits();
        else if (sel == 6) {
            write_cmd("restore\nmodelswapoff\nwearautooff\n");
            loop = 0;
            write_cfg();
            snprintf(status, sizeof(status), "已恢复露西亚（重启游戏或读档生效）");
        }
    }
}

static HHOOK g_kbd_hook;
static volatile int g_pending;

static int is_menu_key(int vk) {
    switch (vk) {
        case VK_UP: case VK_DOWN: case VK_LEFT: case VK_RIGHT:
        case VK_PRIOR: case VK_NEXT: case VK_HOME: case VK_END:
        case VK_RETURN: case VK_INSERT:
            return 1;
        default: return 0;
    }
}

static LRESULT CALLBACK kbdproc(int code, WPARAM w, LPARAM l) {
    if (code == HC_ACTION) {
        KBDLLHOOKSTRUCT *k = (KBDLLHOOKSTRUCT *)l;
        int down = (w == WM_KEYDOWN || w == WM_SYSKEYDOWN);
        if (k->vkCode == VK_F9) {
            if (down) g_pending = VK_F9;
            return 1;
        }
        if (g_visible && is_menu_key((int)k->vkCode)) {
            if (down) g_pending = (int)k->vkCode;
            return 1;
        }
    }
    return CallNextHookEx(g_kbd_hook, code, w, l);
}

static LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProc(h, m, w, l);
}

int WINAPI WinMain(HINSTANCE hi, HINSTANCE hp, LPSTR cmd, int show) {
    (void)hp; (void)show;
    if (cmd && strstr(cmd, "--selftest")) {
        FILE *out = fopen("E:\\GTATOOLS\\ui\\selftest.txt", "wb");
        if (out) fprintf(out, "selftest start\n");
        target = 0; loop = 1; interval = 2000; outfit_idx = 0;
        refresh_outfits();
        apply_all(1);
        if (out) fprintf(out, "apply_all ok (outfits=%d)\n", outfit_count);
        request_outfits();
        if (out) fprintf(out, "request_outfits ok\n");
        refresh_state();
        if (out) fprintf(out, "state ok game=%d\n", game_running);
        if (out) fclose(out);
        return 0;
    }
    SetProcessDPIAware();
    WNDCLASSEXW wc = {0};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wndproc;
    wc.hInstance = hi;
    wc.lpszClassName = L"ViswapOverlay";
    RegisterClassExW(&wc);
    g_win = CreateWindowExW(WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                            L"ViswapOverlay", L"VI-Swap", WS_POPUP,
                            40, 80, W, H, NULL, NULL, hi, NULL);
    ShowWindow(g_win, SW_SHOWNOACTIVATE);
    RegisterHotKey(g_win, 1, 0, VK_F9);
    g_kbd_hook = SetWindowsHookExW(WH_KEYBOARD_LL, kbdproc, hi, 0);

    refresh_state();
    refresh_outfits();
    if (!outfit_count) request_outfits();

    ULONGLONG last_state = 0, last_outfit_req = GetTickCount64();
    MSG msg;
    for (;;) {
        while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) return 0;
            TranslateMessage(&msg); DispatchMessage(&msg);
        }
        if (g_pending) {
            int vk = g_pending;
            g_pending = 0;
            if (vk == VK_F9) {
                g_visible = !g_visible;
                ShowWindow(g_win, g_visible ? SW_SHOWNOACTIVATE : SW_HIDE);
            } else if (g_visible) {
                dispatch_key(vk);
            }
        }
        ULONGLONG now = GetTickCount64();
        if (now - last_state > 700) {
            last_state = now;
            refresh_state();
            if (need_outfits && now - last_outfit_req > 1200) {
                last_outfit_req = now;
                refresh_outfits();
            }
        }
        if (g_visible) render();
        Sleep(16);
    }
}
