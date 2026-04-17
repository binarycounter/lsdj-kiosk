#include "LibretroCore.h"
#include <cstdio>
#include <cstring>
#include <vector>

LibretroCore::LibretroCore() : handle(nullptr) {
    memset(&system_info, 0, sizeof(system_info));
    memset(&av_info, 0, sizeof(av_info));
}

LibretroCore::~LibretroCore() {
    unload();
}

bool LibretroCore::load(const std::string& core_path) {
    handle = dlopen(core_path.c_str(), RTLD_NOW);
    if (!handle) {
        fprintf(stderr, "Failed to load core: %s\n", dlerror());
        return false;
    }

#define RESOLVE_SYM(sym) \
    sym = reinterpret_cast<sym##_t>(dlsym(handle, #sym)); \
    if (!sym) { \
        fprintf(stderr, "Failed to resolve symbol: %s: %s\n", #sym, dlerror()); \
        dlclose(handle); \
        handle = nullptr; \
        return false; \
    }

    // First resolve all retro_set_* functions
    RESOLVE_SYM(retro_set_environment);
    RESOLVE_SYM(retro_set_video_refresh);
    RESOLVE_SYM(retro_set_audio_sample_batch);
    RESOLVE_SYM(retro_set_input_poll);
    RESOLVE_SYM(retro_set_input_state);
    
    // Then resolve other core functions
    RESOLVE_SYM(retro_init);
    RESOLVE_SYM(retro_deinit);
    RESOLVE_SYM(retro_reset);
    RESOLVE_SYM(retro_run);
    RESOLVE_SYM(retro_load_game);
    RESOLVE_SYM(retro_unload_game);
    RESOLVE_SYM(retro_get_system_info);
    RESOLVE_SYM(retro_get_system_av_info);
    RESOLVE_SYM(retro_get_memory_size);
    RESOLVE_SYM(retro_get_memory_data);
    RESOLVE_SYM(retro_serialize_size);
    RESOLVE_SYM(retro_serialize);
    RESOLVE_SYM(retro_unserialize);

#undef RESOLVE_SYM

    retro_get_system_info(&system_info);

    return true;
}

void LibretroCore::init() {
    retro_init();
}

bool LibretroCore::load_game(const std::string& rom_path) {
    FILE* f = fopen(rom_path.c_str(), "rb");
    if (!f) {
        fprintf(stderr, "Failed to open ROM: %s\n", rom_path.c_str());
        return false;
    }

    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);

    std::vector<uint8_t> data(size);
    auto read_bytes = fread(data.data(), 1, size, f);
    (void)read_bytes;
    fclose(f);

    retro_game_info game_info = {};
    game_info.path = rom_path.c_str();
    game_info.data = data.data();
    game_info.size = size;
    game_info.meta = nullptr;

    bool result = retro_load_game(&game_info);

    if (result) {
        retro_get_system_av_info(&av_info);
    }

    return result;
}

void LibretroCore::run() {
    if (retro_run) {
        retro_run();
    }
}

void LibretroCore::reset() {
    if (retro_reset) {
        retro_reset();
    }
}

void LibretroCore::unload() {
    if (retro_unload_game) {
        retro_unload_game();
    }
    if (retro_deinit) {
        retro_deinit();
    }
    if (handle) {
        dlclose(handle);
        handle = nullptr;
    }
}

void LibretroCore::set_environment(retro_environment_t cb) {
    retro_set_environment(cb);
}

void LibretroCore::set_video_refresh(retro_video_refresh_t cb) {
    retro_set_video_refresh(cb);
}

void LibretroCore::set_audio_sample_batch(retro_audio_sample_batch_t cb) {
    retro_set_audio_sample_batch(cb);
}

void LibretroCore::set_input_poll(retro_input_poll_t cb) {
    retro_set_input_poll(cb);
}

void LibretroCore::set_input_state(retro_input_state_t cb) {
    retro_set_input_state(cb);
}

size_t LibretroCore::get_memory_size(unsigned id) {
    if (retro_get_memory_size) {
        return retro_get_memory_size(id);
    }
    return 0;
}

void* LibretroCore::get_memory_data(unsigned id) {
    if (retro_get_memory_data) {
        return retro_get_memory_data(id);
    }
    return nullptr;
}

size_t LibretroCore::serialize_size() {
    if (retro_serialize_size) {
        return retro_serialize_size();
    }
    return 0;
}

bool LibretroCore::serialize(void* data, size_t size) {
    if (retro_serialize) {
        return retro_serialize(data, size);
    }
    return false;
}

bool LibretroCore::unserialize(const void* data, size_t size) {
    if (retro_unserialize) {
        return retro_unserialize(data, size);
    }
    return false;
}