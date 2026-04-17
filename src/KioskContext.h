#pragma once

#include "LibretroCore.h"
#include "SDLRenderer.h"
#include "SDLAudio.h"
#include "AudioResampler.h"
#include "SessionBackup.h"
#include "UserDatabase.h"
#include <SDL2/SDL.h>
#include <string>
#include <vector>
#include <ctime>
#include <atomic>
#include <csignal>
#include <cmath>
#include <mutex>
#include <cstring>

// ─────────────────────────────────────────────────────────────────────────────
// Application states
// ─────────────────────────────────────────────────────────────────────────────

enum AppState {
    STATE_ATTRACT,
    STATE_NAME_ENTRY,
    STATE_INSTRUCTIONS,
    STATE_EMULATOR,
    STATE_THANK_YOU
};

// ─────────────────────────────────────────────────────────────────────────────
// Profiling
// ─────────────────────────────────────────────────────────────────────────────

struct ProfilingData {
    std::atomic<uint64_t> emu_run_time_ns {0};
    std::atomic<uint64_t> emu_run_count  {0};
    std::atomic<uint64_t> audio_resample_time_ns {0};
    std::atomic<uint64_t> audio_resample_count {0};
    std::atomic<uint64_t> frame_copy_time_ns {0};
    std::atomic<uint64_t> frame_copy_count {0};
    std::atomic<uint64_t> mutex_wait_time_ns {0};
    std::atomic<uint64_t> mutex_wait_count {0};
    std::atomic<uint64_t> audio_queue_time_ns {0};
    std::atomic<uint64_t> audio_queue_count {0};
};

inline uint64_t clock_to_ns(uint64_t delta) {
    static double ns_per_tick = 0.0;
    if (ns_per_tick == 0.0) {
        ns_per_tick = 1e9 / (double)SDL_GetPerformanceFrequency();
    }
    return (uint64_t)(delta * ns_per_tick);
}

// ─────────────────────────────────────────────────────────────────────────────
// Shared frame buffer
//
// Written by the emulation thread (inside retro_video_refresh), consumed by
// the main/render thread each time it builds a new display frame.  The mutex
// keeps the handoff safe; contention is negligible because the render thread
// only locks long enough to memcpy ~92 KB (160×144 × 4 bytes).
// ─────────────────────────────────────────────────────────────────────────────

struct FrameBuffer {
    std::mutex           mutex;
    std::vector<uint8_t> pixels;
    int                  width  = 0;
    int                  height = 0;
    int                  pitch  = 0;
    bool                 ready  = false;
};

// ─────────────────────────────────────────────────────────────────────────────
// Pre‑computed display data for user cards
// ─────────────────────────────────────────────────────────────────────────────

struct UserEntry { std::string name; std::string last_seen; };

// ─────────────────────────────────────────────────────────────────────────────
// KioskContext — bundles all shared application state.  Previously ~25
// separate file‑scope globals; now one instance, optionally passed to helpers.
// The libretro callbacks (retro_*_*) still access this through file‑scope g_ctx
// because the API uses plain C function pointers with no user‑data slot.
// ─────────────────────────────────────────────────────────────────────────────

struct KioskContext {
    // Owned by main(), lifetime ≥ g_ctx
    LibretroCore*       core          = nullptr;
    SDLRenderer*        renderer      = nullptr;
    SDLAudio*           audio         = nullptr;
    AudioResampler*     resampler     = nullptr;
    SessionBackup*      backup        = nullptr;
    UserDatabase*       db            = nullptr;

    // Emulation thread synchronisation
    //   emu_mutex  — held for the entire duration of core.run().
    //                enter_state() acquires it after clearing emu_active, which
    //                guarantees no core.run() is in flight before backup/unload.
    //   emu_active — set true only while in STATE_EMULATOR.  The emulation
    //                thread checks this atomically and idles when false.
    //   app_running — cleared on quit; causes the emulation thread to return.
    std::mutex          emu_mutex;
    std::atomic<bool>   emu_active    {false};
    std::atomic<bool>   app_running   {true};

    // Shared frame buffer (emu thread → main thread)
    FrameBuffer         framebuf;

    // Input
    std::vector<SDL_GameController*> controllers;

    // Assets
    SDL_Texture*        attract_texture = nullptr;

    // SameBoy model ("Game Boy Color" forces CGB for LSDj)
    const char*         gb_model = "Game Boy Color";

    // Profiling
    ProfilingData       prof;
    bool                enable_profiling = false;
    volatile sig_atomic_t prof_dump = 0;

    Uint64              last_input_time = 0;
#ifdef ANBERNIC
    int                 led_state = -1;
#endif

    int                 frame_counter = 0;
    int                 ui_anim_frame = 0;

    int                 name_entry_index = 0;
    std::vector<std::string> name_entry_users;
    bool                osk_active = false;
    int                 osk_x = 0;
    int                 osk_y = 0;
    std::string         osk_buffer;
    std::vector<UserEntry> name_entry_display;

    std::string         current_user = "guest";
    std::time_t         session_start_time = 0;
    size_t              last_contribution  = 0;
    int                 thank_you_timer    = 0;
    int                 instructions_timer = 0;

    float               l1r1_hold_time  = 0.0f;
    Uint64              l1r1_start_tick = 0;
};

extern KioskContext g_ctx;

// ─────────────────────────────────────────────────────────────────────────────
// Constants
// ─────────────────────────────────────────────────────────────────────────────

// Audio‑driven pacing constants
//
// The emulation thread runs core.run() only when the SDL audio queue is below
// this watermark.  The DAC drains the queue at 48 000 Hz stereo int16
// (4 bytes per stereo sample‑pair).  One Game Boy frame produces:
//
//   48 000 / 59.7275 ≈ 804 sample‑pairs = 3 216 bytes
//
// We keep ~5 frames (~84 ms) buffered so the render thread's vsync stall
// (≤16.7 ms) never starves the DAC.  When the buffer is healthy the thread
// sleeps 1 ms and re‑checks — no busy‑spin.
// ─────────────────────────────────────────────────────────────────────────────

constexpr size_t BYTES_PER_GB_FRAME   = 3216;   // 48 kHz / 59.7275 Hz × 4 bytes/stereo-pair
constexpr size_t AUDIO_HIGH_WATERMARK = BYTES_PER_GB_FRAME * 5;   // ≈ 5 Game Boy frames buffered

// Timing constants (all in seconds unless noted)

constexpr double WATCHDOG_TIMEOUT      = 300.0;
constexpr double WATCHDOG_WARNING      = 270.0;
constexpr double NAME_ENTRY_TIMEOUT    = 60.0;
constexpr float  L1R1_HOLD_DURATION    = 1.5f;
constexpr int    THANK_YOU_FRAMES      = 600;
constexpr int    INSTRUCTIONS_FRAMES    = 300;

// Shared OSK keyboard layout (keep in sync with OSK_ROW_LENGTHS)
inline constexpr const char* OSK_KEYS[] = {
    "ABCDEFGHIJ",
    "KLMNOPQRST",
    "UVWXYZ0123",
    "456789.-_ "
};
inline constexpr int OSK_KEYS_ROWS = 4;
// Per-row column counts: 4 keyboard rows + 1 action row (Cancel/Del/Create)
inline constexpr int OSK_ROW_LENGTHS[] = {10, 10, 10, 10, 3};

// Grid layout  (fits on 640×480, 5 rows × 3 cols = 15 cards visible)
// ─────────────────────────────────────────────────────────────────────────────

constexpr int    GRID_COLS    = 3;
constexpr int    GRID_MARGIN  = 12;
constexpr int    GRID_GAP     = 8;
// CARD_W = (640 - 2×12 - 2×8) / 3 = 200
constexpr int    CARD_W       = (640 - 2*GRID_MARGIN - (GRID_COLS-1)*GRID_GAP) / GRID_COLS;
constexpr int    CARD_H       = 78;
constexpr int    GRID_START_Y = 34;
constexpr int    VISIBLE_ROWS = 5;     // 5×78 + 4×8 = 422 px
constexpr int    ANIM_FRAMES  = 18;   // ~0.3 s fade-in

// ─────────────────────────────────────────────────────────────────────────────
// Colour palette  (GitHub Dark)
// ─────────────────────────────────────────────────────────────────────────────

namespace UI {
    constexpr SDL_Color BG        = { 13,  17,  23, 255};
    constexpr SDL_Color CARD      = { 22,  27,  34, 255};
    constexpr SDL_Color CARD_SEL  = { 30,  42,  58, 255};
    constexpr SDL_Color CARD_NEW  = { 17,  24,  17, 255};
    constexpr SDL_Color BORDER    = { 48,  54,  61, 255};
    constexpr SDL_Color BDR_SEL   = { 63, 185,  80, 255};
    constexpr SDL_Color BDR_NEW   = { 38,  60,  38, 255};
    constexpr SDL_Color TEXT      = {201, 209, 217, 255};
    constexpr SDL_Color TEXT_SEC  = {110, 118, 125, 255};
    constexpr SDL_Color TEXT_DIM  = {140, 148, 155, 255};
    constexpr SDL_Color GREEN     = { 63, 185,  80, 255};
    constexpr SDL_Color GREEN_LT  = {166, 227, 161, 255};
    constexpr SDL_Color KEY_BG    = { 22,  27,  34, 255};
    constexpr SDL_Color KEY_SEL   = { 63, 185,  80, 255};
    constexpr SDL_Color ON_BRIGHT = {  8,  12,   8, 255};
    constexpr SDL_Color RED_DIM   = {140,  58,  58, 255};
    constexpr SDL_Color RED_SEL   = {210,  75,  75, 255};
    constexpr SDL_Color AMB_DIM   = {140, 108,  55, 255};
    constexpr SDL_Color AMB_SEL   = {215, 158,  55, 255};
}

// ─────────────────────────────────────────────────────────────────────────────
// Helpers
// ─────────────────────────────────────────────────────────────────────────────

inline SDL_Color hsv_to_sdl(float h, float s, float v) {
    float c = v * s;
    float x = c * (1.0f - fabsf(fmodf(h / 60.0f, 2.0f) - 1.0f));
    float m = v - c, r, g, b;
    if      (h <  60) { r=c; g=x; b=0; }
    else if (h < 120) { r=x; g=c; b=0; }
    else if (h < 180) { r=0; g=c; b=x; }
    else if (h < 240) { r=0; g=x; b=c; }
    else if (h < 300) { r=x; g=0; b=c; }
    else              { r=c; g=0; b=x; }
    return {(Uint8)((r+m)*255), (Uint8)((g+m)*255), (Uint8)((b+m)*255), 255};
}

inline SDL_Color get_avatar_color(const std::string& name) {
    static const SDL_Color p[] = {
        { 88, 166, 255, 255}, { 63, 185,  80, 255}, {247, 152,  36, 255},
        {235,  82,  82, 255}, {186,  78, 255, 255}, { 56, 189, 248, 255},
        {255, 118, 117, 255}, {241, 196,  15, 255},
    };
    int idx = 0;
    for (unsigned char c : name) idx = (idx * 31 + c) % 8;
    return p[idx];
}

inline std::string format_time_ago(std::time_t t) {
    if (!t) return "Never";
    double d = difftime(std::time(nullptr), t);
    if (d < 300)    return "Just now";
    if (d < 3600)   return std::to_string((int)(d/60))    + "m ago";
    if (d < 86400)  return std::to_string((int)(d/3600))  + "h ago";
    if (d < 172800) return "Yesterday";
    if (d < 604800) return std::to_string((int)(d/86400)) + "d ago";
    return           std::to_string((int)(d/604800))      + "w ago";
}

#ifdef ANBERNIC
void led_set(KioskContext& ctx, int state);
void set_cpu_governor(const char* governor);
#endif
