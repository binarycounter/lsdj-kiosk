#include "SDLAudio.h"
#include <cstdio>

SDLAudio::SDLAudio() : device_id(0) {}

SDLAudio::~SDLAudio() {
    destroy();
}

bool SDLAudio::init(int sample_rate) {
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) < 0) {
        fprintf(stderr, "SDL audio init failed: %s\n", SDL_GetError());
        return false;
    }
    SDL_AudioSpec desired = {};
    desired.freq = sample_rate;
    desired.format = AUDIO_S16SYS;
    desired.channels = 2;
    desired.samples = 1024;
    desired.callback = nullptr;

    SDL_AudioSpec obtained;
    device_id = SDL_OpenAudioDevice(nullptr, 0, &desired, &obtained, 0);

    if (device_id == 0) {
        fprintf(stderr, "Audio device open failed: %s\n", SDL_GetError());
        return false;
    }

    SDL_PauseAudioDevice(device_id, 0);
    return true;
}

void SDLAudio::destroy() {
    if (device_id != 0) {
        SDL_CloseAudioDevice(device_id);
        device_id = 0;
    }
}

size_t SDLAudio::get_buffered_bytes() const {
    if (device_id != 0) {
        return SDL_GetQueuedAudioSize(device_id);
    }
    return 0;
}

void SDLAudio::clear_queue() {
    if (device_id != 0) {
        SDL_ClearQueuedAudio(device_id);
    }
}

void SDLAudio::queue_samples(const int16_t* samples, size_t count) {
    if (device_id != 0) {
        if (SDL_QueueAudio(device_id, samples, count * sizeof(int16_t) * 2) < 0) {
            fprintf(stderr, "SDL_QueueAudio failed: %s\n", SDL_GetError());
        }
    }
}

void SDLAudio::pause() {
    if (device_id != 0) {
        SDL_PauseAudioDevice(device_id, 1);
        clear_queue();
    }
}

void SDLAudio::resume() {
    if (device_id != 0) {
        SDL_PauseAudioDevice(device_id, 0);
    }
}

bool SDLAudio::is_paused() const {
    return (device_id != 0) && SDL_GetAudioDeviceStatus(device_id) == SDL_AUDIO_PAUSED;
}