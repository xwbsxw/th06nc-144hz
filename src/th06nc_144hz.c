/* Stage 4a 鈥?interpolate only what should be interpolated.

   Feedback on 3g: 144 fps confirmed, but the player, her options and the hitbox jitter,
   and Marisa's piercing laser breaks up.

   Cause: those are drawn from 60 Hz logic state that the player is *looking at and
   steering*; blending it fights the game. Lasers additionally animate their scale, and
   blending a scale that is also being animated makes the beam jump.

   Rules now:
     * anything inside the player struct (base+0x549ff0, ~0xA300 bytes: player sprite,
       options/orbs, bomb sprites, player shots) is drawn untouched;
     * a sprite whose scale changed between ticks is drawn untouched (laser growth);
     * everything else (enemies, enemy bullets, items) is interpolated as before.
*/
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "MinHook.h"
#include "proxy_dxgi_exports.h"

#define RVA_UPDATE  0x26730u
#define RVA_DRAW    0x26900u
#define RVA_FRAME   0x26db0u
#define RVA_SPRITE  0x75020u
#define G_INTERVAL  0xf78310u
#define RVA_PLAYER  0x549ff0u
#define PLAYER_SIZE 0xB000u
#define OFF_POS     0xc8
#define OFF_SCALE   0xe4
#define OFF_SCRIPT  0xf8
#define LOGIC_US    16667u
#define DISPLAY_HZ  144.0
#define LOGIC_HZ    60.0
#define HASH_BITS   14
#define HASH_SIZE   (1u << HASH_BITS)

typedef HRESULT (WINAPI *F0)(REFIID, void**);
typedef HRESULT (WINAPI *F1)(REFIID, void**);
typedef HRESULT (WINAPI *F2)(UINT, REFIID, void**);
typedef uintptr_t (*SpriteFn)(void*, void*, uintptr_t);

static HINSTANCE g_self;
static HMODULE g_real;
static volatile LONG g_ensured, g_started, installed;
static F0 real0; static F1 real1; static F2 real2;
static char tmpdir[MAX_PATH];
static uintptr_t base;
static void* (*orig_update)(void*);
static void* (*orig_draw)(void*, void*, void*, void*);
static void* (*orig_frame)(void*, void*, void*, void*);
static SpriteFn orig_sprite;

static volatile LONG updates_this_frame;
static volatile LONG n_upd, n_run, n_skip, n_drw, n_frame, n_spr, n_blend, n_skip_player, n_skip_scale;
static long long last_tick_us, acc_us, last_update_us;
static LARGE_INTEGER qpc_freq;
static int g_logged;

struct Pose {
    uintptr_t vm, script;
    float prev[3], cur[3], prevs[2], curs[2];
    int valid;
};
static struct Pose* g_table;

static void logline(const char* msg)
{
    if (!tmpdir[0]) return;
    char path[MAX_PATH], buf[420];
    wsprintfA(path, "%s\\th06nc_144hz.log", tmpdir);
    HANDLE h = CreateFileA(path, FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD w;
    int n = wsprintfA(buf, "[%lu] %s\r\n", GetTickCount(), msg);
    WriteFile(h, buf, n, &w, NULL);
    CloseHandle(h);
}

static long long now_us(void)
{
    LARGE_INTEGER c; QueryPerformanceCounter(&c);
    return (long long)(c.QuadPart * 1000000.0 / qpc_freq.QuadPart);
}

static int in_player(const void* vm)
{
    uintptr_t p = base + RVA_PLAYER;
    uintptr_t v = (uintptr_t)vm;
    return v >= p && v < p + PLAYER_SIZE;
}

static struct Pose* pose_slot(uintptr_t vm)
{
    size_t i = ((vm >> 4) * 11400714819323198485ull) >> (64 - HASH_BITS);
    for (unsigned k = 0; k < 8; ++k) {
        struct Pose* p = &g_table[(i + k) & (HASH_SIZE - 1)];
        if (p->valid && p->vm == vm) return p;
        if (!p->valid) { memset(p, 0, sizeof *p); p->vm = vm; p->valid = 1; return p; }
    }
    return NULL;
}

static uintptr_t sprite_hook(void* manager, void* vm, uintptr_t flags)
{
    InterlockedIncrement(&n_spr);
    if (!vm || !g_table) return orig_sprite(manager, vm, flags);
    /* the player's own sprites (player, options, bombs, shots) are never blended */
    if (in_player(vm)) { InterlockedIncrement(&n_skip_player); return orig_sprite(manager, vm, flags); }

    unsigned char* p = (unsigned char*)vm;
    float* pos = (float*)(p + OFF_POS);
    float* scl = (float*)(p + OFF_SCALE);
    uintptr_t script = *(uintptr_t*)(p + OFF_SCRIPT);
    struct Pose* h = pose_slot((uintptr_t)vm);
    if (!h) return orig_sprite(manager, vm, flags);

    if (h->script != script) {
        h->script = script;
        memcpy(h->cur, pos, sizeof h->cur); memcpy(h->prev, pos, sizeof h->prev);
        memcpy(h->curs, scl, sizeof h->curs); memcpy(h->prevs, scl, sizeof h->prevs);
    } else if (memcmp(h->cur, pos, sizeof h->cur) != 0) {
        memcpy(h->prev, h->cur, sizeof h->prev); memcpy(h->prevs, h->curs, sizeof h->prevs);
        memcpy(h->cur, pos, sizeof h->cur); memcpy(h->curs, scl, sizeof h->curs);
    }

    /* a sprite whose scale is animating (lasers growing, spawn effects) stays untouched */
    if (memcmp(h->curs, h->prevs, sizeof h->curs) != 0) {
        InterlockedIncrement(&n_skip_scale);
        return orig_sprite(manager, vm, flags);
    }

    float t = (float)((double)(now_us() - last_update_us) / (double)LOGIC_US);
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;

    float saved[3];
    memcpy(saved, pos, sizeof saved);
    for (int i = 0; i < 3; ++i) pos[i] = h->prev[i] + (h->cur[i] - h->prev[i]) * t;
    InterlockedIncrement(&n_blend);

    uintptr_t r = orig_sprite(manager, vm, flags);
    memcpy(pos, saved, sizeof saved);
    return r;
}

static void* my_frame(void* a, void* b, void* c, void* d)
{
    InterlockedIncrement(&n_frame);
    long long* slot = (long long*)(base + G_INTERVAL);
    long long original = *slot;
    long long scaled = (long long)((double)original * (LOGIC_HZ / DISPLAY_HZ));
    if (scaled < 1000) scaled = 1000;
    if (!g_logged) {
        char buf[200];
        wsprintfA(buf, "frame interval: %ld -> %ld ticks", (long)original, (long)scaled);
        logline(buf);
        g_logged = 1;
    }
    InterlockedExchange64(slot, scaled);
    void* r = orig_frame ? orig_frame(a, b, c, d) : 0;
    InterlockedExchange64(slot, original);
    return r;
}

static void* my_update(void* ctx)
{
    long long t = now_us();
    LONG seq = InterlockedIncrement(&updates_this_frame);
    if (seq > 1) {                       /* replay fast-forward: several updates per frame */
        acc_us = 0;
        last_tick_us = t;
        InterlockedIncrement(&n_upd);
        InterlockedIncrement(&n_run);
        return orig_update ? orig_update(ctx) : 0;
    }
    acc_us += t - last_tick_us;
    last_tick_us = t;
    if (acc_us > 5 * (long long)LOGIC_US) acc_us = LOGIC_US;
    InterlockedIncrement(&n_upd);
    if (acc_us < (long long)LOGIC_US) { InterlockedIncrement(&n_skip); return 0; }
    acc_us -= LOGIC_US;
    last_update_us = t;
    InterlockedIncrement(&n_run);
    return orig_update ? orig_update(ctx) : 0;
}

static void* my_draw(void* a, void* b, void* c, void* d)
{
    InterlockedIncrement(&n_drw);
    InterlockedExchange(&updates_this_frame, 0);
    return orig_draw ? orig_draw(a, b, c, d) : 0;
}

static DWORD WINAPI reporter(LPVOID unused)
{
    (void)unused;
    char buf[320];
    long p1 = 0, p2 = 0, p3 = 0, p4 = 0, p5 = 0, p6 = 0, p7 = 0, p8 = 0;
    for (;;) {
        Sleep(1000);
        if (!installed) continue;
        long u = n_upd, r = n_run, s = n_skip, d = n_drw, sp = n_spr, bl = n_blend;
        long skp = n_skip_player, sks = n_skip_scale;
        wsprintfA(buf, "1s: upd=%ld runs=%ld | draw=%ld | sprites=%ld blended=%ld (player=%ld scale=%ld)",
                  u - p1, r - p2, d - p4, sp - p5, bl - p6, skp - p7, sks - p8);
        logline(buf);
        p1 = u; p2 = r; p3 = s; p4 = d; p5 = sp; p6 = bl; p7 = skp; p8 = sks;
    }
    return 0;
}

static int looks_like_th06nc(void)
{
    char path[MAX_PATH];
    GetModuleFileNameA(NULL, path, MAX_PATH);
    const char* n = strrchr(path, '\\');
    n = n ? n + 1 : path;
    if (_stricmp(n, "th06nc.exe")) return 0;
    const IMAGE_NT_HEADERS* nt = (const IMAGE_NT_HEADERS*)(base + ((const IMAGE_DOS_HEADER*)base)->e_lfanew);
    return nt->OptionalHeader.SizeOfImage == 0xfcb000;
}

static DWORD WINAPI diag_thread(LPVOID unused)
{
    (void)unused;
    base = (uintptr_t)GetModuleHandleA(NULL);
    QueryPerformanceFrequency(&qpc_freq);
    last_tick_us = now_us();
    g_table = (struct Pose*)VirtualAlloc(NULL, sizeof(struct Pose) * HASH_SIZE,
                                         MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    logline("stage4b: thread started");
    Sleep(9000);
    if (!looks_like_th06nc()) { logline("stage4b: wrong exe/build"); return 0; }
    if (MH_Initialize() != MH_OK) { logline("stage4b: MH_Initialize failed"); return 0; }
    MH_CreateHook((void*)(base + RVA_FRAME), (void*)my_frame, (void**)&orig_frame);
    MH_CreateHook((void*)(base + RVA_UPDATE), (void*)my_update, (void**)&orig_update);
    MH_CreateHook((void*)(base + RVA_DRAW), (void*)my_draw, (void**)&orig_draw);
    MH_CreateHook((void*)(base + RVA_SPRITE), (void*)sprite_hook, (void**)&orig_sprite);
    if (MH_EnableHook(MH_ALL_HOOKS) != MH_OK) { logline("stage4b: enable failed"); return 0; }
    installed = 1;
    logline("stage4b: active (player untouched, scale-animated sprites untouched)");
    CreateThread(NULL, 0, reporter, NULL, 0, NULL);
    return 0;
}

static void ensure(void)
{
    if (InterlockedCompareExchange(&g_ensured, 1, 0)) return;
    GetTempPathA(sizeof tmpdir, tmpdir);
    while (tmpdir[0] && tmpdir[strlen(tmpdir) - 1] == '\\') tmpdir[strlen(tmpdir) - 1] = 0;
    char path[MAX_PATH];
    UINT n = GetSystemDirectoryA(path, MAX_PATH);
    if (!n || n > MAX_PATH - 12) return;
    lstrcatA(path, "\\dxgi.dll");
    HMODULE real = LoadLibraryA(path);
    if (!real || real == (HMODULE)g_self) return;
    g_real = real;
    real0 = (F0)(void*)GetProcAddress(real, "CreateDXGIFactory");
    real1 = (F1)(void*)GetProcAddress(real, "CreateDXGIFactory1");
    real2 = (F2)(void*)GetProcAddress(real, "CreateDXGIFactory2");
    for (unsigned i = 0; i < sizeof kResolve / sizeof *kResolve; ++i)
        *kResolve[i].slot = (void*)GetProcAddress(real, kResolve[i].name);
}

static void start_diag(void)
{
    if (InterlockedCompareExchange(&g_started, 1, 0)) return;
    CreateThread(NULL, 0, diag_thread, NULL, 0, NULL);
}

HRESULT WINAPI CreateDXGIFactory(REFIID riid, void** out)
{ ensure(); start_diag(); if (real0) return real0(riid, out); if (out) *out = NULL; return E_NOTIMPL; }
HRESULT WINAPI CreateDXGIFactory1(REFIID riid, void** out)
{ ensure(); start_diag(); if (real1) return real1(riid, out); if (out) *out = NULL; return E_NOTIMPL; }
HRESULT WINAPI CreateDXGIFactory2(UINT flags, REFIID riid, void** out)
{ ensure(); start_diag(); if (real2) return real2(flags, riid, out); if (out) *out = NULL; return E_NOTIMPL; }

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) { g_self = h; DisableThreadLibraryCalls(h); }
    return TRUE;
}



