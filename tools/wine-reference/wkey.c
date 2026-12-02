/* Win32 input helper for the Hot Rod Wine reference harness.
 * Build: i686-w64-mingw32-gcc -O2 -o wkey.exe wkey.c -luser32   (build.sh does this)
 * Run inside the same WINEPREFIX/DISPLAY as the game (XTEST does not reach Wine windows under Xwayland).
 *
 *   wkey list                         top-level windows: hwnd class "title" rect
 *   wkey children <title-substr>      child windows of a top-level window (class, id, text)
 *   wkey key <vkhex>  (Windows VK code, e.g. 57=W 45=E 72=F3 1B=Esc, NOT DIK) [holdms] [title] SendInput key press (scancode + VK) to the foreground game window
 *   wkey down <vkhex> / up <vkhex>    key down / up only (hold throttle across other commands)
 *   wkey click <x> <y> [title] [btn]  move the cursor to client coords (x,y) and click (btn l|r)
 *   wkey move <x> <y> [title]         move cursor only
 *   wkey vdclick <x> <y> [title]      same, double click
 *   wkey vclick <x> <y> [title]       left click at 800x600 virtual menu coords (relative DirectInput moves)
 *   wkey btn <title-substr> <text>    BM_CLICK the child button whose text contains <text> (installer dialogs)
 *   wkey settext <title> <idx> <text> WM_SETTEXT into the idx-th Edit child
 *   wkey type <text> [title]          type ASCII text as VK/scancode key presses
 *   wkey serve                        read the commands above from stdin, one per line (low latency)
 * Default title: "HotRod" (class GameWin). Title matching is substring, case-sensitive.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *g_sub;
static HWND g_found;

static BOOL CALLBACK findTop(HWND h, LPARAM l) {
    (void)l;
    char t[256];
    if (!IsWindowVisible(h)) return TRUE;
    GetWindowTextA(h, t, sizeof t);
    if (strstr(t, g_sub)) { g_found = h; return FALSE; }
    return TRUE;
}

static HWND findWin(const char *sub) {
    g_sub = sub; g_found = NULL;
    EnumWindows(findTop, 0);
    return g_found;
}

static BOOL CALLBACK listTop(HWND h, LPARAM l) {
    (void)l;
    char t[256], c[128]; RECT r;
    GetWindowTextA(h, t, sizeof t); GetClassNameA(h, c, sizeof c); GetWindowRect(h, &r);
    printf("%p vis=%d %s \"%s\" %ld,%ld,%ld,%ld\n", (void *)h, IsWindowVisible(h), c, t, r.left, r.top, r.right, r.bottom);
    return TRUE;
}

static BOOL CALLBACK listChild(HWND h, LPARAM l) {
    (void)l;
    char t[256], c[128];
    GetWindowTextA(h, t, sizeof t); GetClassNameA(h, c, sizeof c);
    printf("  %p id=%d vis=%d en=%d %s \"%s\"\n", (void *)h, GetDlgCtrlID(h), IsWindowVisible(h), IsWindowEnabled(h), c, t);
    return TRUE;
}

static const char *g_btn; static HWND g_child; static int g_editIdx;
static BOOL CALLBACK findBtn(HWND h, LPARAM l) {
    (void)l;
    char t[256], c[64];
    GetClassNameA(h, c, sizeof c); GetWindowTextA(h, t, sizeof t);
    if (!_stricmp(c, "Button") && IsWindowVisible(h) && strstr(t, g_btn)) { g_child = h; return FALSE; }
    return TRUE;
}
static BOOL CALLBACK findEdit(HWND h, LPARAM l) {
    (void)l;
    char c[64]; GetClassNameA(h, c, sizeof c);
    if (!_stricmp(c, "Edit") && g_editIdx-- == 0) { g_child = h; return FALSE; }
    return TRUE;
}

static HWND focus(const char *title) {
    HWND w = findWin(title);
    if (!w) { fprintf(stderr, "no window '%s'\n", title); exit(2); }
    if (getenv("WKEY_FOCUS")) { SetForegroundWindow(w); SetActiveWindow(w); SetFocus(w); }
    return w;
}

static void sendKey(WORD vk, int up) {
    INPUT in = {0};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = vk;
    in.ki.wScan = (WORD)MapVirtualKeyA(vk, MAPVK_VK_TO_VSC);
    in.ki.dwFlags = KEYEVENTF_SCANCODE | (up ? KEYEVENTF_KEYUP : 0);
    if ((vk >= VK_PRIOR && vk <= VK_DOWN) || vk == VK_INSERT || vk == VK_DELETE) in.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
    SendInput(1, &in, sizeof in);
}

static void relMove(int dx, int dy) {
    while (dx || dy) {
        int sx = dx > 5 ? 5 : dx < -5 ? -5 : dx, sy = dy > 5 ? 5 : dy < -5 ? -5 : dy; /* <= MouseThreshold1: no Wine pointer acceleration */
        INPUT in = {0};
        in.type = INPUT_MOUSE;
        in.mi.dx = sx; in.mi.dy = sy;
        in.mi.dwFlags = MOUSEEVENTF_MOVE;
        SendInput(1, &in, sizeof in);
        dx -= sx; dy -= sy;
        Sleep(15);
    }
}

static void moveTo(HWND w, int x, int y) {
    POINT p = {x, y};
    ClientToScreen(w, &p);
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    INPUT in = {0};
    in.type = INPUT_MOUSE;
    in.mi.dx = (LONG)((p.x * 65535.0) / (sw - 1));
    in.mi.dy = (LONG)((p.y * 65535.0) / (sh - 1));
    in.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE;
    SendInput(1, &in, sizeof in);
    SetCursorPos(p.x, p.y);
}

static int run(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: see source\n"); return 1; }
    const char *cmd = argv[1];
    if (!strcmp(cmd, "list")) { EnumWindows(listTop, 0); return 0; }
    if (!strcmp(cmd, "children") && argc > 2) {
        HWND w = findWin(argv[2]); if (!w) return 2;
        EnumChildWindows(w, listChild, 0); return 0;
    }
    if (!strcmp(cmd, "btn") && argc > 3) {
        HWND w = findWin(argv[2]); if (!w) { fprintf(stderr, "no window\n"); return 2; }
        g_btn = argv[3]; g_child = NULL; EnumChildWindows(w, findBtn, 0);
        if (!g_child) { fprintf(stderr, "no button '%s'\n", argv[3]); return 3; }
        SetForegroundWindow(w);
        SendMessageA(g_child, BM_CLICK, 0, 0); return 0;
    }
    if (!strcmp(cmd, "settext") && argc > 4) {
        HWND w = findWin(argv[2]); if (!w) return 2;
        g_editIdx = atoi(argv[3]); g_child = NULL; EnumChildWindows(w, findEdit, 0);
        if (!g_child) return 3;
        SendMessageA(g_child, WM_SETTEXT, 0, (LPARAM)argv[4]); return 0;
    }
    if ((!strcmp(cmd, "key") || !strcmp(cmd, "down") || !strcmp(cmd, "up")) && argc > 2) {
        WORD vk = (WORD)strtol(argv[2], NULL, 16);
        const char *title = "HotRod";
        int hold = 60;
        if (!strcmp(cmd, "key")) { if (argc > 3) hold = atoi(argv[3]); if (argc > 4) title = argv[4]; }
        else if (argc > 3) title = argv[3];
        focus(title);
        if (strcmp(cmd, "up")) sendKey(vk, 0);
        if (!strcmp(cmd, "key")) { Sleep(hold); sendKey(vk, 1); }
        if (!strcmp(cmd, "up")) sendKey(vk, 1);
        return 0;
    }
    if ((!strcmp(cmd, "click") || !strcmp(cmd, "move")) && argc > 3) {
        const char *title = argc > 4 ? argv[4] : "HotRod";
        HWND w = focus(title);
        moveTo(w, atoi(argv[2]), atoi(argv[3]));
        if (!strcmp(cmd, "click")) {
            int right = argc > 5 && argv[5][0] == 'r';
            Sleep(80);
            INPUT in = {0};
            in.type = INPUT_MOUSE;
            in.mi.dwFlags = right ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_LEFTDOWN;
            SendInput(1, &in, sizeof in);
            Sleep(80);
            in.mi.dwFlags = right ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_LEFTUP;
            SendInput(1, &in, sizeof in);
        }
        return 0;
    }
    if (!strcmp(cmd, "type") && argc > 2) {
        focus(argc > 3 ? argv[3] : "HotRod");
        for (const char *s = argv[2]; *s; ++s) {   /* VK + scancode per char: the game reads DirectInput */
            SHORT k = VkKeyScanA(*s);
            if (k & 0x100) sendKey(VK_SHIFT, 0);
            sendKey((WORD)(k & 0xff), 0); Sleep(50); sendKey((WORD)(k & 0xff), 1);
            if (k & 0x100) sendKey(VK_SHIFT, 1);
            Sleep(50);
        }
        return 0;
    }
    if ((!strcmp(cmd, "vclick") || !strcmp(cmd, "vdclick")) && argc > 3) {
        /* click in the game's 800x600 virtual menu space */
        HWND w = focus(argc > 4 ? argv[4] : "HotRod");
        /* The game reads relative (non-exclusive) DirectInput deltas, x2 in virtual units, and draws its own
           cursor clamped to [0,767]x[0,583] (docs/re/ui.md). Wine derives the deltas from the OS cursor, which
           stops at the screen edge, so: centre the OS cursor, push the game cursor into its bottom-right clamp,
           then move left/up by the remaining distance (the OS cursor stays inside the screen). */
        RECT rc; GetClientRect(w, &rc);
        POINT c = {rc.right / 2, rc.bottom / 2}; ClientToScreen(w, &c);
        SetCursorPos(c.x, c.y);
        Sleep(50);
        relMove(450, 350);
        relMove((atoi(argv[2]) - 767) / 2, (atoi(argv[3]) - 583) / 2);
        Sleep(120);
        for (int i = cmd[1] == 'd' ? 2 : 1; i > 0; --i) {
            INPUT in = {0};
            in.type = INPUT_MOUSE;
            /* the game polls the mouse state once per frame: hold longer when it runs slowly (WKEY_HOLD ms) */
            int hold = getenv("WKEY_HOLD") ? atoi(getenv("WKEY_HOLD")) : 70;
            in.mi.dwFlags = MOUSEEVENTF_LEFTDOWN; SendInput(1, &in, sizeof in);
            Sleep(hold);
            in.mi.dwFlags = MOUSEEVENTF_LEFTUP; SendInput(1, &in, sizeof in);
            Sleep(hold);
        }
        return 0;
    }
    fprintf(stderr, "bad command\n");
    return 1;
}

int main(int argc, char **argv) {
    /* run.sh starts the game in the Wine virtual desktop "HotRodRef": attach to it (windows + input) */
    const char *dn = getenv("WKEY_DESKTOP") ? getenv("WKEY_DESKTOP") : "HotRodRef";
    HDESK d = *dn ? OpenDesktopA(dn, 0, FALSE, GENERIC_ALL) : NULL;
    if (d && !SetThreadDesktop(d)) fprintf(stderr, "SetThreadDesktop failed\n");
    if (argc < 2 || strcmp(argv[1], "serve")) return run(argc, argv);
    /* serve: one command per stdin line (same syntax, without "wkey"), answers "ok <rc>" - no per-command
       process start, so a driver script can react within a frame. "sleep <ms>" is also accepted. */
    char line[512];
    while (fgets(line, sizeof line, stdin)) {
        char *av[16]; int ac = 1; av[0] = "wkey";
        for (char *t = strtok(line, " \t\r\n"); t && ac < 16; t = strtok(NULL, " \t\r\n")) av[ac++] = t;
        int rc = 0;
        if (ac > 1 && !strcmp(av[1], "sleep") && ac > 2) Sleep(atoi(av[2]));
        else if (ac > 1) rc = run(ac, av);
        printf("ok %d\n", rc); fflush(stdout);
    }
    return 0;
}
