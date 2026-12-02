/* memlog.exe: log fields of a live HotRod.exe object through ReadProcessMemory (wineserver has ptrace rights;
 * Linux tools do not under Yama ptrace_scope=1).
 *   memlog <vtable-hex> <poll-ms> <seconds> <field>...
 * Finds the first object whose first dword == vtable in committed private RW memory, then every poll prints
 * "t_ms v1 v2 ..." when any value changed. field = [ptr-offset>]...offset:type, hex offsets, type f(float)|i(int32)
 * e.g. 180:f 14c:i 2e0:f d4>4c:f  (d4>4c = *(obj+0xd4) + 0x4c). */
#include <windows.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static HANDLE proc;

static DWORD findPid(const char *exe) {
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32 e = {sizeof e};
    DWORD pid = 0;
    for (BOOL ok = Process32First(s, &e); ok; ok = Process32Next(s, &e))
        if (!_stricmp(e.szExeFile, exe)) pid = e.th32ProcessID;
    CloseHandle(s);
    return pid;
}

static DWORD findObject(DWORD vtable) {
    static DWORD buf[1 << 16];
    MEMORY_BASIC_INFORMATION mi;
    for (DWORD a = 0x10000; a < 0x7fff0000 && VirtualQueryEx(proc, (void *)a, &mi, sizeof mi); a = (DWORD)mi.BaseAddress + mi.RegionSize) {
        if (mi.State != MEM_COMMIT || !(mi.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE)) || (mi.Protect & PAGE_GUARD)) continue;
        for (DWORD p = (DWORD)mi.BaseAddress; p < (DWORD)mi.BaseAddress + mi.RegionSize; p += sizeof buf) {
            SIZE_T n = 0, len = (DWORD)mi.BaseAddress + mi.RegionSize - p;
            if (len > sizeof buf) len = sizeof buf;
            if (!ReadProcessMemory(proc, (void *)p, buf, len, &n)) continue;
            for (SIZE_T i = 0; i < n / 4; i++)
                if (buf[i] == vtable) return p + i * 4;
        }
    }
    return 0;
}

static int readField(DWORD obj, const char *spec, char *out) {
    DWORD base = obj, v = 0;
    char tmp[64];
    strncpy(tmp, spec, sizeof tmp - 1); tmp[63] = 0;
    char *type = strchr(tmp, ':');
    if (type) *type++ = 0;
    char *tok = strtok(tmp, ">");
    while (tok) {
        char *next = strtok(NULL, ">");
        if (!ReadProcessMemory(proc, (void *)(base + strtoul(tok, 0, 16)), &v, 4, 0)) { strcpy(out, "?"); return 0; }
        if (next) base = v;
        tok = next;
    }
    if (type && *type == 'f') { float f; memcpy(&f, &v, 4); sprintf(out, "%.5g", f); }
    else sprintf(out, "%ld", (long)v);
    return 1;
}

int main(int argc, char **argv) {
    if (argc < 5) { fprintf(stderr, "usage: memlog <vtable-hex> <poll-ms> <seconds> <field>...\n"); return 2; }
    DWORD pid = findPid("HotRod.exe");
    if (!pid || !(proc = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, FALSE, pid))) { fprintf(stderr, "no HotRod.exe\n"); return 1; }
    DWORD vt = strtoul(argv[1], 0, 16), poll = atoi(argv[2]), dur = atoi(argv[3]) * 1000, obj = 0;
    DWORD mz = 0;
    if (!ReadProcessMemory(proc, (void *)0x400000, &mz, 2, 0) || mz != 0x5a4d) { fprintf(stderr, "ReadProcessMemory failed (%lu)\n", GetLastError()); return 1; }
    DWORD t0 = GetTickCount();
    while (!(obj = findObject(vt))) { if (GetTickCount() - t0 > dur) { fprintf(stderr, "object not found\n"); return 1; } Sleep(200); }
    printf("# pid %lu object 0x%08lx vtable 0x%08lx fields:", pid, obj, vt);
    for (int i = 4; i < argc; i++) printf(" %s", argv[i]);
    printf("\n"); fflush(stdout);
    char line[2048], last[2048] = "";
    FILE *raw = getenv("MEMLOG_RAW") ? fopen(getenv("MEMLOG_RAW"), "wb") : 0; /* optional raw object dumps */
    LARGE_INTEGER f, c0, c;
    QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c0);
    t0 = GetTickCount();
    while (GetTickCount() - t0 < dur) {
        line[0] = 0;
        for (int i = 4; i < argc; i++) { char v[32]; readField(obj, argv[i], v); strcat(line, " "); strcat(line, v); }
        if (strcmp(line, last)) {
            QueryPerformanceCounter(&c);
            double ms = (c.QuadPart - c0.QuadPart) * 1000.0 / f.QuadPart;
            printf("%.2f%s\n", ms, line); fflush(stdout);
            strcpy(last, line);
            if (raw) { /* record: float ms, obj[0x400], jeep[0x400] (jeep = *(obj+0xd4)) */
                static BYTE b[0x800]; DWORD jeep = 0; float fms = (float)ms;
                memset(b, 0, sizeof b);
                ReadProcessMemory(proc, (void *)obj, b, 0x400, 0);
                memcpy(&jeep, b + 0xd4, 4);
                if (jeep) ReadProcessMemory(proc, (void *)jeep, b + 0x400, 0x400, 0);
                fwrite(&fms, 4, 1, raw); fwrite(b, 1, sizeof b, raw); fflush(raw);
            }
        }
        Sleep(poll);
    }
    return 0;
}
