// modswap - GTA VI protagonist appearance research mod (Darner)
// Portions derived from "worldsmith by worldsmithh" (GPL-3.0-or-later):
// the native-handler scan, the script-thread hook and the Ctx calling
// convention are re-implemented from its published source.
#include <windows.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>

typedef uint64_t u64; typedef uint32_t u32; typedef uint16_t u16; typedef uint8_t u8;

#define TAG "modswap: "
static void logf(const char *fmt, ...) {
    char path[MAX_PATH]; DWORD n = GetEnvironmentVariableA("LOCALAPPDATA", path, MAX_PATH);
    if (!n || n >= MAX_PATH - 32) return;
    lstrcatA(path, "\\darner\\modswap.log");
    HANDLE h = CreateFileA(path, FILE_APPEND_DATA, FILE_SHARE_READ|FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    char line[1024]; int len = 0;
    DWORD t = GetTickCount();
    line[len++] = '['; line[len++] = '0' + (t/10000)%10; line[len++] = '0' + (t/1000)%10;
    line[len++] = '.'; line[len++] = '0' + (t/100)%10; line[len++] = '0' + (t/10)%10; line[len++] = ']'; line[len++] = ' ';
    va_list ap; va_start(ap, fmt);
    len += vsnprintf(line + len, sizeof(line) - len - 3, fmt, ap);
    va_end(ap);
    line[len++] = '\r'; line[len++] = '\n';
    DWORD w; SetFilePointer(h, 0, NULL, FILE_END); WriteFile(h, line, (DWORD)len, &w, NULL); CloseHandle(h);
}

static int sread(u64 addr, void *buf, size_t n) {
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery((LPCVOID)addr, &mbi, sizeof(mbi))) return 0;
    if (mbi.State != MEM_COMMIT) return 0;
    if (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return 0;
    u64 end = (u64)mbi.BaseAddress + mbi.RegionSize;
    if (addr + n > end) n = (size_t)(end - addr);
    if (!n) return 0;
    memcpy(buf, (const void *)addr, n);
    return (int)n;
}

typedef struct { u64 *args; u64 *ret; int argc; int retc; } Ctx;
typedef void (*native_fn)(Ctx *);

static HMODULE mods[2048];

static int is_game_image(u64 base) {
    u8 hdr[0x1000];
    if (sread(base, hdr, sizeof(hdr)) < 0x200) return 0;
    if (*(u16 *)hdr != 0x5a4d) return 0;
    u32 pe = *(u32 *)(hdr + 0x3c);
    if (pe + 0x200 > sizeof(hdr)) return 0;
    if (*(u32 *)(hdr + pe) != 0x00004550) return 0;
    if (*(u16 *)(hdr + pe + 0x18) != 0x20b) return 0;
    u32 size_of_image = *(u32 *)(hdr + pe + 0x18 + 56);
    if (size_of_image != 0x0b06d000u) return 0;
    u32 dbg_rva = *(u32 *)(hdr + pe + 0x18 + 112 + 6*8);
    u32 dbg_size = *(u32 *)(hdr + pe + 0x18 + 112 + 6*8 + 4);
    if (!dbg_rva || dbg_size < 28) return 0;
    u8 dbg[28*4];
    if (sread(base + dbg_rva, dbg, sizeof(dbg)) < 28) return 0;
    for (u32 k = 0; k < (dbg_size/28 > 4 ? 4 : dbg_size/28); k++) {
        u8 *e = dbg + k*28;
        if (*(u32 *)(e + 12) != 2) continue;
        u64 cv = base + *(u32 *)(e + 20);
        u8 c[24];
        if (sread(cv, c, sizeof(c)) < 24) continue;
        if (*(u32 *)c != 0x53445352) continue;
        static const u8 guid[16] = {0xba,0x12,0x69,0x2a,0x4f,0xeb,0x7f,0x42,0x4c,0x4c,0x44,0x20,0x50,0x44,0x42,0x2e};
        if (memcmp(c + 4, guid, 16) == 0 && *(u32 *)(c + 20) == 1) return 1;
    }
    return 0;
}

static u64 find_game_base(void) {
    DWORD need = 0;
    HANDLE proc = GetCurrentProcess();
    typedef BOOL (WINAPI *EnumFn)(HANDLE, HMODULE *, DWORD, LPDWORD);
    EnumFn ef = (EnumFn)GetProcAddress(GetModuleHandleA("kernel32.dll"), "K32EnumProcessModules");
    if (!ef) ef = (EnumFn)GetProcAddress(LoadLibraryA("psapi.dll"), "EnumProcessModules");
    if (ef && ef(proc, mods, sizeof(mods), &need)) {
        DWORD count = need / sizeof(HMODULE);
        for (DWORD i = 0; i < count && i < 2048; i++) {
            u64 b = (u64)mods[i];
            if (is_game_image(b)) return b;
        }
    }
    u64 at = 0x10000;
    while (at < 0x7fff00000000ull) {
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery((LPCVOID)at, &mbi, sizeof(mbi))) break;
        u64 base = (u64)mbi.BaseAddress;
        if (mbi.State == MEM_COMMIT && !(mbi.Protect & (PAGE_NOACCESS|PAGE_GUARD)) && (base & 0xffff) == 0) {
            if (is_game_image(base)) return base;
        }
        u64 next = base + mbi.RegionSize;
        if (next <= at) break;
        at = next;
    }
    return 0;
}

static int text_range(u64 base, u64 *lo, u64 *hi) {
    u8 hdr[0x1000];
    if (sread(base, hdr, sizeof(hdr)) < 0x200) return 0;
    u32 pe = *(u32 *)(hdr + 0x3c);
    u16 nsec = *(u16 *)(hdr + pe + 6);
    u16 optsz = *(u16 *)(hdr + pe + 20);
    for (u16 i = 0; i < nsec && i < 96; i++) {
        u8 *s = hdr + pe + 24 + optsz + i*40;
        if (memcmp(s, ".text", 5) == 0) {
            u32 vsize = *(u32 *)(s + 8), rva = *(u32 *)(s + 12);
            *lo = base + rva; *hi = base + rva + vsize; return 1;
        }
    }
    return 0;
}

#define HBITS 17
#define HSIZE (1u << HBITS)
static u64 h_key[HSIZE];
static u64 h_val[HSIZE];
static u32 h_used;

static void h_put(u64 id, u64 addr) {
    u32 i = (u32)((id * 0x9E3779B97F4A7C15ull) >> (64 - HBITS));
    for (u32 n = 0; n < 32; n++) {
        u32 j = (i + n) & (HSIZE - 1);
        if (h_key[j] == id) { h_val[j] = addr; return; }
        if (!h_key[j]) { h_key[j] = id; h_val[j] = addr; h_used++; return; }
    }
}
static u64 h_get(u64 id) {
    u32 i = (u32)((id * 0x9E3779B97F4A7C15ull) >> (64 - HBITS));
    for (u32 n = 0; n < 32; n++) {
        u32 j = (i + n) & (HSIZE - 1);
        if (h_key[j] == id) return h_val[j];
        if (!h_key[j]) return 0;
    }
    return 0;
}

static u32 scan_natives(u64 base) {
    u64 lo, hi;
    if (!text_range(base, &lo, &hi)) { logf(TAG "no .text section"); return 0; }
    u8 hdr[0x1000];
    if (sread(base, hdr, sizeof(hdr)) < 0x200) return 0;
    u32 pe = *(u32 *)(hdr + 0x3c);
    u32 pd_rva = *(u32 *)(hdr + pe + 0x18 + 112 + 3*8);
    u32 pd_size = *(u32 *)(hdr + pe + 0x18 + 112 + 3*8 + 4);
    if (!pd_rva || !pd_size) { logf(TAG "no .pdata"); return 0; }
    u32 count = pd_size / 12;
    u32 found = 0;
    for (u32 i = 0; i < count; i++) {
        u8 ent[12];
        if (sread(base + pd_rva + (u64)i*12, ent, 12) < 12) continue;
        u64 b = base + *(u32 *)(ent), e = base + *(u32 *)(ent + 4);
        if (b < lo || e > hi || e - b < 0x10) continue;
        u8 f[0x50];
        int got = sread(b, f, sizeof(f));
        if (got < 0x20) continue;
        int q = -1;
        for (int k = 0; k + 4 <= got; k++) {
            if (f[k] == 0x83 && f[k+1] == 0x79 && f[k+2] == 0x10 && f[k+3] == 0x00) { q = k; break; }
        }
        if (q < 0) continue;
        u64 tgt = 0;
        for (int k = q + 4; k < q + 16 && k + 6 < got; k++) {
            if (f[k] == 0x78) { tgt = (u64)((int64_t)(b + k + 2) + (int64_t)(int8_t)f[k+1]); break; }
            if (f[k] == 0x0f && f[k+1] == 0x88) { tgt = (u64)((int64_t)(b + k + 6) + (int64_t)*(int32_t *)(f + k + 2)); break; }
        }
        if (!tgt || tgt < lo || tgt + 24 > hi) continue;
        u8 c[24];
        if (sread(tgt, c, sizeof(c)) < 24) continue;
        for (int k = 0; k + 10 <= 14; k++) {
            if ((c[k] == 0x48 || c[k] == 0x49) && c[k+1] >= 0xb8 && c[k+1] <= 0xbf) {
                u64 id = *(u64 *)(c + k + 2);
                h_put(id, b); found++; break;
            }
        }
    }
    logf(TAG "native scan: %u handlers (table %u)", found, h_used);
    return found;
}

static u64 ncall(u64 id, const u64 *args, int argc, u64 out[4]) {
    u64 addr = h_get(id);
    if (!addr) return 1;
    u64 a[32]; memset(a, 0, sizeof(a));
    for (int i = 0; i < argc && i < 32; i++) a[i] = args[i];
    u64 r[16]; memset(r, 0, sizeof(r));
    Ctx ctx; ctx.args = a; ctx.ret = r; ctx.argc = argc; ctx.retc = 4;
    ((native_fn)addr)(&ctx);
    if (out) { out[0] = r[0]; out[1] = r[1]; out[2] = r[2]; out[3] = r[3]; }
    return 0;
}

/* ---- action: become a perschar (hashes from the published WorldSmith tables) ---- */
#define H_GET_PLAYER_INDEX        0x26A8372BB81C7A4Full
#define H_QUERY_PERSCHAR_FROM_HASH 0xCFF4391AEED220A9ull
#define H_PERSCHAR_PED_INDEX      0x9351E011CE38F58Eull
#define H_CHANGE_PLAYER_TO_PED    0x0AB768C90340657Cull

static u64 g_become_hash;
static volatile int g_become_done;
static volatile int g_become_tries;

static int read_cfg(u64 *hash) {
    char path[MAX_PATH]; DWORD n = GetEnvironmentVariableA("LOCALAPPDATA", path, MAX_PATH);
    if (!n || n >= MAX_PATH - 32) return 0;
    lstrcatA(path, "\\darner\\modswap.cfg");
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ|FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    char buf[512]; DWORD got = 0;
    ReadFile(h, buf, sizeof(buf)-1, &got, NULL); CloseHandle(h);
    buf[got] = 0;
    char *p = strstr(buf, "become=");
    if (!p) return 0;
    p += 7;
    while (*p == ' ') p++;
    u64 v = 0; int any = 0;
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
    for (;;) {
        char c = *p++;
        int d = -1;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
        if (d < 0) break;
        v = (v << 4) | (u64)d; any = 1;
    }
    *hash = v;
    return any;
}

static void run_become(void) {
    if (g_become_done) return;
    u64 want;
    if (!read_cfg(&want) || !want) { g_become_done = 1; return; }
    g_become_tries++;
    logf(TAG "become: try %d target perschar %llx", g_become_tries, (unsigned long long)want);
    u64 out[4];
    if (ncall(H_GET_PLAYER_INDEX, NULL, 0, out) != 0) { logf(TAG "become: GET_PLAYER_INDEX failed"); return; }
    u64 player = out[0];
    logf(TAG "become: player index %llu", (unsigned long long)player);
    u64 qargs[2] = { want, 0 };
    if (ncall(H_QUERY_PERSCHAR_FROM_HASH, qargs, 1, out) != 0 || out[0] == 0) {
        logf(TAG "become: QUERY_PERSCHAR returned %llu/%llu (retry later)", (unsigned long long)out[0], (unsigned long long)out[1]);
        return;
    }
    u64 i0 = out[0], i1 = out[1];
    logf(TAG "become: perschar handle %llu.%llu", (unsigned long long)i0, (unsigned long long)i1);
    u64 pargs[2] = { i0, i1 };
    if (ncall(H_PERSCHAR_PED_INDEX, pargs, 2, out) != 0 || out[0] == 0) {
        logf(TAG "become: GET_PERSCHAR_PED_INDEX failed (%llu)", (unsigned long long)out[0]);
        return;
    }
    u64 p0 = out[0], p1 = out[1];
    logf(TAG "become: ped %llu.%llu", (unsigned long long)p0, (unsigned long long)p1);
    u64 ch[6] = { player, p0, p1, 0, 0, 0 };
    if (ncall(H_CHANGE_PLAYER_TO_PED, ch, 6, out) != 0) { logf(TAG "become: CHANGE_PLAYER_TO_PED failed"); return; }
    logf(TAG "become: CHANGE_PLAYER_TO_PED ok");
    g_become_done = 1;
    u64 after[4];
    if (ncall(0x6471F11FF69D8A77ull, NULL, 0, after) == 0)
        logf(TAG "become: PLAYER_PED_ID now %llu %llu", (unsigned long long)after[0], (unsigned long long)after[1]);
}

/* ---- generic calls from config: lines call=<hash>,<arg>,<arg>... ---- */
#define MAX_CALLS 8
typedef struct { u64 hash; int argc; u64 args[6]; int done; } GenCall;
static GenCall g_calls[MAX_CALLS];
static int g_call_count;

static int parse_hex(const char **pp, u64 *out) {
    const char *p = *pp;
    while (*p == ' ' || *p == '\t') p++;
    u64 v = 0; int any = 0;
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
    for (;;) {
        char c = *p++;
        int d = -1;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
        if (d < 0) { p--; break; }
        v = (v << 4) | (u64)d; any = 1;
    }
    *out = v; *pp = p;
    return any;
}

static void load_calls(void) {
    char path[MAX_PATH]; DWORD n = GetEnvironmentVariableA("LOCALAPPDATA", path, MAX_PATH);
    if (!n || n >= MAX_PATH - 32) return;
    lstrcatA(path, "\\darner\\modswap.cfg");
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ|FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    static char buf[8192]; DWORD got = 0;
    ReadFile(h, buf, sizeof(buf)-1, &got, NULL); CloseHandle(h);
    buf[got] = 0;
    char *line = buf;
    while (line && *line && g_call_count < MAX_CALLS) {
        char *eol = strchr(line, '\n');
        if (eol) *eol = 0;
        if (strncmp(line, "call=", 5) == 0) {
            const char *p = line + 5;
            GenCall *c = &g_calls[g_call_count];
            memset(c, 0, sizeof(*c));
            if (parse_hex(&p, &c->hash)) {
                while (*p && c->argc < 6) {
                    u64 v;
                    if (*p == ',') p++;
                    if (!parse_hex(&p, &v)) break;
                    c->args[c->argc++] = v;
                    while (*p == ' ') p++;
                }
                g_call_count++;
            }
        }
        line = eol ? eol + 1 : 0;
    }
    if (g_call_count) logf(TAG "cfg: %d generic calls loaded", g_call_count);
}

static void run_calls(void) {
    for (int i = 0; i < g_call_count; i++) {
        GenCall *c = &g_calls[i];
        if (c->done) continue;
        c->done = 1;
        u64 out[4];
        int rc = ncall(c->hash, c->args, c->argc, out);
        logf(TAG "call %llx(%d) rc=%d -> %llu %llu %llu %llu", (unsigned long long)c->hash, c->argc, rc,
             (unsigned long long)out[0], (unsigned long long)out[1], (unsigned long long)out[2], (unsigned long long)out[3]);
    }
}
/* ---- live commands: %LOCALAPPDATA%\darner\modswap.cmd, consumed every 300 ticks ---- */
static void log_model(const char *tag) {
    u64 ped[4], out[4];
    if (ncall(0x6471F11FF69D8A77ull, NULL, 0, ped) != 0) return;
    u64 ea[2] = { ped[0], ped[1] };
    if (ncall(0x6DEF2C9A2589560Cull, ea, 2, out) == 0)
        logf(TAG "%s: model=%08x ped=%llx.%llx", tag, (unsigned)out[0], (unsigned long long)ped[0], (unsigned long long)ped[1]);
}

static void do_setmodel(u64 model, int flag) {
    u64 out[4];
    log_model("before");
    u64 rq[2] = { model, 1 };
    ncall(0x9DB903CF05D701C5ull, rq, 2, out);
    int loaded = 0;
    for (int i = 0; i < 100; i++) {
        u64 hl[1] = { model };
        if (ncall(0x622A2E49ED7C4747ull, hl, 1, out) == 0 && out[0]) { loaded = 1; break; }
        Sleep(50);
    }
    logf(TAG "setmodel: %08x loaded=%d flag=%d", (unsigned)model, loaded, flag);
    u64 a[3] = { 0, model, (u64)flag };
    logf(TAG "setmodel: SET_PLAYER_MODEL rc=%d", ncall(0x895CEAF912BFC7FFull, a, 3, out));
    for (int i = 0; i < 40; i++) {
        Sleep(100);
        log_model("poll");
    }
}

static u64 v3pack(float x, float y, float z) {
    u32 a = 0, b = 0, c = 0;
    memcpy(&a, &x, 4); memcpy(&b, &y, 4); memcpy(&c, &z, 4);
    return ((u64)a) | (((u64)b) << 32);
}
static u64 v3pack2(float z) { u32 c = 0; memcpy(&c, &z, 4); return (u64)c; }

static void set_model_and_poll(u64 model, int flag) {
    u64 out[4];
    log_model("before");
    u64 rq[2] = { model, 1 };
    ncall(0x9DB903CF05D701C5ull, rq, 2, out);
    logf(TAG "set: model=%08x flag=%d", (unsigned)model, flag);
    u64 a[3] = { 0, model, (u64)flag };
    logf(TAG "set: rc=%d", ncall(0x895CEAF912BFC7FFull, a, 3, out));
    for (int i = 0; i < 30; i++) { Sleep(100); if (i % 5 == 0) log_model("poll"); }
}

static void cmd_setjason(void) {
    u64 out[4], ped[4];
    if (ncall(0xDA47D31E9BE29968ull, NULL, 0, ped) != 0) { logf(TAG "setjason: no handler"); return; }
    logf(TAG "setjason: secondary ped %llx.%llx", (unsigned long long)ped[0], (unsigned long long)ped[1]);
    if (!ped[0]) { logf(TAG "setjason: no secondary player"); return; }
    u64 ea[2] = { ped[0], ped[1] };
    if (ncall(0x6DEF2C9A2589560Cull, ea, 2, out) != 0) return;
    logf(TAG "setjason: secondary model %08x", (unsigned)out[0]);
    if (out[0]) set_model_and_poll((u32)out[0], 0);
}

static void cmd_setnpc(void) {
    u64 out[4], ped[4];
    if (ncall(0x6471F11FF69D8A77ull, NULL, 0, ped) != 0) return;
    u64 ea[2] = { ped[0], ped[1] };
    if (ncall(0x6C660BB25792A0F9ull, ea, 2, out) != 0) { logf(TAG "setnpc: coords failed"); return; }
    float x, y, z;
    u32 lo = (u32)out[0], hi = (u32)(out[0] >> 32), zz = (u32)out[1];
    memcpy(&x, &lo, 4); memcpy(&y, &hi, 4); memcpy(&z, &zz, 4);
    logf(TAG "setnpc: at %.1f %.1f %.1f", x, y, z);
    u64 found = 0;
    u64 a[9] = { v3pack(x, y, z), v3pack2(z), 0x41a00000u, 1, 1, (u64)(uintptr_t)&found, 1, 1, 1 };
    /* GET_CLOSEST_PED(vector3, float, bool, bool, any*, bool, bool, bool, bool) */
    if (ncall(0x58807E9B3CC54789ull, a, 9, out) != 0) { logf(TAG "setnpc: no handler"); return; }
    logf(TAG "setnpc: found=%llx ret=%llu", (unsigned long long)found, (unsigned long long)out[0]);
    if (!found) return;
    u64 na[2] = { found, 0 };
    /* try both as single handle and as pair */
    if (ncall(0x6DEF2C9A2589560Cull, na, 2, out) != 0) return;
    logf(TAG "setnpc: npc model %08x", (unsigned)out[0]);
    if (out[0]) set_model_and_poll((u32)out[0], 0);
}

static u64 g_base;

/* ---- appearance components (head/body kits) via game functions ---- */
#define RVA_APPEARANCE   0x050A16E0ull
#define RVA_KIT_DEF      0x00065FB0ull
#define RVA_MODEL_OUTFITS 0x00FB4C70ull

static u64 gcall(u64 rva, u64 a, u64 b) {
    typedef u64 (*fn_t)(u64, u64);
    fn_t f = (fn_t)(g_base + rva);
    return f(a, b);
}

static u64 player_ped_ptr(void) {
    u64 lp = 0;
    if (sread(g_base + 0x0AB56E38ull, &lp, 8) < 8 || !lp) return 0;
    u32 handle = 0;
    if (sread(lp + 0x9c, &handle, 4) < 4) return 0;
    u32 idx = handle & 0x1ffff;
    u64 pool = 0;
    if (sread(g_base + 0x0ABB6918ull, &pool, 8) < 8 || !pool) return 0;
    u64 storage = 0; u32 elem = 0;
    if (sread(pool, &storage, 8) < 8 || sread(pool + 8, &elem, 4) < 4) return 0;
    if (!storage || !elem) return 0;
    return storage + (u64)idx * (u64)elem;
}

static void dump_components(void) {
    u64 ped = player_ped_ptr();
    if (!ped) { logf(TAG "comp: no ped"); return; }
    u32 handle = 0;
    sread(ped + 0x9c, &handle, 4);
    u64 comp = gcall(RVA_APPEARANCE, (u64)handle, 0);
    if (!comp) { logf(TAG "comp: no appearance (%08x)", handle); return; }
    int n = 0;
    sread(comp + 0x160, &n, 4);
    if (n < 0 || n > 256) n = 0;
    logf(TAG "comp: ped=%llx handle=%08x comp=%llx n=%d", (unsigned long long)ped, handle, (unsigned long long)comp, n);
    for (int i = 0; i < n; i++) {
        u64 chunk = 0;
        sread(comp + 0x168 + (u64)(i / 3) * 8, &chunk, 8);
        if (!chunk) continue;
        u64 item = 0;
        sread(chunk + (u64)(i % 3) * 40 + 8, &item, 8);
        if (!item) continue;
        u32 kit = 0, var = 0;
        sread(item, &kit, 4);
        sread(item + 4, &var, 4);
        u64 d = gcall(RVA_KIT_DEF, 0, (u64)kit);
        u32 ident = 0, tag = 0;
        if (d) { sread(d + 0x24, &ident, 4); sread(d + 0x1c, &tag, 4); }
        logf(TAG "comp[%d]: kit=%08x var=%08x item=%08x tag=%08x", i, kit, var, ident, tag);
    }
}

static u64 gcall3(u64 rva, u64 a, u64 b, u64 c) {
    typedef u64 (*fn3_t)(u64, u64, u64);
    return ((fn3_t)(g_base + rva))(a, b, c);
}

static void outfit_test(void) {
    u64 ped = player_ped_ptr();
    if (!ped) { logf(TAG "ot: no ped"); return; }
    u64 h[2]; h[0] = 0; h[1] = 0;
    gcall3(0x002A6520ull, ped, (u64)(uintptr_t)h, 2);
    logf(TAG "ot: ped=%llx handle=%016llx %016llx", (unsigned long long)ped,
         (unsigned long long)h[0], (unsigned long long)h[1]);
    u64 out[4]; u64 a1[4];
    a1[0] = h[0]; a1[1] = h[1]; a1[2] = 0; a1[3] = 0;
    ncall(0xD1F0E9882BD42914ull, a1, 2, out);
    logf(TAG "ot: DOES_ENTITY_EXIST -> %llu %llu", out[0], out[1]);
    ncall(0x6DEF2C9A2589560Cull, a1, 2, out);
    logf(TAG "ot: GET_ENTITY_MODEL -> %016llx %016llx", (unsigned long long)out[0], (unsigned long long)out[1]);
    ncall(0xC2AFEF69CD5E1C47ull, a1, 2, out);
    logf(TAG "ot: PERSCHAR_INDEX -> %016llx %016llx", (unsigned long long)out[0], (unsigned long long)out[1]);
    u64 idx = out[0];
    if (idx) {
        u64 a2[4]; a2[0] = idx; a2[1] = 0; a2[2] = 0; a2[3] = 0;
        ncall(0x8213FCAC2369AA2Bull, a2, 1, out);
        logf(TAG "ot: PERSCHAR_OUTFIT -> %016llx %016llx", (unsigned long long)out[0], (unsigned long long)out[1]);
        u64 a3[4]; a3[0] = idx; a3[1] = 0x8241E9C0ull; a3[2] = 0; a3[3] = 0;
        ncall(0x12E2F421D207632Dull, a3, 2, out);
        logf(TAG "ot: SET_PERSCHAR_OUTFIT issued");
    }
}

static void outfits_cmd(void) {
    u64 ped = player_ped_ptr();
    if (!ped) { logf(TAG "of: no ped"); return; }
    u64 h[2]; h[0] = 0; h[1] = 0;
    gcall3(0x002A6520ull, ped, (u64)(uintptr_t)h, 2);
    u64 a1[4]; a1[0] = h[0]; a1[1] = h[1]; a1[2] = 0; a1[3] = 0;
    u64 out[4];
    ncall(0xC876053467457493ull, a1, 2, out);
    logf(TAG "of: equipped outfit -> %08x", (unsigned)(out[0] & 0xffffffffu));
    static const u64 keys[2] = { 0x6B13B6B43F959856ull, 0x95460BFDB3907738ull };
    for (int k = 0; k < 2; k++) {
        u64 l = gcall(0x00FB4C70ull, keys[k], 0);
        if (!l) { logf(TAG "of: model %016llx -> no list", (unsigned long long)keys[k]); continue; }
        u32 n = 0; sread(l + 4, &n, 4);
        u64 at = 0; sread(l + 8, &at, 8);
        logf(TAG "of: model %016llx n=%u at=%llx", (unsigned long long)keys[k], n, (unsigned long long)at);
        for (u32 i = 0; i < n && i < 16; i++) {
            u32 v = 0;
            if (at) sread(at + (u64)i * 0x20, &v, 4);
            logf(TAG "of:  [%u] %08x", i, v);
        }
    }
}

/* ---- script task machinery (ported from "worldsmith by worldsmithh", GPL-3.0-or-later) ---- */
#define RVA_PIN   0x0381A110ull
#define RVA_UNPIN 0x0205D410ull
#define TASK_OUTFIT 0xFB5F29C7C0D2C90Full
#define H_REQUEST_OUTFIT_FROM_PED 0x0D705C30D6E46F42ull
#define H_APPLY_INVENTORY_ITEM_TO_PED 0x33E80177B03DA5B6ull
#define H_RELEASE_OUTFIT 0x73D9CF64D8561193ull
#define H_REQUEST_OUTFIT_FOR_PED_FROM_KIT 0xAAB1DA038E5C18C0ull

static u64 g_wo_holder[4];
static u64 g_wo_ped[2];
static volatile LONG g_wo_state; /* 0 idle, 1 pending, 2 done */
static u32 g_wo_outfit;
static int g_wo_tries;
static u64 g_wo_flags;
static volatile LONG g_wo_auto;
static u32 g_wo_auto_outfit;
static volatile LONG g_loop_ms = 3000;
static volatile LONG g_outfit_idx = -1;
static volatile LONG64 g_ms_last;
static volatile LONG64 g_wo_last;

static u64 script_block(void) {
    u64 t = 0;
    __asm__ volatile("movq %%gs:0x58, %0" : "=r"(t));
    if (!t) return 0;
    for (int i = 0; i < 64; i++) {
        u64 b = 0;
        if (sread(t + 8 * (u64)i, &b, 8) < 8 || !b) continue;
        u64 c = 0;
        if (sread(b + 0x1478, &c, 8) < 8 || !c) continue;
        u64 d = 0;
        if (sread(c, &d, 8) < 8) continue;
        if (d > g_base && d < g_base + 0x10000000ull) return b;
    }
    return 0;
}

static u64 script_program(void) {
    u64 b = script_block();
    if (!b) return 0;
    u64 ctx = 0;
    if (sread(b + 0x1478, &ctx, 8) < 8 || !ctx) return 0;
    u64 vt = 0;
    if (sread(ctx, &vt, 8) < 8 || !vt) return 0;
    u64 fn = 0;
    if (sread(vt + 0x20, &fn, 8) < 8 || !fn) return 0;
    typedef u64 (*fn1_t)(u64);
    return ((fn1_t)fn)(ctx);
}

static int find_token(u64 hash, u32 *out) {
    u64 prog = script_program();
    if (!prog) return 0;
    u64 tab = 0; u32 count = 0;
    if (sread(prog + 0x148, &tab, 8) < 8 || !tab) return 0;
    if (sread(prog + 0x144, &count, 4) < 4) return 0;
    for (u32 i = 0; i < count && i < 64; i++) {
        u64 m = 0; u32 first = 0, end = 0;
        sread(tab + (u64)i * 24, &m, 8);
        sread(tab + (u64)i * 24 + 16, &first, 4);
        sread(tab + (u64)i * 24 + 20, &end, 4);
        if (!m) continue;
        u64 recs = 0;
        if (sread(m + 0x30, &recs, 8) < 8 || !recs) continue;
        for (u32 k = first; k < end; k++) {
            u64 h = 0;
            if (sread(recs + (u64)(k - first) * 136 + 0x10, &h, 8) < 8) continue;
            if (h == hash) { *out = k; return 1; }
        }
    }
    return 0;
}

static u64 resolve_handle(u32 handle) {
    u64 b = script_block();
    if (!b) return 0;
    u64 ctx = 0;
    if (sread(b + 0x1470, &ctx, 8) < 8 || !ctx) return 0;
    u64 slots = 0; u32 stride = 0;
    if (sread(ctx + 0x1610, &slots, 8) < 8 || !slots) return 0;
    if (sread(ctx + 0x161c, &stride, 4) < 4 || !stride) return 0;
    u64 v = 0;
    u64 idx = (u64)((handle >> 4) & 0xffffff);
    if (sread(slots + idx * (u64)stride, &v, 8) < 8) return 0;
    return v & 0x00ffffffffffffffull;
}

static void task_poll(void) {
    if (g_wo_state != 1) return;
    u64 at = resolve_handle((u32)g_wo_holder[0]);
    if (!at) { if (++g_wo_tries > 600) { g_wo_state = 3; logf(TAG "wo: resolve failed"); } return; }
    u8 q[0x40];
    if (sread(at, q, 0x40) < 0x40) return;
    if (q[0x12] != 5) { if (++g_wo_tries > 600) { g_wo_state = 3; logf(TAG "wo: timeout status %u", (unsigned)q[0x12]); } return; }
    typedef void (*fn1v_t)(void *);
    ((fn1v_t)(g_base + RVA_UNPIN))(g_wo_holder);
    logf(TAG "wo: raw q %02x %02x %02x %02x %02x %02x %02x %02x | %02x %02x %02x %02x %02x %02x %02x %02x",
         q[0],q[1],q[2],q[3],q[4],q[5],q[6],q[7],q[8],q[9],q[10],q[11],q[12],q[13],q[14],q[15]);
    logf(TAG "wo: raw q16 %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x",
         q[16],q[17],q[18],q[19],q[20],q[21],q[22],q[23],q[24],q[25],q[26],q[27],q[28],q[29],q[30],q[31]);
    logf(TAG "wo: raw q32 %02x %02x %02x %02x %02x %02x %02x %02x | %02x %02x %02x %02x %02x %02x %02x %02x",
         q[32],q[33],q[34],q[35],q[36],q[37],q[38],q[39],q[40],q[41],q[42],q[43],q[44],q[45],q[46],q[47]);
    logf(TAG "wo: raw q48 %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x",
         q[48],q[49],q[50],q[51],q[52],q[53],q[54],q[55],q[56],q[57],q[58],q[59],q[60],q[61],q[62],q[63]);
    u64 err = *(u64 *)(q + 0x20);
    u64 e0 = *(u64 *)(q + 0x28), e1 = *(u64 *)(q + 0x30);
    logf(TAG "wo: outfit task done err=%llu handle=%016llx %016llx", (unsigned long long)err,
         (unsigned long long)e0, (unsigned long long)e1);
    if (err == 0 && (e0 || e1)) {
        u64 a[8]; u64 out[4];
        a[0] = g_wo_ped[0]; a[1] = g_wo_ped[1]; a[2] = e0; a[3] = e1; a[4] = g_wo_flags; a[5] = 0;
        u64 arc = ncall(H_APPLY_INVENTORY_ITEM_TO_PED, a, 5, out);
        logf(TAG "wo: apply rc=%llu -> %llu %llu", (unsigned long long)arc, (unsigned long long)out[0], (unsigned long long)out[1]);
        u64 r[2]; r[0] = e0; r[1] = e1;
        ncall(H_RELEASE_OUTFIT, r, 2, out);
    }
    g_wo_state = 2;
}

static void ped_handle(u64 h[2]) {
    h[0] = 0; h[1] = 0;
    u64 ped = player_ped_ptr();
    if (!ped) return;
    gcall3(0x002A6520ull, ped, (u64)(uintptr_t)h, 2);
}

static void wear_request(u32 outfit);

static volatile LONG64 g_swap_tgt;

static void write_current(u32 hash) {
    char path[MAX_PATH]; DWORD n = GetEnvironmentVariableA("LOCALAPPDATA", path, MAX_PATH);
    if (!n || n >= MAX_PATH - 32) return;
    lstrcatA(path, "\\darner\\current_outfit.txt");
    HANDLE h = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    char b[16]; int len = snprintf(b, sizeof(b), "%08x\n", hash);
    DWORD w = 0; WriteFile(h, b, (DWORD)len, &w, NULL); CloseHandle(h);
}

static void next_outfit(void) {
    u64 l = gcall(0x00FB4C70ull, (u64)g_swap_tgt, 0);
    if (!l) { logf(TAG "no: no outfit list"); return; }
    u32 n = 0; sread(l + 4, &n, 4);
    u64 at = 0; sread(l + 8, &at, 8);
    if (!n || !at) { logf(TAG "no: empty list"); return; }
    LONG idx = InterlockedIncrement(&g_outfit_idx);
    if (idx < 0) idx = 0;
    idx %= (LONG)n;
    u32 o = 0;
    if (sread(at + (u64)idx * 0x20, &o, 4) < 4 || !o) { logf(TAG "no: bad entry"); return; }
    logf(TAG "no: outfit %d/%u = %08x", (int)idx + 1, n, o);
    g_wo_flags = 0;
    g_wo_auto_outfit = o;   /* keep the loop on the outfit the user chose */
    write_current(o);
    wear_request(o);
}

static void wear_auto_step(void) {
    if (!g_wo_auto) return;
    if (g_wo_state == 1) return;
    u64 h[2];
    ped_handle(h);
    if (!h[0] && !h[1]) return;
    u64 a[4]; u64 out[4];
    a[0] = h[0]; a[1] = h[1]; a[2] = 0; a[3] = 0;
    if (ncall(0xC876053467457493ull, a, 2, out) != 0) return;
    u32 cur = (u32)(out[0] & 0xffffffffu);
    if (cur != g_wo_auto_outfit) {
        logf(TAG "wo: auto re-dress (cur %08x -> %08x)", cur, g_wo_auto_outfit);
        g_wo_flags = 0;
        wear_request(g_wo_auto_outfit);
    }
}

static void wear_request(u32 outfit) {
    if (g_wo_state == 1) { logf(TAG "wo: already pending"); return; }
    u64 ped = player_ped_ptr();
    if (!ped) { logf(TAG "wo: no ped"); return; }
    u64 h[2]; h[0] = 0; h[1] = 0;
    gcall3(0x002A6520ull, ped, (u64)(uintptr_t)h, 2);
    if (!h[0] && !h[1]) { logf(TAG "wo: no handle"); return; }
    u32 token = 0;
    if (!find_token(TASK_OUTFIT, &token) || token == 0) { logf(TAG "wo: no outfit task token"); return; }
    u64 a[8]; u64 out[4];
    if (g_wo_flags == 2) {
        a[0] = h[0]; a[1] = h[1]; a[2] = (u64)outfit; a[3] = 0; a[4] = 0; a[5] = (u64)token;
        if (ncall(H_REQUEST_OUTFIT_FOR_PED_FROM_KIT, a, 6, out) != 0) { logf(TAG "wo: kit native missing"); return; }
    } else {
        a[0] = h[0]; a[1] = h[1]; a[2] = (u64)outfit; a[3] = 0; a[4] = (u64)token; a[5] = 0;
        if (ncall(H_REQUEST_OUTFIT_FROM_PED, a, 5, out) != 0) { logf(TAG "wo: outfit native missing"); return; }
    }
    u64 task = out[0];
    if (!task) { logf(TAG "wo: no task"); return; }
    memset(g_wo_holder, 0, sizeof(g_wo_holder));
    typedef void (*fn2v_t)(void *, u64);
    ((fn2v_t)(g_base + RVA_PIN))(g_wo_holder, task);
    if ((u32)g_wo_holder[0] == 0) { logf(TAG "wo: pin failed"); return; }
    g_wo_ped[0] = h[0]; g_wo_ped[1] = h[1];
    g_wo_outfit = outfit; g_wo_tries = 0; g_wo_state = 1;
    g_wo_auto_outfit = outfit;  /* any explicit wear becomes the loop target */
    write_current(outfit);
    logf(TAG "wo: requested outfit %08x token %u task %llx holder %llx", outfit, token,
         (unsigned long long)task, (unsigned long long)g_wo_holder[0]);
}

static void outfit_dump(void) {
    static const u64 keys[3] = { 0x6B13B6B43F959856ull, 0x95460BFDB3907738ull, 0x63073D1EE4A0783Aull };
    for (int k = 0; k < 3; k++) {
        u64 l = gcall(0x00FB4C70ull, keys[k], 0);
        if (!l) { logf(TAG "od: model %016llx no list", (unsigned long long)keys[k]); continue; }
        u32 n = 0; sread(l + 4, &n, 4);
        u64 at = 0; sread(l + 8, &at, 8);
        logf(TAG "od: model %016llx n=%u at=%llx", (unsigned long long)keys[k], n, (unsigned long long)at);
        for (u32 i = 0; i < n && i < 9; i++) {
            u8 e[0x20]; memset(e, 0, sizeof(e));
            sread(at + (u64)i * 0x20, e, 0x20);
            logf(TAG "od: [%u] %08x %08x %08x %08x %08x %08x %08x %08x", i,
                 *(u32*)(e+0), *(u32*)(e+4), *(u32*)(e+8), *(u32*)(e+12),
                 *(u32*)(e+16), *(u32*)(e+20), *(u32*)(e+24), *(u32*)(e+28));
            for (int p = 0; p < 4; p++) {
                u64 v = *(u64*)(e + p * 8);
                if (v > 0x10000ull && v < 0x7fffffffffffull) {
                    u8 sub[0x80];
                    if (sread(v, sub, sizeof(sub)) >= 0x40) {
                        logf(TAG "od:  [%u].%d ptr %llx -> %08x %08x %08x %08x | %08x %08x %08x %08x",
                             i, p, (unsigned long long)v,
                             *(u32*)(sub+0), *(u32*)(sub+4), *(u32*)(sub+8), *(u32*)(sub+12),
                             *(u32*)(sub+16), *(u32*)(sub+20), *(u32*)(sub+24), *(u32*)(sub+28));
                    }
                }
            }
        }
    }
}

static void mi_dump(void) {
    static const u64 keys[2] = { 0x6B13B6B43F959856ull, 0x95460BFDB3907738ull };
    for (int k = 0; k < 2; k++) {
        u64 mi = gcall(0x000BF810ull, keys[k], 0);
        logf(TAG "mi: key %016llx -> %llx", (unsigned long long)keys[k], (unsigned long long)mi);
        if (!mi) continue;
        u8 b[0x140];
        if (sread(mi, b, sizeof(b)) < 0x40) { logf(TAG "mi: unreadable"); continue; }
        for (int i = 0; i < 0x140; i += 0x20) {
            logf(TAG "mi: +%03x %08x %08x %08x %08x %08x %08x %08x %08x", i,
                 *(u32*)(b+i), *(u32*)(b+i+4), *(u32*)(b+i+8), *(u32*)(b+i+12),
                 *(u32*)(b+i+16), *(u32*)(b+i+20), *(u32*)(b+i+24), *(u32*)(b+i+28));
        }
    }
}

static u64 g_mi_addr;
static u8 g_mi_backup[0x200];
static volatile LONG g_mi_saved;

static int swrite(u64 a, const void *b, size_t n) {
    DWORD old = 0;
    if (!VirtualProtect((void *)(uintptr_t)a, n, PAGE_READWRITE, &old)) return 0;
    memcpy((void *)(uintptr_t)a, b, n);
    DWORD tmp = 0;
    VirtualProtect((void *)(uintptr_t)a, n, old, &tmp);
    return 1;
}

static void mi_swap(void) {
    u64 a = gcall(0x000BF810ull, 0x6B13B6B43F959856ull, 0);
    u64 b = gcall(0x000BF810ull, 0x95460BFDB3907738ull, 0);
    logf(TAG "mis: lucia=%llx mandy=%llx", (unsigned long long)a, (unsigned long long)b);
    if (!a || !b) return;
    if (!g_mi_saved) {
        if (sread(a, g_mi_backup, sizeof(g_mi_backup)) < (int)sizeof(g_mi_backup)) { logf(TAG "mis: cannot read"); return; }
        g_mi_addr = a; InterlockedExchange(&g_mi_saved, 1);
        logf(TAG "mis: backup saved");
    }
    u8 buf[0x200];
    if (sread(b, buf, sizeof(buf)) < (int)sizeof(buf)) { logf(TAG "mis: cannot read mandy"); return; }
    memcpy(buf + 0x60, g_mi_backup + 0x60, 0x10);
    if (swrite(a, buf, sizeof(buf))) logf(TAG "mis: swapped (key kept)");
    else logf(TAG "mis: write failed");
}

static void mi_restore(void) {
    if (!g_mi_saved) { logf(TAG "mis: nothing to restore"); return; }
    if (swrite(g_mi_addr, g_mi_backup, sizeof(g_mi_backup))) logf(TAG "mis: restored");
    else logf(TAG "mis: restore failed");
}

static void key_patch(void) {
    u64 pe = 0;
    u32 nsec = 0, optsz = 0;
    if (sread(g_base + 0x3c, &pe, 4) < 4) return;
    pe &= 0xffffffffull;
    if (sread(g_base + pe + 6, &nsec, 2) < 2) return;
    if (sread(g_base + pe + 20, &optsz, 2) < 2) return;
    u64 sec = g_base + pe + 24 + optsz;
    u64 lo = 0, hi = 0;
    for (u32 i = 0; i < nsec; i++) {
        char name[9]; memset(name, 0, sizeof(name));
        if (sread(sec + i * 40, name, 8) < 8) break;
        if (memcmp(name, ".text", 5) == 0) {
            u32 vsz = 0, rva = 0;
            sread(sec + i * 40 + 8, &vsz, 4);
            sread(sec + i * 40 + 12, &rva, 4);
            lo = g_base + rva; hi = lo + vsz;
            break;
        }
    }
    if (!lo || hi <= lo) { logf(TAG "kp: no .text"); return; }
    u64 lucia = 0x6B13B6B43F959856ull, mandy = 0x95460BFDB3907738ull;
    u8 key[8], newk[8];
    memcpy(key, &lucia, 8); memcpy(newk, &mandy, 8);
    int patched = 0;
    static u64 hits[32];
    int nhits = 0;
    u8 buf[0x10000];
    for (u64 at = lo; at + 10 <= hi && nhits < 32; ) {
        u32 chunk = (u32)((hi - at) < sizeof(buf) ? (hi - at) : sizeof(buf));
        int got = sread(at, buf, chunk);
        if (got < 10) { at += 0x1000; continue; }
        for (u32 k = 0; k + 10 <= (u32)got && nhits < 32; k++) {
            if ((buf[k] == 0x48 || buf[k] == 0x49 || buf[k] == 0x4c || buf[k] == 0x4d) &&
                buf[k+1] >= 0xb8 && buf[k+1] <= 0xbf && memcmp(buf + k + 2, key, 8) == 0) {
                hits[nhits++] = at + k;
            }
        }
        at += got - 16;
    }
    logf(TAG "kp: %d code sites with lucia key", nhits);
    for (int i = 0; i < nhits; i++) {
        if (swrite(hits[i] + 2, newk, 8)) patched++;
        logf(TAG "kp: [%d] %llx", i, (unsigned long long)hits[i]);
    }
    logf(TAG "kp: patched %d/%d", patched, nhits);
}

/* ---- model entry redirect (ported from smokingonthatgeorgebush/larp-model-swap, GPL-3.0-or-later) ---- */
#define RVA_MAP_COUNT   0x76D5CD4ull
#define RVA_MAP_BUCKETS 0x76D5CD8ull
#define RVA_TABLE_PTR   0x76D5C98ull
#define RVA_TABLE_STEP  0x76D5CA0ull
#define RVA_VALID_PTR   0x76D5CC0ull
#define SWAP_SRC 0x6B13B6B43F959856ull /* source (player to be changed) */
#define SWAP_TGT_MANDY 0x95460BFDB3907738ull
#define SWAP_TGT_VICKI 0x63073D1EE4A0783Aull
static volatile LONG64 g_swap_tgt = (LONG64)SWAP_TGT_MANDY;

static u64 map_entry(u64 hash) {
    u32 count = 0, used = 0;
    if (sread(g_base + RVA_MAP_COUNT, &count, 4) < 4 || !count || count > 0x100000) return 0;
    u64 b = g_base + RVA_MAP_BUCKETS + (hash % (u64)count) * 0x58;
    if (sread(b + 4, &used, 4) < 4 || !used || used > 0x10000) return 0;
    u64 keys = 0, vals = 0;
    if (sread(b + 8, &keys, 8) < 8 || sread(b + 0x18, &vals, 8) < 8) return 0;
    for (u32 i = 0; i < used; i++) {
        u64 key = 0;
        if (sread(keys + (u64)i * 8, &key, 8) < 8) return 0;
        if (key == hash) return vals + (u64)i * 4;
    }
    return 0;
}

static u64 model_info_by_id(u32 id) {
    u32 idx = id & 0x3fffff;
    if (idx == 0x3fffff) return 0;
    u64 valid = 0;
    if (sread(g_base + RVA_VALID_PTR, &valid, 8) < 8 || !valid) return 0;
    u8 bits = 0;
    if (sread(valid + idx / 8, &bits, 1) < 1 || !(bits & (1u << (idx & 7)))) return 0;
    u64 table = 0; u32 step = 0;
    if (sread(g_base + RVA_TABLE_PTR, &table, 8) < 8 || !table) return 0;
    if (sread(g_base + RVA_TABLE_STEP, &step, 4) < 4 || !step) return 0;
    u64 info = 0;
    if (sread(table + (u64)step * (u64)idx, &info, 8) < 8) return 0;
    return info;
}

static volatile LONG g_ms_auto;
static volatile LONG g_ms_quiet;

static volatile LONG64 g_orig_id;
static volatile LONG g_has_orig;

static void restore_lucia(void) {
    u64 se = map_entry(SWAP_SRC);
    if (!se) { logf(TAG "restore: source entry not found"); return; }
    if (!g_has_orig) { logf(TAG "restore: no saved original id"); return; }
    u32 id = (u32)g_orig_id;
    if (swrite(se, &id, 4)) logf(TAG "restore: back to %08x", id);
    else logf(TAG "restore: write failed");
    InterlockedExchange(&g_has_orig, 0);
    InterlockedExchange(&g_ms_auto, 0);
    InterlockedExchange(&g_wo_auto, 0);
}

static void model_swap_run(int quiet) {
    u64 te = map_entry((u64)g_swap_tgt);
    u64 se = map_entry(SWAP_SRC);
    if (!te || !se) { if (!quiet) logf(TAG "ms: map entries not found"); return; }
    u32 tid = 0, cur = 0;
    if (sread(te, &tid, 4) < 4 || !tid) { if (!quiet) logf(TAG "ms: no target id"); return; }
    u64 info = model_info_by_id(tid);
    if (!info) { if (!quiet) logf(TAG "ms: no model info for id %08x", tid); return; }
    u64 name = 0;
    if (sread(info + 0x60, &name, 8) < 8 || name != (u64)g_swap_tgt) {
        if (!quiet) logf(TAG "ms: unexpected model name %016llx (id %08x)", (unsigned long long)name, tid);
        return;
    }
    if (sread(se, &cur, 4) < 4) { if (!quiet) logf(TAG "ms: cannot read source id"); return; }
    if (cur == tid) { if (!quiet) logf(TAG "ms: already swapped (%08x)", tid); return; }
    if (!g_has_orig) { g_orig_id = (LONG64)cur; InterlockedExchange(&g_has_orig, 1); }
    if (swrite(se, &tid, 4)) { if (!quiet) logf(TAG "ms: source %08x -> target %08x", cur, tid); }
    else if (!quiet) logf(TAG "ms: write failed");
}

static void model_swap(void) {
    model_swap_run(0);
}

static void model_swap_tick(void) {
    if (g_ms_auto) model_swap_run(1);
}


static void load_persist(void) {
    char path[MAX_PATH]; DWORD n = GetEnvironmentVariableA("LOCALAPPDATA", path, MAX_PATH);
    if (!n || n >= MAX_PATH - 32) return;
    lstrcatA(path, "\\darner\\modswap.cfg");
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ|FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    static char buf[4096]; DWORD got = 0;
    ReadFile(h, buf, sizeof(buf)-1, &got, NULL); CloseHandle(h);
    buf[got] = 0;
    char *line = buf;
    while (line && *line) {
        char *eol = strchr(line, '\n');
        if (eol) *eol = 0;
        if (strncmp(line, "target=", 7) == 0) {
            const char *p = line + 7;
            if (strncmp(p, "vicki", 5) == 0) g_swap_tgt = (LONG64)SWAP_TGT_VICKI;
            else if (strncmp(p, "mandy", 5) == 0) g_swap_tgt = (LONG64)SWAP_TGT_MANDY;
        } else if (strncmp(line, "interval=", 9) == 0) {
            u64 v = 0; const char *p = line + 9;
            while (*p >= '0' && *p <= '9') { v = v * 10 + (u64)(*p++ - '0'); }
            if (v >= 100 && v <= 60000) g_loop_ms = (LONG)v;
        } else if (strncmp(line, "auto=", 5) == 0) {
            if (line[5] == '1') InterlockedExchange(&g_ms_auto, 1);
        } else if (strncmp(line, "wearauto=0x", 11) == 0) {
            u32 v = 0; const char *p = line + 11;
            for (;;) { char c = *p++; int d = -1;
                if (c >= '0' && c <= '9') d = c - '0';
                else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
                else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
                if (d < 0) break; v = (v << 4) | (u32)d; }
            if (v) { g_wo_auto_outfit = v; InterlockedExchange(&g_wo_auto, 1); }
        }
        if (!eol) break;
        line = eol + 1;
    }
    logf(TAG "cfg: target=%llx interval=%ld auto=%ld", (unsigned long long)g_swap_tgt, (long)g_loop_ms, (long)g_ms_auto);
}

static void save_outfits(void) {
    u64 l = gcall(0x00FB4C70ull, (u64)g_swap_tgt, 0);
    char path[MAX_PATH]; DWORD n = GetEnvironmentVariableA("LOCALAPPDATA", path, MAX_PATH);
    if (!n || n >= MAX_PATH - 32) return;
    lstrcatA(path, "\\darner\\outfits.txt");
    HANDLE h = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) { logf(TAG "so: cannot write"); return; }
    char buf[8192]; int len = 0;
    len += snprintf(buf + len, sizeof(buf) - len, "%016llx\n", (unsigned long long)g_swap_tgt);
    int cnt = 0;
    if (l) {
        u32 num = 0; sread(l + 4, &num, 4);
        u64 at = 0; sread(l + 8, &at, 8);
        for (u32 i = 0; i < num && at && len < (int)sizeof(buf) - 16; i++) {
            u32 o = 0;
            if (sread(at + (u64)i * 0x20, &o, 4) < 4 || !o) continue;
            len += snprintf(buf + len, sizeof(buf) - len, "%08x\n", o);
            cnt++;
        }
    }
    DWORD w = 0; WriteFile(h, buf, (DWORD)len, &w, NULL); CloseHandle(h);
    logf(TAG "so: wrote %d outfits for %016llx", cnt, (unsigned long long)g_swap_tgt);
}

static void live_commands(void) {
    char path[MAX_PATH]; DWORD n = GetEnvironmentVariableA("LOCALAPPDATA", path, MAX_PATH);
    if (!n || n >= MAX_PATH - 32) return;
    lstrcatA(path, "\\darner\\modswap.cmd");
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ|FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    static char buf[4096]; DWORD got = 0;
    ReadFile(h, buf, sizeof(buf)-1, &got, NULL); CloseHandle(h);
    buf[got] = 0;
    DeleteFileA(path);
    logf(TAG "live: %s", buf);
    char *line = buf;
    while (line && *line) {
        char *eol = strchr(line, '\n');
        if (eol) *eol = 0;
        if (strncmp(line, "restore", 7) == 0) {
            restore_lucia();
        } else if (strncmp(line, "saveoutfits", 11) == 0) {
            save_outfits();
        } else if (strncmp(line, "nextoutfit", 10) == 0) {
            next_outfit();
        } else if (strncmp(line, "target=", 7) == 0) {
            const char *p = line + 7;
            if (strncmp(p, "vicki", 5) == 0) { g_swap_tgt = (LONG64)SWAP_TGT_VICKI; logf(TAG "cfg: target vicki"); }
            else if (strncmp(p, "mandy", 5) == 0) { g_swap_tgt = (LONG64)SWAP_TGT_MANDY; logf(TAG "cfg: target mandy"); }
            else logf(TAG "cfg: unknown target");
        } else if (strncmp(line, "interval=", 9) == 0) {
            u64 v = 0; int any = 0;
            const char *p = line + 9;
            for (;;) { char c = *p++; int d = -1; if (c >= '0' && c <= '9') d = c - '0'; else break; v = v * 10 + (u64)d; any = 1; }
            if (any) { if (v < 100) v = 100; if (v > 60000) v = 60000; g_loop_ms = (LONG)v; logf(TAG "cfg: interval %u ms", (unsigned)v); }
        } else if (strncmp(line, "wearauto=", 9) == 0) {
            const char *p = line + 9;
            u64 v = 0; int any = 0;
            if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
            for (;;) {
                char c = *p++;
                int d = -1;
                if (c >= '0' && c <= '9') d = c - '0';
                else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
                else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
                if (d < 0) break;
                v = (v << 4) | (u64)d; any = 1;
            }
            if (any) { g_wo_auto_outfit = (u32)v; InterlockedExchange(&g_wo_auto, 1); logf(TAG "wo: auto outfit %08x", g_wo_auto_outfit); }
        } else if (strncmp(line, "wearautooff", 11) == 0) {
            InterlockedExchange(&g_wo_auto, 0);
            logf(TAG "wo: auto off");
        } else if (strncmp(line, "modelswapauto", 13) == 0) {
            InterlockedExchange(&g_ms_auto, 1);
            logf(TAG "ms: auto on");
        } else if (strncmp(line, "modelswapoff", 12) == 0) {
            InterlockedExchange(&g_ms_auto, 0);
            logf(TAG "ms: auto off");
        } else if (strncmp(line, "modelswap", 9) == 0) {
            model_swap();
        } else if (strncmp(line, "keypatch", 8) == 0) {
            key_patch();
        } else if (strncmp(line, "miswap", 6) == 0) {
            mi_swap();
        } else if (strncmp(line, "mirevert", 8) == 0) {
            mi_restore();
        } else if (strncmp(line, "mi", 2) == 0) {
            mi_dump();
        } else if (strncmp(line, "kit=", 4) == 0) {
            const char *p = line + 4;
            u64 v = 0; int any = 0;
            if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
            for (;;) {
                char c = *p++;
                int d = -1;
                if (c >= '0' && c <= '9') d = c - '0';
                else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
                else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
                if (d < 0) break;
                v = (v << 4) | (u64)d; any = 1;
            }
            if (any) { g_wo_flags = 2; wear_request((u32)v); }
        } else if (strncmp(line, "outfitdump", 10) == 0) {
            outfit_dump();
        } else if (strncmp(line, "wear=", 5) == 0) {
            const char *p = line + 5;
            u64 v = 0; int any = 0;
            if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
            for (;;) {
                char c = *p++;
                int d = -1;
                if (c >= '0' && c <= '9') d = c - '0';
                else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
                else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
                if (d < 0) break;
                v = (v << 4) | (u64)d; any = 1;
            }
            if (any) { g_wo_flags = 0; wear_request((u32)v); }
        } else if (strncmp(line, "outfits", 7) == 0) {
            outfits_cmd();
        } else if (strncmp(line, "outfittest", 10) == 0) {
            outfit_test();
        } else if (strncmp(line, "dumpcomp", 8) == 0) {
            dump_components();
        } else if (strncmp(line, "setjason", 8) == 0) {
            cmd_setjason();
        } else if (strncmp(line, "setnpc", 6) == 0) {
            cmd_setnpc();
        } else if (strncmp(line, "getmodel", 8) == 0) {
            log_model("getmodel");
        } else if (strncmp(line, "setmodel=", 9) == 0) {
            const char *p = line + 9;
            u64 model = 0; int any = 0;
            if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
            for (;;) {
                char c = *p++;
                int d = -1;
                if (c >= '0' && c <= '9') d = c - '0';
                else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
                else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
                if (d < 0) break;
                model = (model << 4) | (u64)d; any = 1;
            }
            if (any) do_setmodel(model, 0);
        } else if (strncmp(line, "call=", 5) == 0) {
            const char *p = line + 5;
            u64 hash = 0; int any = 0;
            if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
            for (;;) {
                char c = *p++;
                int d = -1;
                if (c >= '0' && c <= '9') d = c - '0';
                else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
                else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
                if (d < 0) break;
                hash = (hash << 4) | (u64)d; any = 1;
            }
            if (any) {
                u64 args[6]; int argc = 0;
                while (*p && argc < 6) {
                    u64 v = 0; int a2 = 0;
                    if (*p == ',') p++;
                    if (*p == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
                    for (;;) {
                        char c = *p++;
                        int d = -1;
                        if (c >= '0' && c <= '9') d = c - '0';
                        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
                        else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
                        if (d < 0) break;
                        v = (v << 4) | (u64)d; a2 = 1;
                    }
                    if (!a2) break;
                    args[argc++] = v;
                }
                u64 out[4];
                int rc = ncall(hash, args, argc, out);
                logf(TAG "live call %llx(%d) rc=%d -> %llu %llu %llu %llu", (unsigned long long)hash, argc, rc,
                     (unsigned long long)out[0], (unsigned long long)out[1], (unsigned long long)out[2], (unsigned long long)out[3]);
            }
        }
        line = eol ? eol + 1 : 0;
    }
}

/* ---- action: swapmodel - set the player model from a perschar hash ---- */
#define H_PERSCHAR_MODEL_NAME 0x39FE8C2E5FF208F9ull
#define H_SET_PLAYER_MODEL    0x895CEAF912BFC7FFull
#define H_GET_ENTITY_MODEL    0x6DEF2C9A2589560Cull
#define H_REQUEST_MODEL       0x9DB903CF05D701C5ull
#define H_HAS_MODEL_LOADED    0x622A2E49ED7C4747ull

static volatile int g_swap_done;
static volatile int g_swap_tries;

static void run_swapmodel(void) {
    if (g_swap_done) return;
    char path[MAX_PATH]; DWORD n = GetEnvironmentVariableA("LOCALAPPDATA", path, MAX_PATH);
    if (!n || n >= MAX_PATH - 32) return;
    lstrcatA(path, "\\darner\\modswap.cfg");
    HANDLE fh = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ|FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (fh == INVALID_HANDLE_VALUE) return;
    char buf[1024]; DWORD got = 0;
    ReadFile(fh, buf, sizeof(buf)-1, &got, NULL); CloseHandle(fh);
    buf[got] = 0;
    char *p = strstr(buf, "swapmodel=");
    if (!p) return;
    p += 10;
    u64 key = 0; int any = 0;
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
    for (;;) {
        char c = *p++;
        int d = -1;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
        if (d < 0) break;
        key = (key << 4) | (u64)d; any = 1;
    }
    if (!any) return;
    g_swap_tries++;
    logf(TAG "swapmodel: try %d perschar %llx", g_swap_tries, (unsigned long long)key);

    u64 out[4];
    /* 1. perschar hash -> model name hash */
    u64 a1[1] = { key };
    if (ncall(H_PERSCHAR_MODEL_NAME, a1, 1, out) != 0) { logf(TAG "swapmodel: no handler"); g_swap_done = 1; return; }
    u32 model = (u32)out[0];
    logf(TAG "swapmodel: model name hash %08x", (unsigned)model);
    if (!model) { if (g_swap_tries > 30) g_swap_done = 1; return; }

    /* 2. request + wait */
    u64 a2[2] = { (u64)model, 1 };
    ncall(H_REQUEST_MODEL, a2, 2, out);
    for (int i = 0; i < 50; i++) {
        u64 a3[1] = { (u64)model };
        if (ncall(H_HAS_MODEL_LOADED, a3, 1, out) == 0 && out[0]) break;
        Sleep(20);
    }
    /* 3. current ped + model before */
    u64 ped[4];
    if (ncall(0x6471F11FF69D8A77ull, NULL, 0, ped) == 0) {
        u64 ea[2] = { ped[0], ped[1] };
        if (ncall(H_GET_ENTITY_MODEL, ea, 2, out) == 0)
            logf(TAG "swapmodel: player model before = %08x", (unsigned)out[0]);
    }
    /* 4. set player model (player 0, model, false) */
    u64 a4[3] = { 0, (u64)model, 0 };
    int rc = ncall(H_SET_PLAYER_MODEL, a4, 3, out);
    logf(TAG "swapmodel: SET_PLAYER_MODEL rc=%d", rc);
    Sleep(500);
    if (ncall(0x6471F11FF69D8A77ull, NULL, 0, ped) == 0) {
        u64 ea[2] = { ped[0], ped[1] };
        if (ncall(H_GET_ENTITY_MODEL, ea, 2, out) == 0)
            logf(TAG "swapmodel: player model after = %08x", (unsigned)out[0]);
    }
    g_swap_done = 1;
}

#define H_PLAYER_PED_ID   0x6471F11FF69D8A77ull
#define H_GET_THREAD_ID   0x9410969FAAADA3CBull
#define H_GET_PLAYER_IDX  0x26A8372BB81C7A4Full

static volatile LONG g_ticks;
static volatile LONG g_elected;
static u64 g_base;
static u8  g_orig8[8];
static u64 g_site;
static volatile LONG g_ready;

static void task_poll(void);
static void model_swap_run(int quiet);
static void wear_request(u32 outfit);
static void wear_auto_step(void);

static void load_persist(void);

static void on_tick(void) {
    LONG n = InterlockedIncrement(&g_ticks);
    DWORD me = GetCurrentThreadId();
    if (g_elected == 0) {
        InterlockedExchange(&g_elected, (LONG)me);
        logf(TAG "script tick on thread %lu", (unsigned long)me);
    }
    if ((LONG)me != g_elected) return;
    if (n == 150) load_calls();
    if (n == 160) load_persist();
    if (n % 300 == 0 && !g_become_done && g_become_tries < 40) run_become();
    if (n == 260) run_calls();
    if (n >= 500 && n % 400 == 0) run_swapmodel();
    if (n % 8 == 0) task_poll();
    {
        u64 now = GetTickCount64();
        LONG ms = g_loop_ms;
        if (ms < 100) ms = 100;
        if (g_ms_auto && (u64)(now - (u64)g_ms_last) >= (u64)ms) {
            g_ms_last = (LONG64)now;
            model_swap_run(1);
        }
        if (g_wo_auto && (u64)(now - (u64)g_wo_last) >= (u64)ms) {
            g_wo_last = (LONG64)now;
            wear_auto_step();
        }
    }
    if (n % 300 == 0) live_commands();
    if (n == 3 || n == 60 || n % 600 == 0) {
        u64 out[4];
        if (ncall(H_GET_THREAD_ID, NULL, 0, out) == 0) logf(TAG "tick %ld native GET_ID_OF_THIS_THREAD -> %llu", n, (unsigned long long)out[0]);
        if (ncall(H_PLAYER_PED_ID, NULL, 0, out) == 0) logf(TAG "tick %ld PLAYER_PED_ID -> %llu %llu", n, (unsigned long long)out[0], (unsigned long long)out[1]);
        if (ncall(H_GET_PLAYER_IDX, NULL, 0, out) == 0) logf(TAG "tick %ld GET_PLAYER_INDEX -> %llu", n, (unsigned long long)out[0]);
    }
}

static u64 alloc_near(u64 target) {
    u64 start = target & ~0xffffull;
    for (u64 d = 0x10000; d < 0x70000000ull; d += 0x10000) {
        void *a = VirtualAlloc((void *)(start + d), 0x1000, MEM_COMMIT|MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        if (a) return (u64)a;
        if (start > d) {
            a = VirtualAlloc((void *)(start - d), 0x1000, MEM_COMMIT|MEM_RESERVE, PAGE_EXECUTE_READWRITE);
            if (a) return (u64)a;
        }
    }
    return 0;
}

static u64 g_hook_id = 0x6471F11FF69D8A77ull;

static void load_hook_id(void) {
    char path[MAX_PATH]; DWORD n = GetEnvironmentVariableA("LOCALAPPDATA", path, MAX_PATH);
    if (!n || n >= MAX_PATH - 32) return;
    lstrcatA(path, "\\darner\\modswap.cfg");
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ|FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    char buf[2048]; DWORD got = 0;
    ReadFile(h, buf, sizeof(buf)-1, &got, NULL); CloseHandle(h);
    buf[got] = 0;
    char *line = buf;
    while (line && *line) {
        char *eol = strchr(line, '\n');
        if (eol) *eol = 0;
        if (strncmp(line, "hookid=0x", 9) == 0) {
            u64 v = 0; const char *p = line + 9;
            for (;;) { char c = *p++; int d = -1;
                if (c >= '0' && c <= '9') d = c - '0';
                else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
                else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
                if (d < 0) break; v = (v << 4) | (u64)d; }
            if (v) g_hook_id = v;
        }
        if (!eol) break;
        line = eol + 1;
    }
    logf(TAG "hook: id=%016llx", (unsigned long long)g_hook_id);
}

static int install_hook(u64 site) {
    u8 expect[8] = {0x56,0x57,0x53,0x48,0x83,0xec,0x30,0x83};
    u8 have[8];
    if (sread(site, have, 8) < 8 || memcmp(have, expect, 8) != 0) {
        logf(TAG "unexpected bytes at hook site %p", (void *)site);
        return 0;
    }
    memcpy(g_orig8, have, 8);
    u64 t = alloc_near(site);
    if (!t) { logf(TAG "no memory near site"); return 0; }
    u8 *c = (u8 *)t; int k = 0;
    u8 head[] = {0x50,0x51,0x52,0x41,0x50,0x41,0x51,0x41,0x52,0x41,0x53, 0x48,0x83,0xec,0x60};
    memcpy(c + k, head, sizeof(head)); k += sizeof(head);
    for (u8 n = 0; n < 6; n++) { u8 s[] = {0xf3,0x0f,0x7f,0x44|(n<<3),0x24,(u8)(n*0x10)}; memcpy(c+k,s,6); k += 6; }
    { u8 s[] = {0x48,0x83,0xec,0x20}; memcpy(c+k,s,4); k += 4; }
    { u8 s[] = {0x48,0xb8}; memcpy(c+k,s,2); k += 2; }
    u64 fn = (u64)(void *)on_tick; memcpy(c+k, &fn, 8); k += 8;
    { u8 s[] = {0xff,0xd0}; memcpy(c+k,s,2); k += 2; }
    { u8 s[] = {0x48,0x83,0xc4,0x20}; memcpy(c+k,s,4); k += 4; }
    for (u8 n = 0; n < 6; n++) { u8 s[] = {0xf3,0x0f,0x6f,0x44|(n<<3),0x24,(u8)(n*0x10)}; memcpy(c+k,s,6); k += 6; }
    { u8 s[] = {0x48,0x83,0xc4,0x60}; memcpy(c+k,s,4); k += 4; }
    { u8 s[] = {0x41,0x5b,0x41,0x5a,0x41,0x59,0x41,0x58,0x5a,0x59,0x58}; memcpy(c+k,s,11); k += 11; }
    memcpy(c + k, g_orig8, 7); k += 7;
    c[k++] = 0xff; c[k++] = 0x25; c[k++] = 0; c[k++] = 0; c[k++] = 0; c[k++] = 0;
    u64 back = site + 7; memcpy(c + k, &back, 8); k += 8;

    DWORD old;
    if (!VirtualProtect((void *)site, 16, PAGE_EXECUTE_READWRITE, &old)) { logf(TAG "protect failed"); return 0; }
    u8 patch[8]; patch[0] = 0xE9;
    int64_t rel = (int64_t)t - (int64_t)(site + 5);
    *(int32_t *)(patch + 1) = (int32_t)rel;
    patch[5] = 0x90; patch[6] = 0x90; patch[7] = g_orig8[7];
    memcpy((void *)site, patch, 8);
    VirtualProtect((void *)site, 16, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)site, 8);
    g_site = site;
    logf(TAG "hook installed at %p -> %p", (void *)site, (void *)t);
    return 1;
}

static DWORD WINAPI worker(LPVOID param) {
    (void)param;
    Sleep(3000);
    g_base = find_game_base();
    if (!g_base) { logf(TAG "game image not found"); return 0; }
    logf(TAG "game image at %p", (void *)g_base);
    scan_natives(g_base);
    load_hook_id();
    static const u64 fallbacks[] = { 0x2DFE46C8D8A0DAA1ull /* GET_PLAYER_PED */, 0x3D4E6E6637D30DF7ull /* GET_CLOCK_HOURS */, 0x684259FCDFE3CE68ull /* GET_BLIP_COORDS */, 0x6471F11FF69D8A77ull /* PLAYER_PED_ID */ };
    u64 site = 0;
    for (int attempt = -1; attempt < (int)(sizeof(fallbacks)/sizeof(fallbacks[0])); attempt++) {
        u64 id = (attempt < 0) ? g_hook_id : fallbacks[attempt];
        site = h_get(id);
        if (!site) continue;
        if (install_hook(site)) { logf(TAG "hook: using id=%016llx at %llx", (unsigned long long)id, (unsigned long long)site); g_ready = 1; break; }
        logf(TAG "hook: id=%016llx site %llx unusable", (unsigned long long)id, (unsigned long long)site);
        site = 0;
    }
    if (site) { InterlockedExchange(&g_ready, 1); logf(TAG "ready"); }
    else logf(TAG "hook: all candidates failed");
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(inst);
        HANDLE t = CreateThread(NULL, 0, worker, inst, 0, NULL);
        if (t) CloseHandle(t);
    }
    return TRUE;
}
