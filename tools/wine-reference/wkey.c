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
 *   wkey timed <upshift-ms,...|tach:<x>> [brake <release-ms>]  memory-driven timed race driver (see timedRace; WKEY_WHEELS=1 adds 4 wheel rot_speed[3] + body speed[3] columns, WKEY_TAP=ms)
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
        Sleep(getenv("WKEY_STEP") ? atoi(getenv("WKEY_STEP")) : 15); /* ms per step; >= 1 frame at low fps */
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

/* ---- timed race driver: reads the game's own state with ReadProcessMemory (wineserver has ptrace rights) ---- */
static HANDLE g_proc;
static DWORD rd32(DWORD a) { DWORD v = 0; ReadProcessMemory(g_proc, (void *)a, &v, 4, 0); return v; }
static float rdf(DWORD a) { float v = 0; ReadProcessMemory(g_proc, (void *)a, &v, 4, 0); return v; }
static double rdd(DWORD a) { double v = 0; ReadProcessMemory(g_proc, (void *)a, &v, 8, 0); return v; }

/* wkey timed <upshift-ms,...> [brake <release-ms>]
 * Holds Accelerate (W) from now. Normal: 1st gear (E) the moment race+0x298 (started) becomes 1, upshifts at the
 * given ms after green (race clock). brake: hold Brake (Space) during the countdown, 1st gear once the countdown is
 * below 3.0 s (before green, legal with Brake held), release Brake <release-ms> after green.
 * Times are compared with the GAME race clock (race+0x278 − greenTime +0x268), so they are frame-quantised but
 * independent of the driver's polling lag. Prints one line per game frame after green and a final "result" line.
 * Addresses: race object g_RaceGame (0x4bd0ac) (race.md §1), vehicle race+0x310, jeep vehicle+0xd4, playerET g_PlayerET 0x4a07d0,
 * topSpeed (double, displayed units) g_RaceTopSpeed 0x4a07e0. */
#include <tlhelp32.h>
/* the game samples the keyboard once per frame: a tap must outlast one frame (30 ms was missed at 30 fps) */
static DWORD g_eDown; /* non-blocking: released by the poll loop, so no frame is skipped in the log */
static DWORD g_eUp; static int g_want = -1; /* gear expected after the last tap (verified, re-tapped if lost) */
static void tapE(void) { sendKey(0x45, 0); g_eDown = GetTickCount() | 1; g_eUp = 0; g_want++; }
static int timedRace(int argc, char **argv) {
    double up[16]; int nUp = 0;
    printf("# timed upshifts_ms=%s", argv[2]);
    double tachUp = !strncmp(argv[2], "tach:", 5) ? atof(argv[2] + 5) : 0; /* shift on the game's tach 0x2e0 instead */
    if (tachUp) argv[2] = "";
    for (char *t = strtok(argv[2], ","); t && nUp < 16; t = strtok(NULL, ",")) up[nUp++] = atof(t) / 1000.0;
    int brake = argc > 4 && !strcmp(argv[3], "brake");
    double release = brake ? atof(argv[4]) / 1000.0 : 0;
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32 e = {sizeof e}; DWORD pid = 0;
    for (BOOL ok = Process32First(s, &e); ok; ok = Process32Next(s, &e)) if (!_stricmp(e.szExeFile, "HotRod.exe")) pid = e.th32ProcessID;
    CloseHandle(s);
    if (!pid || !(g_proc = OpenProcess(PROCESS_VM_READ, FALSE, pid))) { fprintf(stderr, "no HotRod.exe\n"); return 1; }
    timeBeginPeriod(1);
    printf(" brake=%d release_ms=%.0f\n# t_s gear cap tach speed_0x4c z\n", brake, release * 1000);
    DWORD tLastW = 0, tStart = GetTickCount(), tDbg = 0, tSeen = GetTickCount(); double lastSeen = -1;
    int gear1 = 0, nextUp = 0, braking = 0, lastGear = -2, seenCountdown = 0, wheels = getenv("WKEY_WHEELS") != 0;
    DWORD tap = getenv("WKEY_TAP") ? atoi(getenv("WKEY_TAP")) : 60;
    double lastClock = -1, green = 0, finishT = -1, lastUp = 0;
    for (;;) {
        DWORD now = GetTickCount();
        if (g_eDown && now - g_eDown >= tap) { sendKey(0x45, 1); g_eDown = 0; g_eUp = now; }
        if (now - tLastW > 500) { sendKey(0x57, 0); if (braking) sendKey(VK_SPACE, 0); tLastW = now; }
        if (now - tStart > 300000) { printf("# timeout\n"); break; }
        DWORD race = rd32(0x4bd0ac);
        if (!race) { Sleep(1); continue; }
        DWORD veh = rd32(race + 0x310);
        int started = rd32(race + 0x298);
        if (!started) seenCountdown = 1;
        if (!seenCountdown) { Sleep(1); continue; } /* a stale race object from the previous race */
        double clock = rdd(race + 0x278), countdown = rdd(race + 0x290);
        if (getenv("WKEY_DEBUG") && now - tDbg > 1000) { tDbg = now; fprintf(stderr, "dbg race %08lx veh %08lx started %d clock %.3f countdown %.3f\n", race, veh, started, clock, countdown); }
        if (!started) {
            if (brake && !braking && veh) { braking = 1; sendKey(VK_SPACE, 0); }
            if (brake && braking && !gear1 && countdown < 3.0 && countdown > 2.1) { tapE(); gear1 = 1; printf("# 1st gear before green, countdown %.3f\n", countdown); }
            Sleep(1); continue;
        }
        if (green == 0) green = rdd(race + 0x268);
        double t = clock - green;
        if (!gear1) { tapE(); gear1 = 1; printf("# 1st gear at t=%.4f\n", t); }
        if (veh && finishT < 0 && !g_eDown && g_eUp && GetTickCount() - g_eUp > 250 && g_want <= 4 && (int)rd32(veh + 0x14c) < g_want) {
            printf("# retry E (gear %d, want %d) at t=%.4f\n", (int)rd32(veh + 0x14c), g_want, t); g_want--; tapE();
        }
        if (braking && t >= release) { sendKey(VK_SPACE, 1); braking = 0; printf("# brake released at t=%.4f\n", t); }
        if (tachUp && veh && rdf(veh + 0x2e0) >= tachUp && (int)rd32(veh + 0x14c) == g_want && g_want < 4 && t - lastUp > 0.5 && !g_eDown) {
            tapE(); lastUp = t; printf("# upshift (tach %.4f) pressed at t=%.4f\n", rdf(veh + 0x2e0), t);
        }
        if (nextUp < nUp && t >= up[nextUp]) { tapE(); printf("# upshift %d pressed at t=%.4f (target %.3f)\n", nextUp + 1, t, up[nextUp]); nextUp++; }
        if (clock != lastClock && veh) {
            DWORD jeep = rd32(veh + 0xd4);
            int gear = rd32(veh + 0x14c);
            printf("%.4f %d %.4f %.4f %.4f %.3f", t, gear, rdf(veh + 0x180), rdf(veh + 0x2e0), jeep ? rdf(jeep + 0x4c) : 0.f, rdf(veh + 0x24));
            if (wheels && jeep) { /* IVP: wheel_i = *(jeep+0x78+4i), core = *(obj+0xa4), rot_speed float[3] at core+0x94 (IVP_Core);
                                     body core = *(*(jeep+0x8)+0xa4), speed float[3] at core+0xa4 */
                for (int i = 0; i < 4; i++) {
                    DWORD core = rd32(rd32(jeep + 0x78 + 4 * i) + 0xa4);
                    for (int k = 0; k < 3; k++) printf(" %.4f", rdf(core + 0x94 + 4 * k));
                }
                DWORD bc = rd32(rd32(jeep + 0x8) + 0xa4);
                for (int k = 0; k < 3; k++) printf(" %.4f", rdf(bc + 0xa4 + 4 * k));
            }
            DWORD ai = rd32(race + 0x318); /* AI vehicle: z (+0x24) and speed (jeep+0x4c), same layout as the player */
            if (ai) { /* ai z speed gear cap tach bodyspeed[3] (body core = *(*(jeep+0x8)+0xa4), speed at core+0xa4) */
                DWORD aj = rd32(ai + 0xd4), bc = aj ? rd32(rd32(aj + 0x8) + 0xa4) : 0;
                printf(" ai %.3f %.4f %d %.4f %.4f %.4f %.4f %.4f", rdf(ai + 0x24), aj ? rdf(aj + 0x4c) : 0.f, (int)rd32(ai + 0x14c),
                       rdf(ai + 0x180), rdf(ai + 0x2e0), rdf(bc + 0xa4), rdf(bc + 0xa8), rdf(bc + 0xac));
            }
            printf("\n");
            if (gear != lastGear) { printf("# gear %d at t=%.4f\n", gear, t); lastGear = gear; }
            lastClock = clock;
        }
        if (clock != lastSeen) { lastSeen = clock; tSeen = now; } else if (now - tSeen > 3000) { printf("# race clock stopped\n"); break; }
        if (finishT < 0 && (rd32(race + 0x2a0) || rd32(race + 0x29c))) finishT = t;
        /* with an AI opponent (race+0x318) wait for its finish event too (count +0x2a0 == 2), at most 20 s */
        if (finishT >= 0 && t - finishT > 1.0 && (!rd32(race + 0x318) || rd32(race + 0x2a0) >= 2 || t - finishT > 20.0)) break;
        Sleep(1);
    }
    sendKey(0x57, 1); sendKey(VK_SPACE, 1);
    printf("result playerET %.4f topSpeed %.4f lastWon %lu oppET %.4f\n", rdf(0x4a07d0), rdd(0x4a07e0), rd32(0x4a07d4), rdf(0x4a07cc));
    fflush(stdout);
    timeEndPeriod(1);
    return 0;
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
    if (!strcmp(cmd, "timed") && argc > 2) return timedRace(argc, argv);
    if (!strcmp(cmd, "racerslots")) { /* street racers screen (vtable 0x479e84): u16 slot values +0x398[6], track +0x396;
                                          racer id = slot + track*10 (racers.md). Prints "track s0..s5 sel <+0x384>" */
        HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0); PROCESSENTRY32 e = {sizeof e}; DWORD pid = 0;
        for (BOOL ok = Process32First(s, &e); ok; ok = Process32Next(s, &e)) if (!_stricmp(e.szExeFile, "HotRod.exe")) pid = e.th32ProcessID;
        CloseHandle(s);
        if (!pid || !(g_proc = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, FALSE, pid))) return 1;
        static DWORD buf[1 << 14]; MEMORY_BASIC_INFORMATION mi;
        for (DWORD a = 0x10000; a < 0x7fff0000 && VirtualQueryEx(g_proc, (void *)a, &mi, sizeof mi); a = (DWORD)mi.BaseAddress + mi.RegionSize) {
            if (mi.State != MEM_COMMIT || !(mi.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE)) || (mi.Protect & PAGE_GUARD)) continue;
            for (DWORD q = (DWORD)mi.BaseAddress; q < (DWORD)mi.BaseAddress + mi.RegionSize; q += sizeof buf) {
                SIZE_T n = 0, len = (DWORD)mi.BaseAddress + mi.RegionSize - q; if (len > sizeof buf) len = sizeof buf;
                if (!ReadProcessMemory(g_proc, (void *)q, buf, len, &n)) continue;
                for (SIZE_T i = 0; i < n / 4; i++) if (buf[i] == 0x479e84) {
                    DWORD o = q + i * 4; WORD v[7] = {0}; ReadProcessMemory(g_proc, (void *)(o + 0x396), v, 14, 0);
                    DWORD sel = 0; ReadProcessMemory(g_proc, (void *)(o + 0x384), &sel, 4, 0);
                    printf("%u %u %u %u %u %u %u sel %ld\n", v[0], v[1], v[2], v[3], v[4], v[5], v[6], (long)sel);
                }
            }
        }
        return 0;
    }
    if (!strcmp(cmd, "poke") && argc > 3) { /* poke <hexaddr> <u32>: WRITE a HotRod.exe global (state setup only; document every use) */
        HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0); PROCESSENTRY32 e = {sizeof e}; DWORD pid = 0;
        for (BOOL ok = Process32First(s, &e); ok; ok = Process32Next(s, &e)) if (!_stricmp(e.szExeFile, "HotRod.exe")) pid = e.th32ProcessID;
        CloseHandle(s);
        HANDLE h = pid ? OpenProcess(PROCESS_VM_WRITE | PROCESS_VM_OPERATION, FALSE, pid) : 0;
        DWORD v = strtoul(argv[3], 0, 0);
        return h && WriteProcessMemory(h, (void *)strtoul(argv[2], 0, 16), &v, 4, 0) ? 0 : 1;
    }
    if (!strcmp(cmd, "peek") && argc > 2) { /* peek <hexaddr> [f|d|i]: read a HotRod.exe global */
        HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0); PROCESSENTRY32 e = {sizeof e}; DWORD pid = 0;
        for (BOOL ok = Process32First(s, &e); ok; ok = Process32Next(s, &e)) if (!_stricmp(e.szExeFile, "HotRod.exe")) pid = e.th32ProcessID;
        CloseHandle(s);
        if (!pid || !(g_proc = OpenProcess(PROCESS_VM_READ, FALSE, pid))) return 1;
        DWORD ad = strtoul(argv[2], 0, 16); char t = argc > 3 ? argv[3][0] : 'i';
        if (t == 'f') printf("%.4f\n", rdf(ad)); else if (t == 'd') printf("%.4f\n", rdd(ad)); else printf("%ld\n", (long)rd32(ad));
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
