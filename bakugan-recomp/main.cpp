/*
 * ps3recomp game project -- entry point template.
 *
 * This is the runner. It boots a lifted title through the toolkit's PPU
 * scaffold: allocate the flat guest VM, load the PPU ELF named on the command
 * line, register the lifted function table and the HLE NID handlers, start a
 * frame clock, and dispatch the entry OPD.
 *
 * The scaffold does the work; nothing below reimplements it. ppu_load_elf,
 * ppu_recomp_register, ppu_hle_init, ppu_sysprx_register, ppu_fs_register,
 * lv2_init_syscalls and ppu_run all come from the toolkit, compiled into this
 * project from PS3RECOMP_DIR (see CMakeLists.txt). What is left here is the
 * part a port owns: which backend to present through, how the frame clock is
 * paced, and whatever diagnostics the title turns out to need.
 *
 * runtime/ppu/tests/boot_main.cpp in the toolkit is the same boot in its
 * fully-instrumented form -- crash filter, hang watchdog, guest-PC sampling
 * profiler. Read it when a boot goes wrong; copy from it what the title
 * needs. It is deliberately not what a fresh project starts with.
 *
 * The one part that IS duplicated from it is the frame clock below, because a
 * port is expected to change its pacing and a shared one would be the wrong
 * shape for that. It was copied faithfully, comments and all. If a pacing bug
 * is fixed in one of the two, look at the other.
 *
 * This builds on Windows, macOS and Linux. CI builds and runs it against the
 * boot smoke title on the last two, and compile-checks it against clang-cl on
 * the first (tools/check_ppu_scaffold.py).
 */

/* The lifter's generated header, which declares ppu_context and the function
 * table. It comes first: everything below is written against that struct. */
#include "ppu_recomp.h"
#include "port_region.h"
#if defined(BAKUGAN_SPU_SSE41)
#include <intrin.h>
#endif

/* The Win32 names -- Sleep, GetTickCount64, CreateThread, InterlockedIncrement,
 * VirtualAlloc, the scalar typedefs -- from one place. On Windows this is a
 * passthrough to <windows.h>; off Windows the toolkit's shim supplies the same
 * names over pthreads and mmap, so the call sites below are written once. */
#include "win32_compat.h"
#include "rsx_d3d12_backend.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#ifndef _WIN32
#include <sys/mman.h>   /* mmap: the guest arena, see alloc_guest_vm */
#endif

#ifdef _WIN32
#include "game_plugins.h"
/* timeBeginPeriod: <windows.h> arrives with WIN32_LEAN_AND_MEAN set, which
 * excludes the multimedia timer API, so it is asked for by name -- and after
 * windows.h, since timeapi.h uses UINT. No shim exists off Windows because
 * there is nothing to shim: the 15.6 ms default timer granularity this works
 * around is a Windows problem. */
#include <timeapi.h>
#endif

/* ---------------------------------------------------------------------------
 * What the scaffold gives this file
 * -----------------------------------------------------------------------*/
extern "C" {
uint32_t ppu_load_elf(const char* path);      /* ELF -> guest RAM, returns entry OPD */
void     ppu_recomp_register(void);           /* generated: lifted table -> address map */
void     ppu_hle_init(void);                  /* firmware import NID -> HLE handler */
void     ppu_sysprx_register(void);           /* boot-critical CRT (sys_initialize_tls, ...) */
void     ppu_fs_register(void);               /* cellFs over the real game directory */
void     lv2_init_syscalls(void);             /* the lv2 syscall table */int      ppu_run(uint32_t entry_opd, uint32_t stack_top);

/* cellGame: read TITLE_ID/TITLE/CATEGORY/version from the game's PARAM.SFO.
 * Call before ppu_run -- cellGame/cellSaveData build /dev_hdd0/game/<id> from it. */
void     cellGame_init_from_paramsfo(const char* sfo_path);
const char* cellGame_get_title_id(void);

/* SPU audio codec/mixer overlays: the generated table registers the EU image
 * container addresses; a regional build re-registers its own region. */
void     spu_overlay_register_region(uint32_t content_ea, uint32_t span, int image_id);

/* The SPURS LF queue this title created and the first descriptors pushed into
 * it, recorded by libs/spurs/cellSpurs.c. Diagnostics (BAKUGAN_DUMP_QUEUE). */
extern uint32_t g_ps3_lfq_ea, g_ps3_lfq_buf, g_ps3_lfq_size, g_ps3_lfq_depth;
extern int      g_ps3_lfq_first_n;
extern uint8_t  g_ps3_lfq_first[8][64];

/* cellOskDialog stub: text handed back when the title asks for a player name. */
void     cellOskDialogSetDefaultResponse(const char* text);

/* This project's own: load whatever real system PRX modules the title needs
 * into guest RAM and register their exports. stubs.cpp has the empty version
 * a game with no lifted PRX wants. */
void     ps3_load_prx_modules(void);

extern const char* ppu_vfs_root;              /* host dir the PS3 mount points map into */

/* The status the guest handed to sys_process_exit. A title that exits that way
 * never returns through ppu_run, so this is only read on the path where the
 * entry function unwound instead. */
extern int     g_sys_process_exit_called;
extern int32_t g_sys_process_exit_code;

/* Host-provided symbols the runtime and the HLE libraries link against. */
uint8_t* vm_base = nullptr;
extern uint32_t ppu_vm_size;                  /* ppu_loader.cpp: the OOB guard */

/* Guest-callback dispatch. g_ps3_guest_caller is the hook the HLE runtime
 * calls back into recompiled code through -- cellSysutil events and the GCM
 * vblank/flip handlers. ppu_guest_call does the OPD -> dispatch. */
typedef void (*ps3_guest_caller_fn)(uint32_t, uint64_t, uint64_t, uint64_t, uint64_t,
                                    uint64_t, uint64_t, uint64_t, uint64_t);
extern ps3_guest_caller_fn g_ps3_guest_caller;
uint64_t ppu_guest_call(uint32_t, uint64_t, uint64_t, uint64_t, uint64_t,
                        uint64_t, uint64_t, uint64_t, uint64_t);

/* The GCM half of the frame clock. */
void     cellGcmTickVBlank(void);
void     cellGcmTickFlip(void);
int      cellGcm_take_flip_pending(void);
void     cellGcm_rsx_process_fifo(void);      /* drain get -> put */
void     cellGcm_rsx_process_fifo_sync(void); /* stop before rendering work */
#ifdef _WIN32
void     cellGcm_fifo_kick_wait(unsigned ms);
int      cellGcm_fifo_has_commands(void);
#endif
unsigned cellGcm_flip_request_count(void);
}

/* ---------------------------------------------------------------------------
 * RSX present backend
 * -----------------------------------------------------------------------*/
/* D3D12 on Windows, Metal on Apple, and the null backend's headless software
 * path anywhere else -- the same selection runtime/host/host_posix.c and the
 * toolkit's boot harness make. All three expose the same three entry points,
 * so the frame clock below is backend-agnostic. */
#include "fps_cap.h"
#include "cutscene_pacing.h"
#include "d00_overlay.h"
#include "female_mc_mod.h"
#include "native_char/mc_bridge.h"
#include "native_char/d3d12_probe_renderer.h"
#include "store_patch.h"
#include "challenge_mode.h"
#if defined(_WIN32)
#include "output_upscale.h"
#include "frame_generation.h"
#include "scene_state.h"
#include "player_config.h"
#include "autosave_flow.h"
#include "third_party/FidelityFX/fidelityfx_boot_report.h"
#  define rsx_backend_init    rsx_d3d12_backend_init
#  define rsx_backend_present rsx_d3d12_backend_present
#  define rsx_backend_pump    rsx_d3d12_backend_pump_messages
#  define RSX_BACKEND_NAME    "D3D12"
#elif defined(__APPLE__)
extern "C" int  rsx_metal_backend_init(uint32_t w, uint32_t h, const char* title);
extern "C" void rsx_metal_backend_present(void);
extern "C" int  rsx_metal_backend_pump_messages(void);
#  define rsx_backend_init    rsx_metal_backend_init
#  define rsx_backend_present rsx_metal_backend_present
#  define rsx_backend_pump    rsx_metal_backend_pump_messages
#  define RSX_BACKEND_NAME    "Metal"
#else
extern "C" int  rsx_null_backend_init(uint32_t w, uint32_t h, const char* title);
extern "C" void rsx_null_backend_present(void);
extern "C" int  rsx_null_backend_pump_messages(void);
#  define rsx_backend_init    rsx_null_backend_init
#  define rsx_backend_present rsx_null_backend_present
#  define rsx_backend_pump    rsx_null_backend_pump_messages
#  define RSX_BACKEND_NAME    "null (headless software)"
#endif

/* ---------------------------------------------------------------------------
 * Configuration
 * -----------------------------------------------------------------------*/
/* The flat VM must span every region the PS3 memory map uses, not just the
 * game image: sys_ppu_thread_create puts thread stacks at 0xD0000000, so a
 * smaller arena makes every spawned thread's stack access out of bounds. */
#define VM_SIZE       0x100010000ull   /* the full 32-bit guest space + a 64K guard */
#define STACK_TOP     0x0FF00000u      /* main-thread stack, below the 0x10000000 segment */
#define DEFAULT_INTERNAL_HEIGHT 720

/* Guest display coordinates are 1280x720. The backend separately rasterizes
 * them at PS3_RENDER_RESOLUTION. PS3_INTERNAL is the legacy diagnostic override
 * for the logical extent. */
static void internal_resolution(uint32_t* out_w, uint32_t* out_h)
{
    int height = DEFAULT_INTERNAL_HEIGHT;
    const char* value = getenv("PS3_INTERNAL");
    if (value && *value) {
        int parsed = atoi(value);
        if (parsed >= 480 && parsed <= 2160)
            height = parsed;
        else
            fprintf(stderr, "[output] PS3_INTERNAL=%s is not a height; using %dp\n",
                    value, DEFAULT_INTERNAL_HEIGHT);
    }
    if (height & 1) height++;
    *out_h = (uint32_t)height;
    *out_w = (uint32_t)((height * 16 + 8) / 9) & ~1u;
}

/* ---------------------------------------------------------------------------
 * Frame clock
 * -----------------------------------------------------------------------*/
/* On real hardware the RSX raises a vblank interrupt about 60 times a second
 * and that is what drives the game's frame loop. With no RSX it is synthesized
 * here: a host thread calls cellGcmTickVBlank/TickFlip, which invoke the
 * handlers the guest registered, and drains the GCM FIFO. Without this the
 * title initialises, registers its handlers and then waits forever.
 *
 * The ticks are driven off real elapsed time rather than off how long present()
 * took. A hidden or occluded window makes present block hard, and pacing the
 * ticks behind it paces the whole game behind it. */
static volatile LONG g_frames_presented = 0;

/* Frames handed to the backend at a guest FLIP boundary -- one per frame the
 * guest actually finished. The presents made before the guest's first flip, so
 * a fresh window is not left blank through a long boot, carry no guest frame
 * and are deliberately not counted. */
extern "C" unsigned ppu_boot_frames_presented(void)
{
    return (unsigned)g_frames_presented;
}

static bool present_guest_frame(const ps3_guest_perf_sample* guest, rsx_d3d12_present_flip flip)
{
#ifdef _WIN32
    const bool delegated = rsx_d3d12_backend_present_guest(guest, flip) != 0;
#else
    (void)guest;
    (void)flip;
    rsx_backend_present();
    const bool delegated = false;
#endif
    /* This thread increments and guest threads read, so interlocked rather
     * than a volatile ++, which on arm64 is neither atomic nor a fence. */
    InterlockedIncrement(&g_frames_presented);
    return delegated;
}

/* The vblank tick drives the guest frame loop. 60 Hz is the title's native
 * cadence; PS3_TICK_HZ=90/120 is an experiment for high-refresh monitors (the
 * guest may then run its logic faster, so keep 60 unless validated). */
static double s_tick_ms = 0.0;
static void tick_rate_init(void)
{
    if (s_tick_ms > 0.0) return;
    const char* value = getenv("PS3_TICK_HZ");
    double hz = value ? atof(value) : 60.0;
    if (hz < 30.0 || hz > 240.0) hz = 60.0;
    s_tick_ms = 1000.0 / hz;
}

static unsigned frame_clock_due_ticks(double now, double* next_tick)
{
    if (now < *next_tick) return 0;
    double due_d = (now - *next_tick) / s_tick_ms + 1.0;
    unsigned due = (unsigned)due_d;
    /* A blocked render thread cannot replay seconds of display interrupts.
     * Bound catch-up work and resume at real time after a long stall. */
    if (due > 4) {
        *next_tick = now + s_tick_ms;
        return 4;
    }
    *next_tick += (double)due * s_tick_ms;
    return due;
}

static double s_wait_s = 0.0; unsigned s_wait_n = 0;
static double s_pres_s = 0.0; unsigned s_pres_n = 0;
static double s_qpc_freq2 = 0.0;
static double s_av_cap_wait_ms = 0.0;

static bool av_sync_debug(void)
{
    static int enabled = -1;
    if (enabled < 0) {
        const char* e = getenv("BAKUGAN_AV_SYNC_DEBUG");
        enabled = (e && *e && strcmp(e, "0") != 0) ? 1 : 0;
    }
    return enabled != 0;
}

static double av_sync_now_sec(void)
{
#ifdef _WIN32
    if (s_qpc_freq2 == 0.0) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); s_qpc_freq2 = (double)f.QuadPart; }
    static LONGLONG t0 = 0;
    LARGE_INTEGER c; QueryPerformanceCounter(&c);
    if (t0 == 0) t0 = c.QuadPart;
    return (double)(c.QuadPart - t0) / s_qpc_freq2;
#else
    return 0.0;
#endif
}

/* PS3_FPS_CAP=30|60|0 throttles presentation. The guest still ticks at the
 * vblank rate; this only stops the host from drawing more frames than the
 * selected preset needs, which is what makes the low-end presets useful. */
static void fps_cap_wait(void)
{
    static int cap = -1;
    static int vsync_on = -1;
    static double next = 0.0;
    bool interpolating = false;
    bool cutscene = false;
    if (cap < 0) {
        const char* e = getenv("PS3_FPS_CAP");
        if (e && (!strcmp(e, "monitor") || !strcmp(e, "auto"))) {
#ifdef _WIN32
            DEVMODEW mode{}; mode.dmSize = sizeof mode;
            cap = (EnumDisplaySettingsW(NULL, ENUM_CURRENT_SETTINGS, &mode) &&
                   mode.dmDisplayFrequency > 1) ? (int)mode.dmDisplayFrequency : 60;
#else
            cap = 60;
#endif
        } else {
            cap = e ? atoi(e) : 0;
        }
        if (cap < 0 || cap > 240) cap = 0;
#ifdef _WIN32
        const char* novsync = getenv("PS3_NOVSYNC");
        vsync_on = !novsync || !strcmp(novsync, "0");
#else
        vsync_on = 0;
#endif
    }
#ifdef _WIN32
    static bool was_interpolating = false;
    static bool was_cutscene = false;
    interpolating = bakugan_frame_generation_active();
    cutscene = bakugan::realtime_cutscene_active();
#endif
    const int base_cap = bakugan::effective_fps_cap(cap, interpolating, cutscene);
    static int prev_base_cap = -1;
    double now = 0.0;
    if (base_cap > 0) {
        if (s_qpc_freq2 == 0.0) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); s_qpc_freq2 = (double)f.QuadPart; }
        LARGE_INTEGER c; QueryPerformanceCounter(&c);
        now = (double)c.QuadPart / s_qpc_freq2;
    }
#ifdef _WIN32
    if (was_cutscene != cutscene) {
        if (av_sync_debug())
            fprintf(stderr, "[CUTSCENE] %s flip=%u base_cap=%d\n",
                    cutscene ? "enter" : "leave", cellGcm_flip_request_count(), base_cap);
        was_cutscene = cutscene;
    }
    if (was_interpolating != interpolating || (prev_base_cap >= 0 && prev_base_cap != base_cap)) {
        const bool reanchored = (prev_base_cap >= 0 && base_cap > 0)
            ? bakugan::fps_cap_reanchor_on_transition(prev_base_cap, base_cap, now, &next)
            : false;
        if (base_cap <= 0) next = 0.0;
        if (av_sync_debug()) {
            fprintf(stderr,
                "[AVSYNC][CAP] t=%.3fs interpolating %d->%d reanchor=%d prev_cap=%d base_cap=%d prev_next=%.4f\n",
                av_sync_now_sec(), was_interpolating ? 1 : 0, interpolating ? 1 : 0,
                reanchored ? 1 : 0, prev_base_cap, base_cap, next);
        }
        was_interpolating = interpolating;
        prev_base_cap = base_cap;
        if (reanchored || base_cap <= 0) return;
    }
#endif
    if (base_cap <= 0) {
        prev_base_cap = base_cap;
        return;
    }
    if (next == 0.0) {
        next = now;
        prev_base_cap = base_cap;
        return;
    }
    prev_base_cap = base_cap;
    // When the proxy owns display pacing, cap real frames without reserving
    // the wake margin for a native Present that waits on vertical blank.
    const double remaining = bakugan::fps_cap_step(now, 1.0 / base_cap, vsync_on != 0 && !interpolating, &next);
    if (remaining > 0.0) {
        LARGE_INTEGER c;
        const double target = now + remaining;
        if (remaining > 0.002) Sleep((DWORD)((remaining - 0.001) * 1000.0));
        for (;;) {
            QueryPerformanceCounter(&c);
            if ((double)c.QuadPart / s_qpc_freq2 >= target) break;
            Sleep(0);
        }
        if (av_sync_debug())
            s_av_cap_wait_ms += ((double)c.QuadPart / s_qpc_freq2 - now) * 1000.0;
    }
}

static void report_present_timing(double now_ms, double pres_ms_this, rsx_d3d12_present_flip flip)
{
    fps_cap_wait();
    if (av_sync_debug()) {
        LARGE_INTEGER end; QueryPerformanceCounter(&end);
        const double t_ms = (double)end.QuadPart * 1000.0 / s_qpc_freq2;
        static double win_start_ms = 0.0, prev_ms = 0.0;
        static double win_sum_ms = 0.0, win_max_ms = 0.0, win_pres_ms = 0.0, win_wait0_ms = 0.0;
        static unsigned win_frames = 0, win_deferred = 0, win_coalesced = 0, win_delayed = 0;
        static uint64_t win_disp0 = 0;
        win_deferred += flip.deferred;
        win_coalesced += flip.coalesced;
        win_delayed += flip.delayed;
        if (flip.coalesced) {
            // A one-second total cannot tell which frame in frames.bin lost a flip.
            fprintf(stderr, "[AVSYNC][FLIP] qpc_end_ms=%.3f flip=%u coalesced=%u\n",
                    now_ms, flip.id, flip.coalesced);
        }
#ifdef _WIN32
        const uint64_t disp_now = bakugan_frame_generation_dispatches();
        const int interp_now = bakugan_frame_generation_active() ? 1 : 0;
#else
        const uint64_t disp_now = 0;
        const int interp_now = 0;
#endif
        if (win_start_ms == 0.0) {
            win_start_ms = t_ms;
            win_disp0 = disp_now;
            win_wait0_ms = s_av_cap_wait_ms;
        }
        win_pres_ms += pres_ms_this;
        if (prev_ms > 0.0) {
            const double dt = t_ms - prev_ms;
            win_sum_ms += dt;
            if (dt > win_max_ms) win_max_ms = dt;
            win_frames++;
        }
        prev_ms = t_ms;
        if (win_frames > 0 && (t_ms - win_start_ms) >= 1000.0) {
            const double elapsed_s = (t_ms - win_start_ms) / 1000.0;
            const uint64_t fg_disp_delta = disp_now - win_disp0;
            const double wait_ms_delta = s_av_cap_wait_ms - win_wait0_ms;
            const double real_fps = (double)win_frames / elapsed_s;
            const double est_pres_fps = (double)(win_frames + fg_disp_delta) / elapsed_s;
            fprintf(stderr,
                "[AVSYNC][PACE] t=%.3fs real_fps=%.2f est_pres_fps=%.2f fg_disp=%llu mean_ms=%.2f max_ms=%.2f pres_ms=%.2f wait_ms=%.2f interp=%d deferred=%u coalesced=%u delayed=%u\n",
                av_sync_now_sec(), real_fps, est_pres_fps,
                (unsigned long long)fg_disp_delta,
                win_sum_ms / win_frames, win_max_ms, win_pres_ms, wait_ms_delta, interp_now,
                win_deferred, win_coalesced, win_delayed);
            win_start_ms = t_ms;
            win_frames = 0;
            win_deferred = win_coalesced = win_delayed = 0;
            win_sum_ms = 0.0;
            win_max_ms = 0.0;
            win_pres_ms = 0.0;
            win_wait0_ms = s_av_cap_wait_ms;
            win_disp0 = disp_now;
        }
    }
    /* Opt-in whole guest-frame intervals, including waits and Present. Keep
     * samples in memory: one summary per 120 frames avoids per-frame logging. */
    static int metrics = -1;
    static FILE* frame_times = NULL;
    if (metrics < 0) {
        const char* e = getenv("FRAME_METRICS"); metrics = e && atoi(e) != 0;
        const char* path = getenv("FRAME_TIMES");
        if (path && *path) {
            frame_times = fopen(path, "wb");
            if (frame_times) fwrite("FTIME01", 1, 8, frame_times);
            else fprintf(stderr, "[FRAME times] cannot open %s\n", path);
        }
    }
    if (metrics || frame_times) {
        static double previous = 0.0, intervals[120];
        static double raw[120][2]; /* QPC end in milliseconds, interval in milliseconds */
        static unsigned count = 0;
        if (previous > 0.0) {
            intervals[count] = now_ms - previous;
            raw[count][0] = now_ms;
            raw[count][1] = intervals[count];
            count++;
        }
        previous = now_ms;
        if (count == 120) {
            /* One buffered batch; preserve chronological individual samples
             * before sorting. Shutdown's fflush(NULL) commits complete batches. */
            if (frame_times) fwrite(raw, sizeof(raw[0]), count, frame_times);
            if (metrics) {
                double sum = 0.0;
                for (unsigned i = 0; i < count; ++i) {
                    sum += intervals[i];
                    double value = intervals[i];
                    unsigned j = i;
                    while (j && intervals[j - 1] > value) {
                        intervals[j] = intervals[j - 1];
                        --j;
                    }
                    intervals[j] = value;
                }
                fprintf(stderr, "[FRAME metrics] n=120 mean_ms=%.3f p50_ms=%.3f p95_ms=%.3f p99_ms=%.3f min_ms=%.3f max_ms=%.3f\n",
                        sum / count, intervals[59], intervals[113], intervals[118], intervals[0], intervals[119]);
            }
            count = 0;
        }
    }
}
static void present_timed(rsx_d3d12_present_flip flip)
{
    LARGE_INTEGER a, b;
    const ps3_guest_perf_sample* guest = nullptr;
#ifdef _WIN32
    ps3_guest_perf_sample sample;
    if (ps3_guest_perf_enabled) {
        ps3_gp_sample_flip(flip.id, &sample);
        guest = &sample;
    }
#endif
    QueryPerformanceCounter(&a);
    const bool delegated = present_guest_frame(guest, flip);
    QueryPerformanceCounter(&b);
    const double elapsed = (double)(b.QuadPart - a.QuadPart) / s_qpc_freq2;
    s_pres_s += elapsed;
    ++s_pres_n;
    if (!delegated) {
        const double end_ms = (double)b.QuadPart * 1000.0 / s_qpc_freq2;
#ifdef _WIN32
        if (guest) ps3_gp_present(guest, end_ms);
#endif
        report_present_timing(end_ms, elapsed * 1000.0, flip);
    }
}

static double s_pump_s = 0.0;

static bool frame_log_enabled(void)
{
    static int enabled = -1;
    if (enabled < 0) {
        const char* f = getenv("PS3_FRAME_LOG");
        const char* p = getenv("PERF");
        enabled = ((f && atoi(f) != 0) || (p && atoi(p) != 0)) ? 1 : 0;
    }
    return enabled != 0;
}

extern "C" int cellAudioQuit(void);
static volatile LONG s_shutdown_started = 0;
static volatile LONG s_frame_clock_stop = 0;

static void shutdown_subsystems(void)
{
#ifdef _WIN32
    if (InterlockedCompareExchange(&s_shutdown_started, 1, 0) != 0)
        return;
    bakugan::flow::mark_clean_shutdown();
    extern void bakugan_shutdown_video();
    extern void bakugan_input_shutdown();
    bakugan_shutdown_video();
    bakugan_input_shutdown();
    cellAudioQuit();
    rsx_d3d12_backend_shutdown();
    timeEndPeriod(1);
    fflush(NULL);
#endif
}

static int pump_timed(void)
{
    const bool log_frame = frame_log_enabled();
    LARGE_INTEGER a, b;
    if (log_frame) {
        if (s_qpc_freq2 == 0.0) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); s_qpc_freq2 = (double)f.QuadPart; }
        QueryPerformanceCounter(&a);
    }
    int r = rsx_backend_pump();
    if (log_frame) {
        QueryPerformanceCounter(&b);
        s_pump_s += (double)(b.QuadPart - a.QuadPart) / s_qpc_freq2;
    }
#ifdef _WIN32
    if (r != 0) {
        fprintf(stderr, "[shutdown] window closed; shutting down subsystems\n");
        shutdown_subsystems();
        ExitProcess(0);
    }
#endif
    return r;
}

static DWORD WINAPI frame_clock(LPVOID)
{
    LARGE_INTEGER _f; QueryPerformanceFrequency(&_f);
    const double s_qpc_freq = (double)_f.QuadPart;
    s_qpc_freq2 = s_qpc_freq;
    double s_drain_s = 0.0; unsigned s_drain_n = 0;
    unsigned s_outer_n = 0, s_due_sum = 0, s_pump_n = 0;
    ULONGLONG s_drain_t0 = GetTickCount64();
    const char* title = getenv("PS3_TITLE");
    if (!title || !*title) title = "Bakugan: Battle Brawlers";

    uint32_t internal_w = 0, internal_h = 0;
    internal_resolution(&internal_w, &internal_h);
    fprintf(stderr, "[output] guest display coordinates %ux%u\n", internal_w, internal_h);
    int rsx_ok = (rsx_backend_init(internal_w, internal_h, title) == 0);
    fprintf(stderr, "[rsx] %s backend init %s\n", RSX_BACKEND_NAME,
            rsx_ok ? "OK -- window open" : "FAILED");
    /* Which host thread owns the FIFO drain, so a sampler can tell it apart
     * from the guest threads and the port's other workers. */
    fprintf(stderr, "[frame_clock] host tid=%lu\n", (unsigned long)GetCurrentThreadId());

#ifdef _WIN32
    if (rsx_ok) rsx_d3d12_backend_start_present_worker(report_present_timing);
#endif
    unsigned last_flip = 0;
    bool flip_pending = false;
    bool flip_notified = false;
    rsx_d3d12_present_flip pending_flip{};
    LONGLONG flip_wait_start = 0;
    const auto qpc_now = [] {
        LARGE_INTEGER qpc;
        QueryPerformanceCounter(&qpc);
        return qpc.QuadPart;
    };
    const auto frame_slot = [&] {
#ifdef _WIN32
        // The native worker owns a 3-parity ring. FSR3 never starts it.
        const auto slot = rsx_d3d12_backend_frame_slot(flip_pending ? &pending_flip : nullptr);
        if (flip_pending && slot != RSX_D3D12_SLOT_CLOSED) {
            if (slot == RSX_D3D12_SLOT_READY && flip_wait_start) {
                pending_flip.delayed = (qpc_now() - flip_wait_start) * 1000.0 / s_qpc_freq > 16.7;
                flip_wait_start = 0;
            } else if (slot != RSX_D3D12_SLOT_READY && !flip_wait_start) {
                pending_flip.deferred = 1;
                flip_wait_start = qpc_now();
            }
        }
        return slot;
#else
        return RSX_D3D12_SLOT_READY;
#endif
    };
    const auto slot_ready = [&] { return frame_slot() == RSX_D3D12_SLOT_READY; };
    const auto service_flip = [&](bool after_drain) {
        const unsigned newest = cellGcm_flip_request_count();
        if (!flip_pending) {
            // A direct flip can signal before the toolkit publishes its ID.
            flip_notified |= cellGcm_take_flip_pending() != 0;
            if (newest != last_flip) {
                pending_flip = {};
                pending_flip.id = newest;
                flip_pending = true;
                flip_notified = false;
            }
        }
        const auto slot = frame_slot();
        if (slot != RSX_D3D12_SLOT_READY) {
            if (flip_pending && slot == RSX_D3D12_SLOT_FULL && newest != pending_flip.id) {
                cellGcm_take_flip_pending();
                pending_flip.coalesced += newest - pending_flip.id;
                pending_flip.id = newest;
                // Time the replacement starting when it inherits the pending slot.
                flip_wait_start = qpc_now();
            }
            return false;
        }
        if (!flip_pending) return !flip_notified;

        // Commit the flip actually handed to the backend. A guest flip arriving
        // during submission still belongs to the next batch.
        present_timed(pending_flip);
        last_flip = pending_flip.id;
        flip_pending = false;
        // A pre-drain present can rotate parity. Preserve any new flip boundary
        // before writes begin into the next slot.
        if (after_drain) return true;
        flip_notified = cellGcm_take_flip_pending() != 0;
        return !flip_notified && cellGcm_flip_request_count() == last_flip && slot_ready();
    };
    const bool log_frame = frame_log_enabled();
    const auto drain_fifo = [&] {
        const bool can_record = service_flip(false);
        LARGE_INTEGER a, b;
        if (log_frame) QueryPerformanceCounter(&a);
        if (can_record) cellGcm_rsx_process_fifo();
        else cellGcm_rsx_process_fifo_sync();
        if (log_frame) {
            QueryPerformanceCounter(&b);
            s_drain_s += (double)(b.QuadPart - a.QuadPart) / s_qpc_freq;
            ++s_drain_n;
        }
    };
    LARGE_INTEGER _qpc_init;
    QueryPerformanceCounter(&_qpc_init);
    double next_tick = (double)_qpc_init.QuadPart * 1000.0 / s_qpc_freq;
    double last_boot_present_ms = next_tick - 100.0;
    tick_rate_init();

    while (InterlockedCompareExchange(&s_frame_clock_stop, 0, 0) == 0) {
#ifdef _WIN32
        /* When the 3-parity ring is full or the next parity's GPU fence is
         * still pending, keep pumping window messages and guest ticks. */
        const bool waiting_for_slot = rsx_ok && !slot_ready();
        if (waiting_for_slot) Sleep(1);
        /* A guest waiting on an RSX reference wakes the consumer immediately.
         * A fixed sleep here adds a scheduler delay to every render-pass fence. */
        static int kw = -1;
        if (kw < 0) { const char* e = getenv("PS3_KICKWAIT"); kw = e ? atoi(e) : 1; }
        if (!waiting_for_slot && !flip_pending && !flip_notified && kw > 0 && !cellGcm_fifo_has_commands()) {
            unsigned spun = 0;
            while (spun < 64 && !cellGcm_fifo_has_commands()) {
                YieldProcessor();
                spun++;
            }
            if (!cellGcm_fifo_has_commands()) {
                LARGE_INTEGER _a, _b;
                if (log_frame) QueryPerformanceCounter(&_a);
                cellGcm_fifo_kick_wait(kw);
                if (log_frame) {
                    QueryPerformanceCounter(&_b);
                    s_wait_s += (double)(_b.QuadPart - _a.QuadPart) / s_qpc_freq;
                    s_wait_n++;
                }
            }
        }
#else
        Sleep(4);
#endif
        LARGE_INTEGER _qpc_now;
        QueryPerformanceCounter(&_qpc_now);
        double now = (double)_qpc_now.QuadPart * 1000.0 / s_qpc_freq;

        unsigned due = frame_clock_due_ticks(now, &next_tick);
        s_outer_n++; s_due_sum += due;
        for (unsigned fired = 0; fired < due; fired++) {
            if (rsx_ok && (s_pump_n++, pump_timed()) != 0) rsx_ok = 0;
            cellGcmTickVBlank();
            cellGcmTickFlip();
            if (rsx_ok) {
                // Retire FIFO sync commands every tick, including while a
                // deferred flip is holding the accumulated render batch.
                drain_fifo();
                if (service_flip(true) && last_flip == 0 &&
                    now - last_boot_present_ms >= 100.0 && slot_ready()) {
                    rsx_backend_present();
                    last_boot_present_ms = now;
                }
            }
        }

        /* Drain at the outer cadence too, not only on the 16 ms tick: titles
         * fence every render pass on a label the drain writes, and one wave of
         * those at 16 ms apiece paces the guest into single-figure frame rates.
         * The real RSX writes them in microseconds. */
        if (rsx_ok && due == 0) {
            drain_fifo();
            if ((s_pump_n++, pump_timed()) != 0) {
                rsx_ok = 0;              /* window closed */
                continue;
            }
            /* Present on a guest flip. A present on a fixed clock can catch the
             * drain mid-frame and flash a partial one. Before the first flip
             * present freely, so the window is not blank during boot. */
            if (service_flip(true) && last_flip == 0 &&
                now - last_boot_present_ms >= 100.0 && slot_ready()) {
                rsx_backend_present();
                last_boot_present_ms = now;
            }
        }
        if (log_frame) {
          ULONGLONG t = GetTickCount64();
          if (t - s_drain_t0 >= 2000 && s_drain_n) {
            double secs = (double)(t - s_drain_t0) / 1000.0;
            fprintf(stderr, "[FRAME] outer/s=%.1f due/s=%.1f pump/s=%.0f drain/s=%.0f | drain %.3fs of %.2fs | wait %.3fs | pres %.3fs (%u) | pump %.3fs%c",
                    s_outer_n / secs, (double)s_due_sum / secs, (double)s_pump_n / secs, s_drain_n / secs,
                    s_drain_s, secs, s_wait_s, s_pres_s, s_pres_n, s_pump_s, 10);
            s_outer_n = 0; s_due_sum = 0; s_pump_n = 0; s_drain_s = 0.0; s_drain_n = 0; s_wait_s = 0.0; s_wait_n = 0; s_pres_s = 0.0; s_pres_n = 0; s_pump_s = 0.0; s_drain_t0 = t;
          }
        }
        /* Optional F5/F9 checkpoints. Disabled unless PS3_SCENE_DIR is set. */
        scene_state_tick();
    }
    /* The window owner must drain DXGI and join its worker before exiting. */
    shutdown_subsystems();
    return 0;
}

/* ---------------------------------------------------------------------------
 * VFS root
 * -----------------------------------------------------------------------*/
/* Derive the directory holding PS3_GAME from the EBOOT path
 * <root>/PS3_GAME/USRDIR/EBOOT.elf -> <root>. $PS3_VFS_ROOT overrides. */
static char s_vfs_root[1024];

static void derive_vfs_root(const char* eboot)
{
    const char* env = getenv("PS3_VFS_ROOT");
    if (env && *env) { ppu_vfs_root = env; return; }

    strncpy(s_vfs_root, eboot, sizeof s_vfs_root - 1);
    for (char* p = s_vfs_root; *p; p++) if (*p == '\\') *p = '/';
    /* strip EBOOT.elf, USRDIR and PS3_GAME */
    for (int i = 0; i < 3; i++) { char* s = strrchr(s_vfs_root, '/'); if (s) *s = 0; }
    if (!s_vfs_root[0]) strcpy(s_vfs_root, ".");
    ppu_vfs_root = s_vfs_root;
}

/* ---------------------------------------------------------------------------
 * Guest VM
 * -----------------------------------------------------------------------*/
#ifdef _WIN32
/* Demand-paging for the flat VM: reserve the whole 4 GB guest space, which
 * costs no commit, and commit each 64 KB page on first access. Every 32-bit
 * guest offset is then valid, so a garbage guest pointer reads zero instead of
 * killing the process. Faults outside the arena fall through untouched. */
static LONG WINAPI vm_commit_veh(EXCEPTION_POINTERS* ep)
{
    if (ep->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION) {
        ULONG_PTR fault = ep->ExceptionRecord->ExceptionInformation[1];
        uintptr_t base  = (uintptr_t)vm_base;
        if (vm_base && fault >= base && fault < base + VM_SIZE) {
            void* page = (void*)(fault & ~(uintptr_t)0xFFFF);
            if (VirtualAlloc(page, 0x10000, MEM_COMMIT, PAGE_READWRITE))
                return EXCEPTION_CONTINUE_EXECUTION;
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
#endif

static bool alloc_guest_vm(void)
{
#ifdef _WIN32
    AddVectoredExceptionHandler(1, vm_commit_veh);
    vm_base = (uint8_t*)VirtualAlloc(NULL, VM_SIZE, MEM_RESERVE, PAGE_READWRITE);
    ppu_vm_size = 0;              /* the whole space is backed; no OOB guard needed */
#else
    /* No vectored exception handlers off Windows, so the arena is mapped up
     * front and lazily backed by the OS: only pages the title touches cost
     * anything. It stops below the 0xE0000000 mark, so ppu_vm_size arms the
     * loader's bounds check for what is left.
     *
     * mmap, not calloc: vm_commit() hands vm_base + addr to mprotect, which
     * takes page-aligned addresses only. glibc serves an allocation this big
     * from its own mmap chunk and returns a pointer 16 bytes past the page
     * start, so every commit failed with EINVAL and sys_memory_allocate
     * answered ENOMEM to every call. mmap's base is page-aligned and zeroed. */
    void* p = mmap(NULL, 0xE0000000u, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    vm_base = (p == MAP_FAILED) ? nullptr : (uint8_t*)p;
    ppu_vm_size = 0xE0000000u;
#endif
    return vm_base != nullptr;
}

/* ---------------------------------------------------------------------------
 * BAKUGAN_DUMP_TEX=<ms>[,<addr>,<w>,<h>]: dump a guest main-memory texture.
 *
 * The boot frame draws a full-screen quad sampling a texture in XDR at
 * 0xDF60000 (1120x584, A8R8G8B8). If that memory holds no pixels, the quad is
 * black and the question is the loader, not the renderer. Diagnostics only.
 * -----------------------------------------------------------------------*/
/* ---------------------------------------------------------------------------
 * BAKUGAN_WATCH_TEX=<hexEA>[,<bytes>]: watch a guest-memory region and report
 * the first change, with the guest PC of the thread that wrote it. The lifted
 * code stores straight into vm_base (not through vm_write*), so PPU_WWATCH
 * cannot see those writes; this polls the region instead.
 * -----------------------------------------------------------------------*/
extern "C" PPU_THREAD_LOCAL ppu_context* g_active_ctx;

static DWORD WINAPI debug_watch_tex(LPVOID)
{
    const char* e = getenv("BAKUGAN_WATCH_TEX");
    if (!e || !*e) return 0;
    uint32_t addr = 0xDF60000u; size_t n = 0x20000u;
    { const char* c = strchr(e, ',');
      if (c) { addr = (uint32_t)strtoul(c + 1, NULL, 0);
               c = strchr(c + 1, ','); if (c) n = (size_t)strtoul(c + 1, NULL, 0); } }

    uint32_t prev = 0;
    for (size_t i = 0; i < n; i += 4)
        prev = prev * 131u + ((uint32_t)vm_base[addr+i] << 24 | (uint32_t)vm_base[addr+i+1] << 16 |
                              (uint32_t)vm_base[addr+i+2] << 8 | vm_base[addr+i+3]);

    for (int it = 0; it < 20000; it++) {
        Sleep(2);
        uint32_t h = 0;
        for (size_t i = 0; i < n; i += 4)
            h = h * 131u + ((uint32_t)vm_base[addr+i] << 24 | (uint32_t)vm_base[addr+i+1] << 16 |
                            (uint32_t)vm_base[addr+i+2] << 8 | vm_base[addr+i+3]);
        if (h != prev) {
            uint32_t cia = g_active_ctx ? (uint32_t)g_active_ctx->cia : 0;
            uint32_t lr  = g_active_ctx ? (uint32_t)g_active_ctx->lr  : 0;
            fprintf(stderr, "[watch] 0x%08X changed at iter %d: cia=0x%08X lr=0x%08X tid=%u\n",
                    addr, it, cia, lr, g_active_ctx ? (unsigned)g_active_ctx->thread_id : 0);
            fflush(stderr);
            prev = h;
            break;
        }
    }
    if (prev) {} /* keep the loop live under -O2 */
    return 0;
}

static DWORD WINAPI debug_dump_tex(LPVOID)
{
    const char* e = getenv("BAKUGAN_DUMP_TEX");
    if (!e || !*e) return 0;
    unsigned ms = (unsigned)atoi(e);
    unsigned addr = 0xDF60000u, w = 1120, h = 584;
    { const char* c = strchr(e, ',');
      if (c) { addr = (unsigned)strtoul(c + 1, NULL, 0);
               c = strchr(c + 1, ','); if (c) { w = (unsigned)atoi(c + 1);
               c = strchr(c + 1, ','); if (c) h = (unsigned)atoi(c + 1); } } }

    /* BAKUGAN_DUMP_AT=ms[,ms...] dumps the queue at each of those times too,
     * which is how the PPU-side indices are compared before/after the SPU
     * worker touches the line. */
    const char* at = getenv("BAKUGAN_DUMP_AT");
    if (at && *at) {
        char buf[256]; strncpy(buf, at, sizeof buf - 1); buf[sizeof buf - 1] = 0;
        unsigned prev = 0;
        for (char* tok = strtok(buf, ","); tok; tok = strtok(NULL, ",")) {
            unsigned t = (unsigned)atoi(tok);
            const char* tag = tok;
            if (t > prev) Sleep(t - prev);
            prev = t;
            unsigned q = g_ps3_lfq_ea;
            printf("[dump@%ums] tag=%s lfq=0x%08X:", t, tag, q);
            if (!q) { printf(" (not initialised)\n"); fflush(stdout); continue; }
            for (int i = 0; i < 0x20; i += 4) {
                unsigned v = ((unsigned)vm_base[q+i] << 24) | ((unsigned)vm_base[q+i+1] << 16) |
                             ((unsigned)vm_base[q+i+2] << 8) | vm_base[q+i+3];
                printf(" %08X", v);
            }
            printf("\n"); fflush(stdout);
        }
    }

    Sleep(ms);
    size_t bytes = (size_t)w * h * 4;
    FILE* f = fopen("dump_tex.bin", "wb");
    if (f) { fwrite(vm_base + addr, 1, bytes, f); fclose(f); }
    size_t nz = 0;
    for (size_t i = 0; i < bytes; i++) if (vm_base[addr + i]) nz++;
    printf("[dump] tex 0x%08X %ux%u: %zu/%zu non-zero bytes -> dump_tex.bin\n",
           addr, w, h, nz, bytes);

    /* The SPURS LF queue this run created, and the descriptors it was given:
     * both addresses come from the runtime, so the dump is valid whatever the
     * heap layout is. Reads the PPU-side indices, the first 8 elements and the
     * destination of element 0 + its head bytes. */
    if (getenv("BAKUGAN_DUMP_QUEUE")) {
        unsigned q = g_ps3_lfq_ea, buf = g_ps3_lfq_buf;
        printf("[dump] lfqueue 0x%08X depth=%u size=%u:", q, g_ps3_lfq_depth, g_ps3_lfq_size);
        for (int i = 0; i < 0x80; i += 4) {
            unsigned v = ((unsigned)vm_base[q+i] << 24) | ((unsigned)vm_base[q+i+1] << 16) |
                         ((unsigned)vm_base[q+i+2] << 8) | vm_base[q+i+3];
            printf(" %08X", v);
        }
        printf("\n");
        for (int e = 0; e < g_ps3_lfq_first_n; e++) {
            const uint8_t* p = g_ps3_lfq_first[e];
            unsigned w0 = ((unsigned)p[0]<<24)|((unsigned)p[1]<<16)|((unsigned)p[2]<<8)|p[3];
            unsigned w1 = ((unsigned)p[4]<<24)|((unsigned)p[5]<<16)|((unsigned)p[6]<<8)|p[7];
            unsigned w2 = ((unsigned)p[8]<<24)|((unsigned)p[9]<<16)|((unsigned)p[10]<<8)|p[11];
            unsigned w5 = ((unsigned)p[20]<<24)|((unsigned)p[21]<<16)|((unsigned)p[22]<<8)|p[23];
            printf("[dump] elem%d src=0x%08X dst=0x%08X size=0x%X ef=0x%08X\n", e, w0, w1, w2, w5);
            if (e == 0 && w1) {
                /* Raw compressed source, for format identification on the host. */
                {
                    unsigned n = w2 ? (w2 < 0x10000 ? w2 : 0x10000) : 0x10000;
                    FILE* g = fopen("dump_src.bin", "wb");
                    if (g) { fwrite(vm_base + w0, 1, n, g); fclose(g); }
                    printf("[dump] wrote %u bytes of src 0x%08X -> dump_src.bin\n", n, w0);
                    /* Destination: deflate(raw) of the source expands to 64 KB
                     * starting 00 00 00 20 00 2E 04 20, so compare all of it. */
                    g = fopen("dump_dst.bin", "wb");
                    if (g) { fwrite(vm_base + w1, 1, 0x10000, g); fclose(g); }
                    size_t nz = 0;
                    for (int i = 0; i < 0x10000; i++) if (vm_base[w1 + i]) nz++;
                    printf("[dump] wrote 64 KB of dst 0x%08X -> dump_dst.bin (%zu non-zero)\n",
                           w1, nz);
                }
                printf("[dump] dst[0] 0x%08X:", w1);
                for (int i = 0; i < 32; i += 4) {
                    unsigned v = ((unsigned)vm_base[w1+i] << 24) | ((unsigned)vm_base[w1+i+1] << 16) |
                                 ((unsigned)vm_base[w1+i+2] << 8) | vm_base[w1+i+3];
                    printf(" %08X", v);
                }
                printf("\n[dump] src[0] 0x%08X:", w0);
                for (int i = 0; i < 32; i += 4) {
                    unsigned v = ((unsigned)vm_base[w0+i] << 24) | ((unsigned)vm_base[w0+i+1] << 16) |
                                 ((unsigned)vm_base[w0+i+2] << 8) | vm_base[w0+i+3];
                    printf(" %08X", v);
                }
                printf("\n");
            }
        }
        {
            unsigned ef = 0x10016F00u;   /* workload event flag (deterministic heap) */
            printf("[dump] evflag 0x%08X:", ef);
            for (int i = 0; i < 0x80; i += 4) {
                unsigned v = ((unsigned)vm_base[ef+i] << 24) | ((unsigned)vm_base[ef+i+1] << 16) |
                             ((unsigned)vm_base[ef+i+2] << 8) | vm_base[ef+i+3];
                printf(" %08X", v);
            }
            printf("\n");
        }
    }
    return 0;
}

/* ---------------------------------------------------------------------------
 * Main
 * -----------------------------------------------------------------------*/
static void harness_guest_caller(uint32_t opd, uint64_t a0, uint64_t a1,
                                 uint64_t a2, uint64_t a3, uint64_t a4,
                                 uint64_t a5, uint64_t a6, uint64_t a7)
{
    ppu_guest_call(opd, a0, a1, a2, a3, a4, a5, a6, a7);
}

#ifdef _WIN32
/* Save data belongs to the player, not to the checkout the game happens to be
 * launched from: default the root to %LOCALAPPDATA%\BakuganRecomp. The toolkit
 * still honours PS3_GAMEDATA_ROOT, which tests and diagnostics use to point at
 * a scratch directory, and an explicit value wins over this policy. */
static void ensure_host_dirs(const char* path)
{
    char tmp[1200];
    snprintf(tmp, sizeof tmp, "%s", path);
    for (char* p = tmp + 1; *p; p++) {
        if (*p == '\\' || *p == '/') {
            char saved = *p;
            *p = '\0';
            CreateDirectoryA(tmp, NULL);
            *p = saved;
        }
    }
    CreateDirectoryA(tmp, NULL);
}

/* Copy every file under `from` into `to`, never replacing an existing one: a
 * save made after the move is newer than anything the old tree holds. */
static void copy_tree_missing(const char* from, const char* to)
{
    ensure_host_dirs(to);
    char search[1300];
    snprintf(search, sizeof search, "%s\\*", from);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(search, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..")) continue;
        char src[1300], dst[1300];
        snprintf(src, sizeof src, "%s\\%s", from, fd.cFileName);
        snprintf(dst, sizeof dst, "%s\\%s", to, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            copy_tree_missing(src, dst);
        else if (GetFileAttributesA(dst) == INVALID_FILE_ATTRIBUTES)
            CopyFileA(src, dst, TRUE);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}

#define SAVEDATA_SUBPATH "\\dev_hdd0\\home\\00000001\\savedata"

static void prepare_savedata_root(void)
{
    const char* explicit_root = getenv("PS3_GAMEDATA_ROOT");
    if (explicit_root && *explicit_root) return;   /* caller chose the location */

    const std::wstring chosen_w = player::data_root();
    if (!chosen_w.empty()) {
        std::string chosen_u8;
        int len = WideCharToMultiByte(CP_UTF8, 0, chosen_w.data(), (int)chosen_w.size(),
                                      nullptr, 0, nullptr, nullptr);
        if (len > 0) {
            chosen_u8.resize(len);
            WideCharToMultiByte(CP_UTF8, 0, chosen_w.data(), (int)chosen_w.size(),
                                chosen_u8.data(), len, nullptr, nullptr);
        }
        const char* rl_data = getenv("RECOMPLAUNCHER_DATA");
        if (!chosen_u8.empty() && ((rl_data && *rl_data) ||
            (getenv("LOCALAPPDATA") && _stricmp(chosen_u8.c_str(),
             (std::string(getenv("LOCALAPPDATA")) + "\\BakuganRecomp").c_str()) != 0))) {
            ensure_host_dirs(chosen_u8.c_str());
            _putenv_s("PS3_GAMEDATA_ROOT", chosen_u8.c_str());
            printf("[boot] save data root: %s\n", chosen_u8.c_str());
            return;
        }
    }

    const char* local = getenv("LOCALAPPDATA");
    if (!local || !*local) return;                 /* keep the cwd-relative default */

    char root[1024], savedata[1300], marker[1200];
    snprintf(root, sizeof root, "%s\\BakuganRecomp", local);
    snprintf(savedata, sizeof savedata, "%s" SAVEDATA_SUBPATH, root);
    snprintf(marker, sizeof marker, "%s\\.gamedata-migrated", root);
    ensure_host_dirs(root);
    _putenv_s("PS3_GAMEDATA_ROOT", root);
    printf("[boot] save data root: %s\n", root);

    if (GetFileAttributesA(marker) != INVALID_FILE_ATTRIBUTES) return;

    /* Pre-release builds kept saves beside the disc tree (or the cwd). Copy
     * that tree once, then leave a marker so a deleted save cannot resurrect
     * old files on the next boot. */
    char legacy[1300], from[1300];
    int migrated = 0;
    static const char* const kLegacy[] = { "%s\\..\\gamedata", "%s\\gamedata", "." };
    for (size_t i = 0; i < sizeof kLegacy / sizeof kLegacy[0]; i++) {
        if (i < 2)
            snprintf(legacy, sizeof legacy, kLegacy[i], ppu_vfs_root);
        else
            snprintf(legacy, sizeof legacy, "%s", kLegacy[i]);
        snprintf(from, sizeof from, "%s" SAVEDATA_SUBPATH, legacy);
        if (GetFileAttributesA(from) != INVALID_FILE_ATTRIBUTES) {
            printf("[boot] migrating save data from %s\n", legacy);
            copy_tree_missing(from, savedata);
            migrated = 1;
            break;
        }
    }
    FILE* f = fopen(marker, "wb");
    if (f) {
        fprintf(f, "%s\n", migrated ? legacy : "none");
        fclose(f);
    }
}

static void seed_shadercache(const std::filesystem::path& cache_dir)
{
    namespace fs = std::filesystem;
    const wchar_t* local = _wgetenv(L"LOCALAPPDATA");
    if (!local || !*local) return;

    // Keep the marker outside shadercache so the launcher's Clear Cache
    // action can force recompilation without restoring the standalone copy.
    const auto marker = cache_dir.parent_path() / L".standalone-shadercache-imported";
    std::error_code error;
    if (fs::exists(marker, error) || error) return;

    const auto source = fs::path(local) / L"BakuganRecomp" / L"shadercache";
    unsigned copied = 0;
    if (fs::exists(source, error)) {
        for (fs::directory_iterator it(source, error), end; !error && it != end; it.increment(error)) {
            const auto name = it->path().filename().wstring();
            const std::wstring_view filename(name);
            const bool shader = (filename.starts_with(L"fp_v4_") || filename.starts_with(L"vs_v1_")) &&
                                filename.ends_with(L".cache");
            const bool pipeline = filename.starts_with(L"pso_v1_") && filename.ends_with(L".bin");
            if (!shader && !pipeline)
                continue;
            const auto status = it->symlink_status(error);
            if (error) break;
            if (!fs::is_regular_file(status))
                continue;
            const auto destination = cache_dir / name;
            if (fs::exists(destination, error))
                continue;
            if (error) break;

            // Publish whole files and let any concurrent profile cache writer
            // win. The backend still checks the adapter and cache format.
            wchar_t temporary[MAX_PATH];
            if (!GetTempFileNameW(cache_dir.c_str(), L"bkr", 0, temporary))
                return;
            const bool installed = CopyFileW(it->path().c_str(), temporary, FALSE) &&
                                   SetFileAttributesW(temporary, FILE_ATTRIBUTE_NORMAL) &&
                                   MoveFileExW(temporary, destination.c_str(), MOVEFILE_WRITE_THROUGH);
            if (installed) {
                ++copied;
            } else {
                DeleteFileW(temporary);
                if (!fs::exists(destination, error) || error)
                    return;
            }
        }
    }
    if (error) return;
    HANDLE imported = CreateFileW(marker.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
    if (imported != INVALID_HANDLE_VALUE)
        CloseHandle(imported);
    if (copied)
        printf("[shadercache] seeded %u local cache files into the launcher profile\n", copied);
}

static void prepare_shadercache_root(void)
{
    const wchar_t* explicit_cache = _wgetenv(L"PS3_SHADERCACHE");
    if (explicit_cache && *explicit_cache) return;

    const std::wstring root = player::data_root();
    if (root.empty()) return;
    const wchar_t* local = _wgetenv(L"LOCALAPPDATA");
    const bool is_default = local && *local &&
        _wcsicmp(root.c_str(), (std::wstring(local) + L"\\BakuganRecomp").c_str()) == 0;
    if (is_default && !_wgetenv(L"RECOMPLAUNCHER_DATA")) return;

    const auto cache_dir = std::filesystem::path(root) / L"cache" / L"shadercache";
    _wputenv_s(L"PS3_SHADERCACHE", cache_dir.c_str());
    std::error_code error;
    std::filesystem::create_directories(cache_dir, error);
    if (!error)
        seed_shadercache(cache_dir);
}

static bool resolve_game_elf_path(const char* input, std::string& out_elf)
{
    if (!input || !*input) return false;
    DWORD attrs = GetFileAttributesA(input);
    if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY)) {
        std::string base(input);
        while (!base.empty() && (base.back() == '\\' || base.back() == '/'))
            base.pop_back();
        static const char* const kCandidates[] = {
            "/PS3_GAME/USRDIR/EBOOT.elf",
            "/USRDIR/EBOOT.elf",
            "/game/PS3_GAME/USRDIR/EBOOT.elf",
            "/EBOOT.elf",
        };
        for (const char* suffix : kCandidates) {
            std::string candidate = base + suffix;
            DWORD cand_attrs = GetFileAttributesA(candidate.c_str());
            if (cand_attrs != INVALID_FILE_ATTRIBUTES && !(cand_attrs & FILE_ATTRIBUTE_DIRECTORY)) {
                out_elf = candidate;
                return true;
            }
        }
        return false;
    }
    out_elf = input;
    return true;
}
#else
static void prepare_savedata_root(void) {}
static void prepare_shadercache_root(void) {}
static bool resolve_game_elf_path(const char* input, std::string& out_elf)
{
    if (!input || !*input) return false;
    out_elf = input;
    return true;
}
#endif

/* Both retail ELFs are 7,144,736 bytes, so the file size cannot tell the
 * regions apart. The title id is embedded in the image's rodata; scanning for
 * it is what lets a regional build refuse the other region's EBOOT.elf with a
 * clear message instead of dispatching the wrong lifted code. */
static bool elf_has_title_id(const char* path, const char* title)
{
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return false; }
    const long size = ftell(f);
    if (size <= 0) { fclose(f); return false; }
    rewind(f);
    std::vector<char> data(static_cast<size_t>(size));
    const size_t got = fread(data.data(), 1, data.size(), f);
    fclose(f);
    if (got != data.size()) return false;
    const size_t n = strlen(title);
    if (!n || n > data.size()) return false;
    for (size_t i = 0; i + n <= data.size(); ++i)
        if (memcmp(data.data() + i, title, n) == 0) return true;
    return false;
}

int main(int argc, char** argv)
{
#if defined(BAKUGAN_SPU_SSE41)
    int cpu_features[4];
    __cpuid(cpu_features, 1);
    if (!(cpu_features[2] & (1 << 19))) {
        fprintf(stderr, "This build requires SSE4.1. Rebuild with -DPORT_SPU_SSE41=OFF for this CPU.\n");
#ifdef _WIN32
        const bool spanish = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
        MessageBoxW(
            NULL,
            spanish
                ? L"Este procesador no soporta instrucciones SSE4.1, necesarias para ejecutar Bakugan: Battle Brawlers."
                : L"This CPU does not support SSE4.1 instructions, which are required to run Bakugan: Battle Brawlers.",
            L"Bakugan: Battle Brawlers",
            MB_OK | MB_ICONERROR);
#endif
        return 2;
    }
#if defined(BAKUGAN_SPU_AVX2)
    int cpu_extended[4];
    __cpuidex(cpu_extended, 7, 0);
    if (!(cpu_extended[1] & (1 << 5)) || !(cpu_features[2] & (1 << 27)) ||
        !(cpu_features[2] & (1 << 28))) {
        fprintf(stderr, "This build requires AVX2. Rebuild with -DPORT_SPU_AVX2=OFF for this CPU.\n");
#ifdef _WIN32
        const bool spanish = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
        MessageBoxW(
            NULL,
            spanish
                ? L"Este procesador (o el sistema operativo) no soporta AVX2, necesario para ejecutar Bakugan: Battle Brawlers."
                : L"This CPU (or OS configuration) does not support AVX2, which is required to run Bakugan: Battle Brawlers.",
            L"Bakugan: Battle Brawlers",
            MB_OK | MB_ICONERROR);
#endif
        return 2;
    }
#endif
#endif
    const char* game_arg = nullptr;
    const char* data_arg = nullptr;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--game") && i + 1 < argc) {
            game_arg = argv[++i];
        } else if (!strncmp(argv[i], "--game=", 7)) {
            game_arg = argv[i] + 7;
        } else if (!strcmp(argv[i], "--data") && i + 1 < argc) {
            data_arg = argv[++i];
        } else if (!strncmp(argv[i], "--data=", 7)) {
            data_arg = argv[i] + 7;
        } else if (!game_arg && argv[i][0] != '-') {
            game_arg = argv[i];
        }
    }
    if (!game_arg || !*game_arg) {
        printf("usage: %s <PPU ELF | --game <path>> [--data <path>]\n", argv[0]);
        return 2;
    }
    std::string resolved_elf;
    if (!resolve_game_elf_path(game_arg, resolved_elf)) {
        fprintf(stderr, "ERROR: could not find EBOOT.elf under %s\n", game_arg);
        return 2;
    }
#ifdef _WIN32
    if (data_arg && *data_arg)
        _putenv_s("RECOMPLAUNCHER_DATA", data_arg);
    prepare_shadercache_root();
#endif

#ifdef _WIN32
#pragma comment(lib, "winmm.lib")
    /* Multistream generates SPU mixer kernels in high local store. They have
     * no static image to lift; execute live bytes and rejoin compiled code.
     * Keep an explicit 0 override for diagnosis. Set before any worker starts. */
    if (!getenv("SPU_INTERP_UNLIFTED")) _putenv_s("SPU_INTERP_UNLIFTED", "1");
    /* This title has complete FIFO flip markers. A clear is a render pass,
     * not a reliable frame boundary: arena draw counts must not make later
     * menu frames accumulate. Preserve the game's own 30 Hz pacing. */
    if (!getenv("RSX_ACCUM_FRAME")) _putenv_s("RSX_ACCUM_FRAME", "1");
    if (!getenv("GCM_FULL_FRAMES")) _putenv_s("GCM_FULL_FRAMES", "1");
    /* Pack frozen vertex staging while the owner prepares draw materials.
     * Preserve RSX_PACK_WORKERS=0 as the synchronous diagnostic path. */
    if (!getenv("RSX_PACK_WORKERS")) _putenv_s("RSX_PACK_WORKERS", "2");
    /* The title's dlmalloc grows via sys_memory_allocate and never calls
     * sys_memory_free; long multi-battle + shop + deck sessions can exceed
     * 213 MiB. Use the full 254 MiB available inside 0x10000000..0x20000000. */
    if (!getenv("PS3_USER_MEM_MB")) _putenv_s("PS3_USER_MEM_MB", "254");
    /* The aborted-first-save stub is hidden once the SFO has set the title id
     * (see below); the name must follow BLES00758/BLUS30356, not be fixed. */
    /* This title needs a quiet log even when stderr is a file or a pipe: the
     * per-event lines share one FILE lock and starve the guest, and the title
     * then loses its HUD and cinematics. The launcher already exports 0, but a
     * direct shortcut or a stale environment must not be able to change that.
     * PS3_VERBOSE=1 still opts in explicitly. */
    {
        player::Config cfg;
        std::wstring cfg_error;
        if (player::load(cfg, player::config_path(), &cfg_error, !getenv("BAKUGAN_IPC_SIM") && !getenv("BAKUGAN_LAN_HOST"))) {
            auto set_default = [](const char* key, const std::wstring& value) {
                if (!getenv(key)) {
                    std::string text(value.begin(), value.end());
                    _putenv_s(key, text.c_str());
                }
            };
            // Explicit diagnostic settings take precedence over player.ini.
            set_default(PS3_ENV_RENDER_RESOLUTION, cfg.render_resolution);
            set_default("PS3_AA", cfg.aa_mode);
            set_default("PS3_ANISO", std::to_wstring(cfg.aniso));
            set_default("PS3_LOD_BIAS", cfg.lod_bias);
            set_default("PS3_GRADE", cfg.grade);
            set_default("PS3_WINDOW_MODE", cfg.display_mode);
            set_default("PS3_WINDOW_MONITOR", L"primary");
            /* The launcher's "HD texture pack" setting wins over a stale shell
             * (PS3_HD_TEX=2 in the environment must not re-enable it). On is
             * left alone: the runtime auto-detects the installed pack. */
            if (!cfg.hd_textures) _putenv_s("PS3_HD_TEX", "0");
            if (cfg.card_style && !getenv("BAKUGAN_CUSTOM_TEXTURES_DIR")) {
                const auto cards = player::card_pack(cfg.card_style);
                if (!cards.empty()) _wputenv_s(L"BAKUGAN_CUSTOM_TEXTURES_DIR", cards.c_str());
            }
            set_default("PS3_DS_MUSIC", cfg.ds_music ? L"1" : L"0");
            set_default("PS3_ONLINE_MOD", cfg.online_multiplayer ? L"1" : L"0");
            const auto profile = player::data_root();
            const auto naga = cfg.white_naga
                                  ? player::pal_pack(profile, "white_naga") : L"";
            set_default("PS3_MOD_NAGA", naga.empty() ? L"0" : L"1");
            if (!naga.empty() && !getenv("PS3_MOD_NAGA_DIR"))
                _wputenv_s(L"PS3_MOD_NAGA_DIR", naga.c_str());
            if (cfg.extra_players && !getenv("PS3_EXTRA_PLAYERS"))
                _wputenv_s(L"PS3_EXTRA_PLAYERS", player::pal_pack(profile, "extra_players").c_str());
            const auto female = cfg.female_mc
                                    ? player::female_mc_pack(profile, BAKUGAN_REGION_IS_NTSCU) : L"";
            set_default("PS3_MOD_FEMALE_MC", female.empty() ? L"0" : L"1");
            if (!female.empty() && !getenv("PS3_MOD_FEMALE_MC_DIR"))
                _wputenv_s(L"PS3_MOD_FEMALE_MC_DIR", female.c_str());
            set_default("PS3_SKIP_INTRO", cfg.skip_intro ? L"1" : L"0");
            set_default("PS3_CHALLENGE_MODE", cfg.challenge_mode);
            set_default("PS3_CHALLENGE_SEED", std::to_wstring(cfg.challenge_seed));
            const bool default_input = !player::has_input_overrides(cfg);
            if (!default_input && !getenv("PS3_PLAYER_CONFIG")) {
                const std::wstring wpath = player::config_path();
                _wputenv_s(L"PS3_PLAYER_CONFIG", wpath.c_str());
            }
            if (cfg.language != L"auto") set_default("PS3_LANG", cfg.language);
            /* PT-BR patches the English base resources in memory; keep the
             * locale-specific pack isolated from custom textures and HD packs. */
            if (cfg.language == L"pt-br") {
                const auto ptbr_dir = std::filesystem::path(player::data_root()) /
                                      L"mods" / L"pt_br";
                std::error_code ec;
                if (std::filesystem::is_directory(ptbr_dir, ec))
                    _wputenv_s(L"BAKUGAN_PT_BR_DIR", ptbr_dir.c_str());
            }
        } else {
            fprintf(stderr, "[boot] invalid player.ini; using defaults\n");
        }
        if (!getenv(PS3_ENV_FPS_CAP))
            _putenv_s(PS3_ENV_FPS_CAP, PS3_DEFAULT_FPS_CAP);
        _wputenv_s(bakugan::FRAME_GEN_ENV, player::resolve_frame_gen(cfg).c_str());
        const std::wstring resolved_prompts = player::resolve_button_prompts(cfg);
        _wputenv_s(L"PS3_BUTTON_PROMPTS", resolved_prompts.c_str());
        player::ButtonPromptStyle initial_prompt_fallback = player::ButtonPromptStyle::PlayStation;
        if (const char* rl_pad = getenv("RECOMPLAUNCHER_PAD"); rl_pad && !_stricmp(rl_pad, "xbox"))
            initial_prompt_fallback = player::ButtonPromptStyle::Xbox;
        rsx_d3d12_backend_set_button_prompts(static_cast<int>(
            player::resolve_prompt_style(resolved_prompts, initial_prompt_fallback)));
    }
    // The old diagnostic override is still used by preview shortcuts.
    const char* requested_resolution = getenv(PS3_ENV_RENDER_RESOLUTION);
    const char* render_scale = getenv("PS3_RENDER_SCALE");
    if (render_scale && strcmp(render_scale, "1") == 0) requested_resolution = "720p";
    if (render_scale && strcmp(render_scale, "2") == 0) requested_resolution = "1440p";
    if (render_scale && strcmp(render_scale, "3") == 0) requested_resolution = "2160p";
    unsigned render_height = 1080;
    if (requested_resolution && _stricmp(requested_resolution, "720p") == 0) render_height = 720;
    if (requested_resolution && _stricmp(requested_resolution, "1440p") == 0) render_height = 1440;
    if (requested_resolution && _stricmp(requested_resolution, "2160p") == 0) render_height = 2160;
    _putenv_s(PS3_ENV_RENDER_RESOLUTION, (std::to_string(render_height) + "p").c_str());
    /* NTSC-U ships English and French audio/menu data, plus optional PT-BR mod.
     * Resolve "auto" to the host language when supported, and clamp stale PAL
     * values (for example "es" copied from a PAL player.ini) to English. */
    if (BAKUGAN_REGION_IS_NTSCU) {
        const char* lang = getenv("PS3_LANG");
        if (!lang || (strcmp(lang, "en") && strcmp(lang, "fr") && _stricmp(lang, "pt-br"))) {
            const bool french = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_FRENCH;
            _putenv_s("PS3_LANG", french ? "fr" : "en");
        }
    }
    if (!getenv("PS3_VERBOSE")) _putenv_s("PS3_VERBOSE", "0");
    /* The same applies to the renderer's diagnostic switches: every one of
     * these was documented to remove HUD, cinematics or cards. Clearing them
     * here makes the shipped executable independent of the shell or shortcut
     * that started it. PS3_DEBUG=1 keeps them for deliberate diagnosis. */
    if (!getenv("PS3_DEBUG")) {
        static const char* const kBreaksImage[] = {
            "SRV_SHADOW", "DRAW_KEEP_TEX", "DRAW_LAST_TEX", "DRAW_KEEP_BLEND",
            "TEX_MARKEMPTY", "EMPTYTEX", "DEPTH_OFF", "TEX_RESOLVE_AUTO",
            "PS3_NOVSYNC", "SPU_CH_BLOCK"};
        for (size_t i = 0; i < sizeof kBreaksImage / sizeof kBreaksImage[0]; i++) {
            const char* value = getenv(kBreaksImage[i]);
            if (value && (strcmp(kBreaksImage[i], "PS3_NOVSYNC") || strcmp(value, "0"))) {
                fprintf(stderr, "[boot] ignoring %s=%s (breaks HUD/cinematics)\n",
                        kBreaksImage[i], value);
                _putenv_s(kBreaksImage[i], "");
            }
        }
    }
    /* 1 ms timer resolution. The default granularity is about 15.6 ms, which
     * inflates every shorter wait the title makes and throttles the whole
     * thing. POSIX timers are already fine-grained. */
    timeBeginPeriod(1);
    setvbuf(stdout, NULL, _IONBF, 0);   /* unbuffered: do not lose prints on a kill */
#endif

    printf("=== ps3recomp game runner ===\n");

#ifdef _WIN32
    if (bakugan::female_mc::is_enabled()) {
        if (!getenv("NATIVE_CHAR")) _putenv_s("NATIVE_CHAR", "6");
        if (!getenv("NATIVE_CHAR_MANIFEST")) {
            const auto manifest = bakugan::female_mc::resolve_manifest(getenv("PS3_VFS_ROOT"));
            if (!manifest.empty()) _wputenv_s(L"NATIVE_CHAR_MANIFEST", manifest.c_str());
        }
    } else {
        _putenv_s("NATIVE_CHAR", "0");
    }
#endif

    if (const char* report = getenv("BAKUGAN_BOOT_REPORT")) {
        if (FILE* file = fopen(report, "wb")) {
            const char* keys[] = {"PS3_DEBUG", "PS3_VERBOSE", "PS3_VFS_ROOT", "PS3_GAMEDATA_ROOT", "PS3_SHADERCACHE",
                "PS3_PLAYER_CONFIG", "PS3_INTERNAL", PS3_ENV_RENDER_RESOLUTION, "PS3_RENDER_SCALE", "PS3_OUTPUT", "PS3_AA",
                PS3_ENV_FRAME_GEN, "PS3_FPS_CAP", "PS3_TICK_HZ", "PS3_WINDOW_MODE",
                "PS3_WINDOW_MONITOR", "PS3_LANG", "PS3_ANISO",
                "PS3_LOD_BIAS", "PS3_GRADE", "PS3_BUTTON_PROMPTS", "PS3_DS_MUSIC", "PS3_ONLINE_MOD",
                "PS3_MOD_FEMALE_MC", "PS3_MOD_FEMALE_MC_DIR", "NATIVE_CHAR", "NATIVE_CHAR_MANIFEST",
                "SPU_INTERP_UNLIFTED", "RSX_ACCUM_FRAME", "GCM_FULL_FRAMES",
                "RSX_PACK_WORKERS", "PS3_USER_MEM_MB", "RSX_DXC_PATH", "RSX_VS_DUMP_HASH", "PAD_REPLAY", "PAD_CLOCK",
                "PS3_SAVEDATA_CHOICE"};
            for (const char* key : keys)
                fprintf(file, "%s=%s\n", key, getenv(key) ? getenv(key) : "<unset>");
            fprintf(file, "PS3_UNLOCK_HIDDEN_BAKUGAN=on\n");
            bakugan::write_fidelityfx_boot_report(file);
            fprintf(file, "stdio_types=%lu,%lu,%lu priority=%lu\n",
                GetFileType(GetStdHandle(STD_INPUT_HANDLE)),
                GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)),
                GetFileType(GetStdHandle(STD_ERROR_HANDLE)), GetPriorityClass(GetCurrentProcess()));
            fclose(file);
        }
    }

    /* BAKUGAN_ENV_DUMP=<path>: dump the child's whole environment. The
     * launcher rewrites and clears several PS3_* variables before spawning, so
     * the inherited environment is the only place to see that difference. */
    if (const char* dump = getenv("BAKUGAN_ENV_DUMP")) {
        if (FILE* file = fopen(dump, "wb")) {
            std::vector<std::string> vars;
            if (LPWCH block = GetEnvironmentStringsW()) {
                for (LPWCH p = block; *p; p += wcslen(p) + 1) {
                    int n = WideCharToMultiByte(CP_UTF8, 0, p, -1, nullptr, 0, nullptr, nullptr);
                    if (n > 1) {
                        std::string s((size_t)n, '\0');
                        WideCharToMultiByte(CP_UTF8, 0, p, -1, s.data(), n, nullptr, nullptr);
                        s.pop_back();
                        vars.push_back(std::move(s));
                    }
                }
                FreeEnvironmentStringsW(block);
            }
            std::sort(vars.begin(), vars.end());
            for (const std::string& v : vars) fprintf(file, "%s\n", v.c_str());
            fclose(file);
        }
    }

    if (!alloc_guest_vm()) {
        fprintf(stderr, "ERROR: could not allocate the guest address space\n");
        return 1;
    }

    uint32_t entry = ppu_load_elf(resolved_elf.c_str());
    if (!entry) {
        fprintf(stderr, "ERROR: could not load %s\n", resolved_elf.c_str());
        return 1;
    }

    if (!elf_has_title_id(resolved_elf.c_str(), BAKUGAN_TITLE_ID)) {
        const bool has_eu = elf_has_title_id(resolved_elf.c_str(), "BLES00758");
        const bool has_us = elf_has_title_id(resolved_elf.c_str(), "BLUS30356");
        const char* detected = has_us ? "BLUS30356 (NTSC-U)" :
                               has_eu ? "BLES00758 (PAL)" : "an unknown title";
        fprintf(stderr,
                "ERROR: the selected EBOOT.elf is %s but this build is %s.\n"
                "Install with the matching regional build: BLES00758 uses "
                "BakuganRecomp.exe, BLUS30356 uses BakuganRecomp-US.exe.\n",
                detected, BAKUGAN_TITLE_ID);
        return 1;
    }

    // Saves can refer to restored shop entries even if an old INI disabled them.
    const size_t patch_vm_size = ppu_vm_size ? static_cast<size_t>(ppu_vm_size)
                                             : static_cast<size_t>(VM_SIZE);
    const bool store_patched = bakugan::apply_hidden_bakugan_store_patch(vm_base, patch_vm_size);
    if (store_patched)
        printf("[store] hidden Bakugan store patch applied (Manion WA/EA/LI/DA/WI, Ravenoid, Warius, Terrorclaw WI)\n");
    else
        fprintf(stderr, "[store] hidden Bakugan store patch skipped (ELF signature mismatch)\n");

    if (bakugan::apply_all_attributes_store_patch(vm_base, patch_vm_size))
        printf("[store] all-attribute Bakugan store patch applied (38/38 base slots enabled for all 6 attributes)\n");
    else
        fprintf(stderr, "[store] all-attribute Bakugan store patch skipped (ELF signature mismatch)\n");

    derive_vfs_root(resolved_elf.c_str());
    printf("[boot] VFS root: %s\n", ppu_vfs_root);
    if (bakugan::is_naga_mod_enabled()) {
        extern bool bakugan_install_naga_d00_overlay(const char* vfs_root);
        if (bakugan_install_naga_d00_overlay(ppu_vfs_root)) {
            if (bakugan::apply_naga_store_patch(vm_base, patch_vm_size))
                printf("[naga] store/stats patch applied (sp=66 Darkus, slot 38, 500 BP, 470G)\n");
            else
                fprintf(stderr, "[naga] store/stats patch skipped (ELF signature mismatch)\n");
        }
    }
    if (bakugan::is_alpha_hydranoid_mod_enabled()) {
        extern bool bakugan_install_alpha_hydranoid_d00_overlay(const char* vfs_root);
        if (bakugan_install_alpha_hydranoid_d00_overlay(ppu_vfs_root)) {
            if (bakugan::apply_alpha_hydranoid_store_patch(vm_base, patch_vm_size))
                printf("[alpha-hydranoid] store/stats patch applied (sp=67, slot 39, 500 BP, 480G, all 6 attrs)\n");
            else
                fprintf(stderr, "[alpha-hydranoid] store/stats patch skipped (ELF signature mismatch)\n");
        }
    }
    extern bool bakugan_prepare_manual_lab();
    if (!bakugan_prepare_manual_lab()) {
        fprintf(stderr, "[boot] Invalid Manual lab session. Use tools/manual_lab.py.\n");
        return 1;
    }
    prepare_savedata_root();
#ifdef _WIN32
    bakugan::challenge_init(player::data_root(), vm_base, patch_vm_size);
    {
        bakugan::game_plugins::InitOptions gp;
        gp.data_root = player::data_root();
        wchar_t exe_buf[MAX_PATH]{};
        if (GetModuleFileNameW(nullptr, exe_buf, MAX_PATH) > 0)
            gp.exe_dir = std::filesystem::path(exe_buf).parent_path();
#ifdef BAKUGAN_VERSION
        gp.host_version = BAKUGAN_VERSION;
#else
        gp.host_version = "1.5.3.4";
#endif
        gp.title_id = BAKUGAN_TITLE_ID;
        gp.is_ntscu = (BAKUGAN_REGION_IS_NTSCU != 0);
        gp.vm_base = vm_base;
        gp.vm_size = patch_vm_size;
        gp.vfs_root = ppu_vfs_root;
        const auto ini_path = gp.data_root / L"player.ini";
        wchar_t dis_buf[1024]{};
        GetPrivateProfileStringW(L"Plugins", L"Disabled", L"", dis_buf, 1024, ini_path.c_str());
        const int n = WideCharToMultiByte(CP_UTF8, 0, dis_buf, -1, nullptr, 0, nullptr, nullptr);
        if (n > 1) {
            gp.disabled_plugins_csv.resize(static_cast<size_t>(n - 1));
            WideCharToMultiByte(CP_UTF8, 0, dis_buf, -1, gp.disabled_plugins_csv.data(), n - 1, nullptr, nullptr);
        }
        gp.arena_continua_opt_in =
            GetPrivateProfileIntW(L"Mods", L"ArenaContinua", 0, ini_path.c_str()) != 0;
        bakugan::game_plugins::initialize(gp);
    }
#endif

    /* Real title id (BLES00758) and title name, from the game's own PARAM.SFO.
     * cellGame/cellSaveData build their /dev_hdd0/game/<id> paths
     * from it; without this call the runtime keeps its BLES00000 placeholder. */
    {
        static const char* const kSfoLayouts[] = {
            "%s/PS3_GAME/PARAM.SFO",   /* vfs root = disc root */
            "%s/../PARAM.SFO",         /* vfs root = .../USRDIR */
            "%s/PARAM.SFO",            /* vfs root = the game dir */
        };
        char sfo[1100];
        int found = 0;
        for (size_t i = 0; i < sizeof kSfoLayouts / sizeof kSfoLayouts[0]; i++) {
            snprintf(sfo, sizeof sfo, kSfoLayouts[i], ppu_vfs_root);
            FILE* f = fopen(sfo, "rb");
            if (f) { fclose(f); found = 1; break; }
        }
        if (!found) snprintf(sfo, sizeof sfo, "%s/PS3_GAME/PARAM.SFO", ppu_vfs_root);
        cellGame_init_from_paramsfo(sfo);
    }

    /* A "-00" directory holding only PARAM.SFO is the aborted first-save stub.
     * Hide that stub from the load chooser; a real -00 save stays visible. The
     * name follows the SFO title id so each region hides its own slot. */
    if (!getenv("PS3_SAVEDATA_HIDE_LOAD")) {
        char hide[96];
        snprintf(hide, sizeof hide, "%s-PLAYER-DATA-00", cellGame_get_title_id());
#ifdef _WIN32
        _putenv_s("PS3_SAVEDATA_HIDE_LOAD", hide);
#else
        setenv("PS3_SAVEDATA_HIDE_LOAD", hide, 1);
#endif
    }

    /* cellOskDialog is a stub that returns a preset string. On first boot the
     * title asks for the player's name and refuses an empty one ("You have not
     * entered a name"), so give it something valid. */
    cellOskDialogSetDefaultResponse(getenv("PS3_PLAYER_NAME") ? getenv("PS3_PLAYER_NAME")
                                                             : "PLAYER");

    ppu_recomp_register();   /* lifted function table -> address map */
    ps3_load_prx_modules();  /* this game's lifted system PRX, if it has any */
    ppu_hle_init();          /* firmware import NID -> HLE handlers */
#if BAKUGAN_REGION_IS_NTSCU
    /* spu_audio_overlays.c registers the EU container VAs. BLUS30356 holds the
     * same two overlay images 0x80 lower, so register that region too. */
    spu_overlay_register_region(bakugan::port_va(0x00676C80u), 0x1FC0u, 6);
    spu_overlay_register_region(bakugan::port_va(0x00678E80u), 0x1310u, 7);
#endif
    extern void bakugan_install_pause_trace();
    bakugan_install_pause_trace();
    extern void bakugan_install_ptbr_language();
    bakugan_install_ptbr_language();
    extern void bakugan_install_pc_input();
    bakugan_install_pc_input();
    if (store_patched) {
        extern void bakugan_install_portrait_patch(const char* vfs_root);
        extern bool bakugan_install_portrait_d00_bridge(const char* vfs_root);
        bakugan_install_portrait_patch(ppu_vfs_root);
        bakugan_install_portrait_d00_bridge(ppu_vfs_root);
    }
    bakugan::native_char::install_ppu_hooks();
    extern bool bakugan_install_ds_music_bridge(const char* vfs_root);
    bakugan_install_ds_music_bridge(ppu_vfs_root);
    ppu_sysprx_register();   /* boot-critical CRT */
    ppu_fs_register();       /* cellFs over the game directory */
    lv2_init_syscalls();     /* the lv2 syscall table */
#ifdef _WIN32
    extern void bakugan_install_trophies();
    bakugan_install_trophies();
    extern void bakugan_install_video();
    bakugan_install_video();
    /* The firmware's save-data applet does not exist here; the in-game
     * overlay stands in for it while cellSaveData blocks the guest. */
    extern void bakugan_savedata_overlay_install(const char* vfs_root);
    bakugan_savedata_overlay_install(ppu_vfs_root);
    bakugan::native_char::register_d3d12_scene_pass();
    bakugan::flow::init_session_marker();
    bakugan::flow::install_crash_handler();
    extern bool bakugan_input_install();
    if (!bakugan_input_install()) return 1;
#endif

    /* Install the guest-callback hook, then start the frame clock. It no-ops
     * until the title registers its vblank and flip handlers during init. */
    g_ps3_guest_caller = harness_guest_caller;
    if (bakugan_output_configure(render_height) != 0) return 1;
#ifdef _WIN32
    if (bakugan_frame_generation_configure() != 0) return 1;
    ps3_guest_perf_init();
#endif
    HANDLE frame_clock_handle = CreateThread(NULL, 4u * 1024 * 1024, frame_clock, NULL, 0, NULL);
    if (!frame_clock_handle) {
        fprintf(stderr, "[frame_clock] thread creation failed\n");
        shutdown_subsystems();
#ifdef _WIN32
        ps3_guest_perf_shutdown();
#endif
        return 1;
    }
    if (getenv("BAKUGAN_DUMP_TEX"))
        CreateThread(NULL, 256u * 1024, debug_dump_tex, NULL, 0, NULL);
    if (getenv("BAKUGAN_WATCH_TEX"))
        CreateThread(NULL, 256u * 1024, debug_watch_tex, NULL, 0, NULL);

    printf("\n[boot] dispatching entry OPD 0x%08X (stack top 0x%08X)\n\n",
           entry, STACK_TOP);

    int rc = ppu_run(entry, STACK_TOP);
    printf("\n[boot] ppu_run returned %d (entry function unwound)\n", rc);
    InterlockedExchange(&s_frame_clock_stop, 1);
    WaitForSingleObject(frame_clock_handle, INFINITE);
    CloseHandle(frame_clock_handle);
#ifdef _WIN32
    ps3_guest_perf_shutdown();
    bakugan::game_plugins::shutdown();
#endif

    /* A title that called sys_process_exit never reaches this line: that path
     * ends in the host exit(). Getting here means the entry function returned
     * instead, so hand back the status the guest published if it published
     * one. Returning a hardcoded 0 would report success for a run that never
     * got anywhere. */
    return g_sys_process_exit_called ? (int)g_sys_process_exit_code : 0;
}
