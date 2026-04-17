#include "KioskContext.h"
#include "Screens.h"
#include <SDL2/SDL.h>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <thread>
#include <mutex>
#include <atomic>
#include <csignal>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

// ─────────────────────────────────────────────────────────────────────────────
// Profiling helpers
// ─────────────────────────────────────────────────────────────────────────────

static void prof_print();

static inline uint64_t prof_clock(bool enabled) {
    return enabled ? SDL_GetPerformanceCounter() : 0;
}

// RAII profile timer 
struct ScopedProfile {
    bool                    enabled;
    uint64_t                t0;
    std::atomic<uint64_t>&  time_acc;
    std::atomic<uint64_t>&  count_acc;

    ScopedProfile(KioskContext& ctx,
                  std::atomic<uint64_t>& time, std::atomic<uint64_t>& count)
        : enabled(ctx.enable_profiling)
        , t0(prof_clock(enabled))
        , time_acc(time)
        , count_acc(count) {}

    ~ScopedProfile() {
        if (enabled) {
            time_acc.fetch_add(clock_to_ns(prof_clock(enabled) - t0),
                               std::memory_order_relaxed);
            count_acc.fetch_add(1, std::memory_order_relaxed);
        }
    }
};

// ─────────────────────────────────────────────────────────────────────────────
// Libretro callbacks
// ─────────────────────────────────────────────────────────────────────────────

static bool retro_environment(unsigned cmd, void* data) {
    switch (cmd) {
        case RETRO_ENVIRONMENT_GET_CAN_DUPE:
            *(bool*)data = true; return true;
        case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: {
            auto* f = static_cast<enum retro_pixel_format*>(data);
            return (*f == RETRO_PIXEL_FORMAT_XRGB8888);
        }
        case RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME:
            *(bool*)data = false; return true;
        case RETRO_ENVIRONMENT_GET_VARIABLE: {
            auto* var = static_cast<struct retro_variable*>(data);
            if (g_ctx.gb_model && strcmp(var->key, "sameboy_model") == 0) {
                var->value = g_ctx.gb_model;
                return true;
            }
            return false;
        }
        default: return false;
    }
}

static void retro_video_refresh(const void* data, unsigned w, unsigned h, size_t pitch) {
    if (!data) return;

    {
        ScopedProfile _mw(g_ctx, g_ctx.prof.mutex_wait_time_ns, g_ctx.prof.mutex_wait_count);
        g_ctx.framebuf.mutex.lock();
    }
    std::lock_guard<std::mutex> lock(g_ctx.framebuf.mutex, std::adopt_lock);

    {
        ScopedProfile _fc(g_ctx, g_ctx.prof.frame_copy_time_ns, g_ctx.prof.frame_copy_count);
        size_t sz = static_cast<size_t>(h) * pitch;
        g_ctx.framebuf.pixels.resize(sz);
        memcpy(g_ctx.framebuf.pixels.data(), data, sz);
        g_ctx.framebuf.width  = static_cast<int>(w);
        g_ctx.framebuf.height = static_cast<int>(h);
        g_ctx.framebuf.pitch  = static_cast<int>(pitch);
        g_ctx.framebuf.ready  = true;
    }
}

static size_t retro_audio_sample_batch(const int16_t* data, size_t frames) {
    if (g_ctx.resampler && g_ctx.audio && !g_ctx.audio->is_paused()) {
        auto out = [&]() {
            ScopedProfile _ar(g_ctx, g_ctx.prof.audio_resample_time_ns, g_ctx.prof.audio_resample_count);
            return g_ctx.resampler->process(data, frames);
        }();

        {
            ScopedProfile _aq(g_ctx, g_ctx.prof.audio_queue_time_ns, g_ctx.prof.audio_queue_count);
            g_ctx.audio->queue_samples(out.data(), out.size() / 2);
        }
    }
    return frames;
}

static void retro_input_poll(void) { /* SDL_GameControllerUpdate is called by SDL_PollEvent */ }

static int16_t retro_input_state(unsigned port, unsigned device, unsigned index, unsigned id) {
    if (port || device != RETRO_DEVICE_JOYPAD || index) return 0;
    if (g_ctx.controllers.empty()) return 0;
    SDL_GameController* c = g_ctx.controllers[0];
    switch (id) {
        case RETRO_DEVICE_ID_JOYPAD_A:      return SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_A);
        case RETRO_DEVICE_ID_JOYPAD_B:      return SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_B);
        case RETRO_DEVICE_ID_JOYPAD_START:  return SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_START);
        case RETRO_DEVICE_ID_JOYPAD_SELECT: return SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_BACK);
        case RETRO_DEVICE_ID_JOYPAD_UP:     return SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_UP);
        case RETRO_DEVICE_ID_JOYPAD_DOWN:   return SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
        case RETRO_DEVICE_ID_JOYPAD_LEFT:   return SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_LEFT);
        case RETRO_DEVICE_ID_JOYPAD_RIGHT:  return SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
        default: return 0;
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Emulation thread
//
// This is the only place core.run() is ever called.  It runs as fast as the
// audio clock demands: once the SDL audio queue drops below AUDIO_HIGH_WATERMARK
// the core runs another frame (producing ~804 sample-pairs + one video frame).
// When the queue is healthy the thread backs off with a 1 ms sleep — no
// busy-spinning.
//
// Thread safety contract:
//   • g_ctx.emu_mutex must be held during core.run() so that enter_state() can
//     safely wait for any in-flight frame before touching the core or doing I/O.
//   • g_ctx.emu_active is checked *before* and *after* acquiring the lock so a
//     state transition that clears the flag while we were sleeping takes effect
//     without running an unwanted extra frame.
// ─────────────────────────────────────────────────────────────────────────────

static void emulation_thread_func(LibretroCore* core) {
    while (g_ctx.app_running.load(std::memory_order_relaxed)) {

        if (!g_ctx.emu_active.load(std::memory_order_acquire)) {
            SDL_Delay(5);
            continue;
        }

        // Audio-driven gate: only run the core when the DAC needs more data.
        if (g_ctx.audio->get_buffered_bytes() >= AUDIO_HIGH_WATERMARK) {
            SDL_Delay(1);   // queue is healthy — yield for 1 ms and re-check
            continue;
        }

        // Run one Game Boy frame.  This calls retro_video_refresh (writes to
        // g_ctx.framebuf) and retro_audio_sample_batch (enqueues resampled audio).
        {
            std::lock_guard<std::mutex> lock(g_ctx.emu_mutex);
            // Re-check after acquiring the lock: a state transition may have
            // cleared g_ctx.emu_active while we were waiting for the mutex.
            if (g_ctx.emu_active.load(std::memory_order_acquire)) {
                ScopedProfile _p(g_ctx, g_ctx.prof.emu_run_time_ns, g_ctx.prof.emu_run_count);
                core->run();
            }
        }
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// State machine
// ─────────────────────────────────────────────────────────────────────────────

void enter_state(AppState& cur, AppState next, KioskContext& ctx)
{
    if (cur == STATE_EMULATOR) {
        // 1. Tell the emulation thread to stop running frames.
        ctx.emu_active.store(false, std::memory_order_release);

        // 2. Acquire the mutex — this blocks until any in-flight core.run()
        //    returns, guaranteeing the core is idle before we touch it.
        {
            std::lock_guard<std::mutex> lock(ctx.emu_mutex);

            size_t sram_sz = ctx.core->get_memory_size(RETRO_MEMORY_SAVE_RAM);
            void*  sram_p  = ctx.core->get_memory_data(RETRO_MEMORY_SAVE_RAM);
            std::vector<uint8_t> snap;
            if (sram_p && sram_sz) { snap.resize(sram_sz); memcpy(snap.data(), sram_p, sram_sz); }

            // Must diff against the *old* primary save before backup_session
            // overwrites it with the new SRAM.  Reordering would always give 0.
            size_t contrib      = ctx.backup->calculate_contribution(snap);
            ctx.last_contribution   = contrib;
            std::string bk_path = ctx.backup->generate_timestamp_filename(ctx.current_user);
            ctx.backup->backup_session(snap, *ctx.core, bk_path);

            UserDatabase::Session s;
            s.username           = ctx.current_user;
            s.start_time         = ctx.session_start_time;
            s.end_time           = std::time(nullptr);
            s.backup_path        = bk_path;
            s.contribution_bytes = contrib;
            ctx.db->log_session(s);
        }

        // 3. Silence the DAC only after the backup is done.
        ctx.audio->pause();
    }

    cur           = next;
    ctx.ui_anim_frame = 0;  // trigger fade-in

    switch (next) {
        case STATE_ATTRACT:
#ifdef ANBERNIC
            set_cpu_governor("powersave");
            led_set(ctx, 1);
#endif
            SDL_SetRenderDrawColor(ctx.renderer->get_renderer(), 0, 0, 0, 255);
            SDL_RenderClear(ctx.renderer->get_renderer());
            SDL_RenderPresent(ctx.renderer->get_renderer());
            break;

        case STATE_THANK_YOU:
#ifdef ANBERNIC
            set_cpu_governor("powersave");
            led_set(ctx, 0);
#endif
            ctx.thank_you_timer = THANK_YOU_FRAMES;
            SDL_SetRenderDrawColor(ctx.renderer->get_renderer(), UI::BG.r, UI::BG.g, UI::BG.b, 255);
            SDL_RenderClear(ctx.renderer->get_renderer());
            SDL_RenderPresent(ctx.renderer->get_renderer());
            break;

        case STATE_NAME_ENTRY:
#ifdef ANBERNIC
            set_cpu_governor("performance");
            led_set(ctx, 0);
#endif
            ctx.name_entry_users = ctx.db->get_users_sorted_by_recent();
            ctx.name_entry_index = 0;
            ctx.osk_active = false; ctx.osk_buffer.clear(); ctx.osk_x = 0; ctx.osk_y = 0;

            ctx.name_entry_display.clear();
            for (const auto& u : ctx.name_entry_users) {
                UserEntry e;
                e.name      = u;
                e.last_seen = format_time_ago(ctx.db->get_user_last_login(u));
                ctx.name_entry_display.push_back(e);
            }
            if (ctx.name_entry_users.empty()) ctx.osk_active = true;

            SDL_SetRenderDrawColor(ctx.renderer->get_renderer(), UI::BG.r, UI::BG.g, UI::BG.b, 255);
            SDL_RenderClear(ctx.renderer->get_renderer());
            SDL_RenderPresent(ctx.renderer->get_renderer());
            break;

        case STATE_INSTRUCTIONS:
#ifdef ANBERNIC
            set_cpu_governor("performance");
            led_set(ctx, 0);
#endif
            ctx.instructions_timer = INSTRUCTIONS_FRAMES;
            SDL_SetRenderDrawColor(ctx.renderer->get_renderer(), UI::BG.r, UI::BG.g, UI::BG.b, 255);
            SDL_RenderClear(ctx.renderer->get_renderer());
            SDL_RenderPresent(ctx.renderer->get_renderer());
            break;

        case STATE_EMULATOR:
#ifdef ANBERNIC
            set_cpu_governor("performance");
            led_set(ctx, 0);
#endif
            ctx.db->update_user_login(ctx.current_user);
            ctx.session_start_time = std::time(nullptr);
            ctx.backup->load_session(*ctx.core);
            ctx.last_input_time   = SDL_GetPerformanceCounter();
            ctx.l1r1_start_tick   = 0;
            ctx.l1r1_hold_time    = 0.0f;
            ctx.audio->resume();
            ctx.emu_active.store(true, std::memory_order_release);
            break;
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Profiling
// ─────────────────────────────────────────────────────────────────────────────

static void signal_handler(int sig) {
    (void)sig;
    g_ctx.prof_dump = 1;
}

static void prof_print() {
    uint64_t rc = g_ctx.prof.emu_run_count.load();
    uint64_t ac = g_ctx.prof.audio_resample_count.load();
    uint64_t fc = g_ctx.prof.frame_copy_count.load();
    uint64_t mc = g_ctx.prof.mutex_wait_count.load();
    uint64_t qc = g_ctx.prof.audio_queue_count.load();

    fprintf(stderr, "\n=== PROFILING REPORT (all times in ms) ===\n");
    fprintf(stderr, "Emulation runs:        %lu\n", rc);
    fprintf(stderr, "Avg emu run time:     %.3f ms\n",
            rc ? (double)g_ctx.prof.emu_run_time_ns.load() / 1e6 / rc : 0.0);
    fprintf(stderr, "Avg audio resample:   %.3f ms\n",
            ac ? (double)g_ctx.prof.audio_resample_time_ns.load() / 1e6 / ac : 0.0);
    fprintf(stderr, "Avg frame copy:       %.3f ms\n",
            fc ? (double)g_ctx.prof.frame_copy_time_ns.load() / 1e6 / fc : 0.0);
    fprintf(stderr, "Avg mutex wait:      %.3f ms\n",
            mc ? (double)g_ctx.prof.mutex_wait_time_ns.load() / 1e6 / mc : 0.0);
    fprintf(stderr, "Avg audio queue:     %.3f ms\n",
            qc ? (double)g_ctx.prof.audio_queue_time_ns.load() / 1e6 / qc : 0.0);
    uint64_t total = g_ctx.prof.emu_run_time_ns.load() + g_ctx.prof.audio_resample_time_ns.load()
                  + g_ctx.prof.frame_copy_time_ns.load() + g_ctx.prof.mutex_wait_time_ns.load()
                  + g_ctx.prof.audio_queue_time_ns.load();
    fprintf(stderr, "Total profiled time:  %.3f ms\n", (double)total / 1e6);
    fprintf(stderr, "==========================================\n\n");
}

// ─────────────────────────────────────────────────────────────────────────────
// Entry point
// ─────────────────────────────────────────────────────────────────────────────

int main(int argc, char* argv[]) {
    bool skip_ui = false;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--emulator") == 0 || strcmp(argv[i], "-e") == 0) {
            skip_ui = true;
        } else if (strcmp(argv[i], "--profile") == 0 || strcmp(argv[i], "-p") == 0) {
            g_ctx.enable_profiling = true;
        }
    }

    if (g_ctx.enable_profiling) {
        signal(SIGTERM, signal_handler);
    }

    LibretroCore  core;
    SDLRenderer   renderer;
    SDLAudio      audio;
    SessionBackup backup;
    UserDatabase  db;
    AppState current_state = STATE_ATTRACT;

    g_ctx.core     = &core;
    g_ctx.renderer = &renderer;
    g_ctx.audio    = &audio;
    g_ctx.backup   = &backup;
    g_ctx.db       = &db;

    if (!renderer.init(640, 480, 160, 144)) {
        fprintf(stderr, "Failed to initialise renderer\n"); return 1;
    }

    renderer.load_font      ("./assets/font.ttf", 24);
    renderer.load_font_large("./assets/font.ttf", 40);
    renderer.load_font_small("./assets/font.ttf", 15);

    g_ctx.attract_texture = renderer.load_image("./assets/attract.png");

    if (!core.load("./sameboy_libretro.so")) {
        fprintf(stderr, "Failed to load SameBoy core\n");
        SDL_DestroyTexture(g_ctx.attract_texture);
        return 1;
    }

    core.set_environment       (retro_environment);
    core.set_video_refresh     (retro_video_refresh);
    core.set_audio_sample_batch(retro_audio_sample_batch);
    core.set_input_poll        (retro_input_poll);
    core.set_input_state       (retro_input_state);
    core.init();

    if (!core.load_game("./assets/lsdj.gb")) {
        fprintf(stderr, "Failed to load LSDj ROM\n");
        SDL_DestroyTexture(g_ctx.attract_texture);
        return 1;
    }

    // libretro core outputs at 384 kHz (hardcoded in libretro.c AUDIO_FREQUENCY)
    AudioResampler resampler(384000.0, 48000.0);
    g_ctx.resampler = &resampler;

    if (!audio.init(48000)) {
        fprintf(stderr, "Failed to initialise audio\n");
        SDL_DestroyTexture(g_ctx.attract_texture);
        return 1;
    }

    // ── Start the emulation thread ────────────────────────────────────────────
    // The thread idles (5 ms sleeps) until g_ctx.emu_active is set true by
    // enter_state(STATE_EMULATOR).  It never touches SDL renderer state.
    std::thread emu_thread(emulation_thread_func, &core);

    if (skip_ui) {
        g_ctx.current_user = "guest";
        enter_state(current_state, STATE_EMULATOR, g_ctx);
    } else {
        enter_state(current_state, STATE_ATTRACT, g_ctx);
    }

    bool running = true;

    while (running) {

        // ── Event processing ────────────────────────────────────────────────
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) {
                if (current_state == STATE_EMULATOR)
                    enter_state(current_state, STATE_THANK_YOU, g_ctx);
                running = false;

            } else if (event.type == SDL_CONTROLLERDEVICEADDED) {
                SDL_GameController* ctrl = SDL_GameControllerOpen(event.cdevice.which);
                if (ctrl) g_ctx.controllers.push_back(ctrl);

            } else if (event.type == SDL_CONTROLLERDEVICEREMOVED) {
                for (auto it = g_ctx.controllers.begin(); it != g_ctx.controllers.end(); ++it) {
                    if (SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(*it)) == event.cdevice.which) {
                        SDL_GameControllerClose(*it); g_ctx.controllers.erase(it); break;
                    }
                }

            } else if (event.type == SDL_CONTROLLERBUTTONDOWN) {
                g_ctx.last_input_time = SDL_GetPerformanceCounter();

                if (current_state == STATE_ATTRACT) {
                    enter_state(current_state, STATE_NAME_ENTRY, g_ctx);

                } else if (current_state == STATE_THANK_YOU) {
                    enter_state(current_state, STATE_ATTRACT, g_ctx);

                } else if (current_state == STATE_INSTRUCTIONS) {
                    enter_state(current_state, STATE_EMULATOR, g_ctx);

                } else if ((current_state == STATE_NAME_ENTRY) && !g_ctx.controllers.empty() &&
                           SDL_GameControllerGetButton(g_ctx.controllers[0], SDL_CONTROLLER_BUTTON_LEFTSHOULDER) &&
                           SDL_GameControllerGetButton(g_ctx.controllers[0], SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) {
                    enter_state(current_state, STATE_ATTRACT, g_ctx);

                } else if (current_state == STATE_NAME_ENTRY && !g_ctx.osk_active) {
                    const int total = (int)g_ctx.name_entry_display.size() + 1;

                    if      (event.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_UP) {
                        if (g_ctx.name_entry_index >= GRID_COLS) g_ctx.name_entry_index -= GRID_COLS;
                    } else if (event.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_DOWN) {
                        if (g_ctx.name_entry_index + GRID_COLS < total) g_ctx.name_entry_index += GRID_COLS;
                    } else if (event.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_LEFT) {
                        if (g_ctx.name_entry_index % GRID_COLS != 0) g_ctx.name_entry_index--;
                    } else if (event.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) {
                        if (g_ctx.name_entry_index % GRID_COLS != GRID_COLS-1 && g_ctx.name_entry_index < total-1)
                            g_ctx.name_entry_index++;
                    } else if (event.cbutton.button == SDL_CONTROLLER_BUTTON_A) {
                        if (g_ctx.name_entry_index < (int)g_ctx.name_entry_display.size()) {
                            g_ctx.current_user = g_ctx.name_entry_display[g_ctx.name_entry_index].name;
                            enter_state(current_state, STATE_INSTRUCTIONS, g_ctx);
                        } else {
                            g_ctx.osk_active = true; g_ctx.osk_buffer.clear(); g_ctx.osk_x = 0; g_ctx.osk_y = 0;
                        }
                    } else if (event.cbutton.button == SDL_CONTROLLER_BUTTON_START) {
                        g_ctx.osk_active = true; g_ctx.osk_buffer.clear(); g_ctx.osk_x = 0; g_ctx.osk_y = 0;
                    }

                } else if (current_state == STATE_NAME_ENTRY && g_ctx.osk_active) {
                    if      (event.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_UP)    { if (g_ctx.osk_y > 0) g_ctx.osk_y--; }
                    else if (event.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_DOWN)  { if (g_ctx.osk_y < OSK_KEYS_ROWS) g_ctx.osk_y++; }
                    else if (event.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_LEFT)  { if (g_ctx.osk_x > 0) g_ctx.osk_x--; }
                    else if (event.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) { if (g_ctx.osk_x < OSK_ROW_LENGTHS[g_ctx.osk_y]-1) g_ctx.osk_x++; }
                    else if (event.cbutton.button == SDL_CONTROLLER_BUTTON_A) {
                        if (g_ctx.osk_y == OSK_KEYS_ROWS) {
                            if      (g_ctx.osk_x == 0) { g_ctx.osk_active = false; }
                            else if (g_ctx.osk_x == 1) { if (!g_ctx.osk_buffer.empty()) g_ctx.osk_buffer.pop_back(); }
                            else if (g_ctx.osk_x == 2 && !g_ctx.osk_buffer.empty()) {
                                db.add_user(g_ctx.osk_buffer);
                                g_ctx.current_user = g_ctx.osk_buffer;
                                enter_state(current_state, STATE_INSTRUCTIONS, g_ctx);
                            }
                        } else {
                            if (g_ctx.osk_buffer.size() < 20)
                                g_ctx.osk_buffer += OSK_KEYS[g_ctx.osk_y][g_ctx.osk_x];
                        }
                    } else if (event.cbutton.button == SDL_CONTROLLER_BUTTON_B) {
                        if (!g_ctx.osk_buffer.empty()) g_ctx.osk_buffer.pop_back();
                    }

                    if (g_ctx.osk_x >= OSK_ROW_LENGTHS[g_ctx.osk_y]) g_ctx.osk_x = OSK_ROW_LENGTHS[g_ctx.osk_y] - 1;
                }
            }
        }

        if (g_ctx.prof_dump) {
            running = false;
        }

        // ── Per-frame render logic ───────────────────────────────────────────

        if (current_state == STATE_EMULATOR) {

            // ── Watchdog ─────────────────────────────────────────────────────
            double since = (SDL_GetPerformanceCounter() - g_ctx.last_input_time)
                           / (double)SDL_GetPerformanceFrequency();
            if (since > WATCHDOG_TIMEOUT) {
                enter_state(current_state, STATE_THANK_YOU, g_ctx);
                continue;
            }

            // ── L1+R1 hold-to-quit (wall-clock, independent of render rate) ─
            if (!g_ctx.controllers.empty()) {
                SDL_GameController* ctrl = g_ctx.controllers[0];
                bool l1 = SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
                bool r1 = SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);

                if (l1 && r1) {
                    if (g_ctx.l1r1_start_tick == 0)
                        g_ctx.l1r1_start_tick = SDL_GetPerformanceCounter();
                    g_ctx.l1r1_hold_time = float(
                        (SDL_GetPerformanceCounter() - g_ctx.l1r1_start_tick)
                        / double(SDL_GetPerformanceFrequency()));

                    if (g_ctx.l1r1_hold_time >= L1R1_HOLD_DURATION) {
                        enter_state(current_state, STATE_THANK_YOU, g_ctx);
                        g_ctx.l1r1_start_tick = 0;
                        g_ctx.l1r1_hold_time  = 0.0f;
                        continue;
                    }
                } else {
                    g_ctx.l1r1_start_tick = 0;
                    g_ctx.l1r1_hold_time  = 0.0f;
                }
            }

            // ── Consume latest frame from emulation thread ────────────────────
            // Upload new pixel data to the GPU texture if the emu thread has
            // produced one since our last render.  The lock is held only for the
            // memcpy inside update_frame, keeping contention minimal.
            {
                std::lock_guard<std::mutex> lock(g_ctx.framebuf.mutex);
                if (g_ctx.framebuf.ready) {
                    renderer.update_frame(g_ctx.framebuf.pixels.data(),
                                          g_ctx.framebuf.width,
                                          g_ctx.framebuf.height,
                                          g_ctx.framebuf.pitch);
                    g_ctx.framebuf.ready = false;
                }
            }

            // ── Composite and present ─────────────────────────────────────────
            // render_frame() blits the emulator texture to the back buffer.
            // All UI overlays are drawn on top before present().
            // present() → SDL_RenderPresent → blocks until vsync.
            // The emulation thread fills the audio queue during that stall.
            renderer.render_frame();

            // L1+R1 hold progress bar
            if (g_ctx.l1r1_hold_time > 0.0f) {
                const int W = renderer.get_window_width();
                const int H = renderer.get_window_height();
                int box_x = 20, box_y = static_cast<int>(H * 0.75f);
                int box_w = W - 40, box_h = 80;
                renderer.fill_rect(box_x, box_y, box_w, box_h, {34, 34, 34, 230});
                float progress = g_ctx.l1r1_hold_time / L1R1_HOLD_DURATION;
                int fill_w = static_cast<int>(box_w * progress);
                float hue = fmodf(static_cast<float>(g_ctx.frame_counter) * 3.0f, 360.0f);
                renderer.fill_rect(box_x, box_y, fill_w, box_h, hsv_to_sdl(hue, 0.85f, 0.95f));
                renderer.draw_text_large("hold to save and quit", W/2, box_y + 16, {255,255,255,255}, true);
            }

            // Watchdog warning bar (last 30 s)
            if (since >= WATCHDOG_WARNING) {
#ifdef ANBERNIC
                led_set(g_ctx, 2);
#endif
                const int W = renderer.get_window_width();
                const int H = renderer.get_window_height();
                int box_x = 20, box_y = static_cast<int>(H * 0.75f);
                int box_w = W - 40, box_h = 80;
                renderer.fill_rect(box_x, box_y, box_w, box_h, {34, 34, 34, 230});
                float progress = (float)((since - WATCHDOG_WARNING) / (WATCHDOG_TIMEOUT - WATCHDOG_WARNING));
                if (progress > 1.0f) progress = 1.0f;
                bool flash_on = (g_ctx.frame_counter % 16) < 8;
                renderer.fill_rect(box_x, box_y,
                                   static_cast<int>(box_w * progress), box_h,
                                   flash_on ? UI::RED_SEL : UI::RED_DIM);
                int secs_left = std::max(1, (int)(WATCHDOG_TIMEOUT - since));
                renderer.draw_text_large("session ending in " + std::to_string(secs_left) + "s",
                                         W/2, box_y + 16, {255,255,255,255}, true);
            } else {
#ifdef ANBERNIC
                led_set(g_ctx, 0);
#endif
            }

        } else if (current_state == STATE_ATTRACT) {
            render_attract(renderer);
            SDL_Delay(17);  // halve to ~30 fps (vsync was ~16ms, +17ms = ~33ms)

        } else if (current_state == STATE_THANK_YOU) {
            render_thank_you(renderer);
            g_ctx.thank_you_timer--;
            if (g_ctx.thank_you_timer <= 0)
                enter_state(current_state, STATE_ATTRACT, g_ctx);

        } else if (current_state == STATE_INSTRUCTIONS) {
            render_instructions(renderer);
            g_ctx.instructions_timer--;
            if (g_ctx.instructions_timer <= 0)
                enter_state(current_state, STATE_EMULATOR, g_ctx);

        } else if (current_state == STATE_NAME_ENTRY) {
            double since = (SDL_GetPerformanceCounter() - g_ctx.last_input_time)
                           / (double)SDL_GetPerformanceFrequency();
            if (since > NAME_ENTRY_TIMEOUT)
                enter_state(current_state, STATE_ATTRACT, g_ctx);
            else if (!g_ctx.osk_active) render_user_list(renderer);
            else                  render_osk(renderer);
        }

        renderer.present();

        // ── Heartbeat to kioskwatch (every ~10 s from main thread) ────────────
        {
            static Uint64 last_hb = 0;
            Uint64 now = SDL_GetPerformanceCounter();
            double elapsed = (now - last_hb) / (double)SDL_GetPerformanceFrequency();
            if (last_hb == 0 || elapsed >= 10.0) {
                last_hb = now;
                int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0);
                if (fd >= 0) {
                    struct sockaddr_un addr;
                    std::memset(&addr, 0, sizeof(addr));
                    addr.sun_family = AF_UNIX;
                    strncpy(addr.sun_path, "/tmp/lsdj-kiosk-heartbeat.sock", sizeof(addr.sun_path) - 1);
                    int ret = connect(fd, (struct sockaddr*)&addr, sizeof(addr));
                    if (ret == 0) {
                        char c = 0x01;
                        auto written = write(fd, &c, 1);
                        (void)written;
                    }
                    close(fd);
                }
            }
        }

        g_ctx.frame_counter++;
        // No SDL_Delay needed: SDL_RenderPresent blocks on vsync in every state,
        // providing natural frame pacing for both emulator and UI screens.
    }

    // ── Shutdown ──────────────────────────────────────────────────────────────
    // Signal the emulation thread and wait for it to exit cleanly before we
    // destroy the core and SDL subsystems it may still be using.
    g_ctx.emu_active .store(false, std::memory_order_release);
    g_ctx.app_running.store(false);
    emu_thread.join();

    if (g_ctx.enable_profiling) {
        prof_print();
    }

    for (auto c : g_ctx.controllers) SDL_GameControllerClose(c);
    if (g_ctx.attract_texture) SDL_DestroyTexture(g_ctx.attract_texture);
    return 0;
}