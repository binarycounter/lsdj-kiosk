#pragma once

#include <SDL2/SDL.h>
#include <cstdint>

class SDLAudio {
public:
    SDLAudio();
    ~SDLAudio();

    bool init(int sample_rate);
    void destroy();

    void queue_samples(const int16_t* samples, size_t count);
    size_t get_buffered_bytes() const;
    void clear_queue();
    
    void pause();
    void resume();
    bool is_paused() const;

private:
    SDL_AudioDeviceID device_id;
};