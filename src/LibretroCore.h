#pragma once

#include <string>
#include <dlfcn.h>
#include "libretro.h"

#ifdef __cplusplus
extern "C" {
#endif

// Libretro function pointer typedefs
typedef void (*retro_init_t)(void);
typedef void (*retro_deinit_t)(void);
typedef void (*retro_reset_t)(void);
typedef void (*retro_run_t)(void);
typedef bool (*retro_load_game_t)(const struct retro_game_info*);
typedef void (*retro_unload_game_t)(void);
typedef void (*retro_get_system_info_t)(struct retro_system_info*);
typedef void (*retro_get_system_av_info_t)(struct retro_system_av_info*);
typedef void (*retro_set_environment_t)(retro_environment_t);
typedef void (*retro_set_video_refresh_t)(retro_video_refresh_t);
typedef void (*retro_set_audio_sample_batch_t)(retro_audio_sample_batch_t);
typedef void (*retro_set_input_poll_t)(retro_input_poll_t);
typedef void (*retro_set_input_state_t)(retro_input_state_t);
typedef size_t (*retro_get_memory_size_t)(unsigned);
typedef void* (*retro_get_memory_data_t)(unsigned);
typedef size_t (*retro_serialize_size_t)(void);
typedef bool (*retro_serialize_t)(void*, size_t);
typedef bool (*retro_unserialize_t)(const void*, size_t);

#ifdef __cplusplus
}
#endif

class LibretroCore {
public:
    LibretroCore();
    ~LibretroCore();

    bool load(const std::string& core_path);
    void init();
    bool load_game(const std::string& rom_path);
    void run();
    void reset();
    void unload();

    // Libretro callback setters
    void set_environment(retro_environment_t cb);
    void set_video_refresh(retro_video_refresh_t cb);
    void set_audio_sample_batch(retro_audio_sample_batch_t cb);
    void set_input_poll(retro_input_poll_t cb);
    void set_input_state(retro_input_state_t cb);

    // Core information
    unsigned get_av_info_width() const { return av_info.geometry.base_width; }
    unsigned get_av_info_height() const { return av_info.geometry.base_height; }
    double get_av_info_fps() const { return av_info.timing.fps; }
    double get_av_info_sample_rate() const { return av_info.timing.sample_rate; }

    // Memory access
    size_t get_memory_size(unsigned id);
    void* get_memory_data(unsigned id);

    // Serialization
    size_t serialize_size();
    bool serialize(void* data, size_t size);
    bool unserialize(const void* data, size_t size);

private:
    void* handle;
    retro_system_info system_info;
    retro_system_av_info av_info;

    // Libretro function pointers
    retro_init_t retro_init;
    retro_deinit_t retro_deinit;
    retro_reset_t retro_reset;
    retro_run_t retro_run;
    retro_load_game_t retro_load_game;
    retro_unload_game_t retro_unload_game;
    retro_get_system_info_t retro_get_system_info;
    retro_get_system_av_info_t retro_get_system_av_info;
    retro_set_environment_t retro_set_environment;
    retro_set_video_refresh_t retro_set_video_refresh;
    retro_set_audio_sample_batch_t retro_set_audio_sample_batch;
    retro_set_input_poll_t retro_set_input_poll;
    retro_set_input_state_t retro_set_input_state;
    retro_get_memory_size_t retro_get_memory_size;
    retro_get_memory_data_t retro_get_memory_data;
    retro_serialize_size_t retro_serialize_size;
    retro_serialize_t retro_serialize;
    retro_unserialize_t retro_unserialize;
};