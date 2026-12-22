#include "sound.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <thread>

#include <SDL.h>

namespace ra {

std::vector<int16_t> unlock_samples()
{
    static constexpr struct { double pitch, seconds; } notes[] = { { 659.25, 0.13 }, { 987.77, 0.26 } };
    std::vector<int16_t> samples;
    for (const auto &note : notes) {
        const int count = static_cast<int>(SOUND_RATE * note.seconds);
        for (int i = 0; i < count; i++) {
            const double t = static_cast<double>(i) / SOUND_RATE;
            const double strength = std::min(1.0, t / 0.008) * std::exp(-6.0 * t);
            samples.push_back(static_cast<int16_t>(std::sin(2 * M_PI * note.pitch * t) * strength * 0.5 * 32767));
        }
    }
    return samples;
}

static std::mutex lock;
static std::thread thread;
static std::atomic<bool> playing, stop;

static void play()
{
    SDL_AudioSpec spec = {};
    spec.freq = SOUND_RATE;
    spec.format = AUDIO_S16SYS;
    spec.channels = 1;
    spec.samples = 1024;
    const SDL_AudioDeviceID device = SDL_OpenAudioDevice(nullptr, 0, &spec, nullptr, 0);
    if (device == 0) {
        fprintf(stderr, "seedlessds: achievements: no sound: %s\n", SDL_GetError());
        playing = false;
        return;
    }
    const std::vector<int16_t> samples = unlock_samples();
    SDL_QueueAudio(device, samples.data(), static_cast<Uint32>(samples.size() * sizeof(int16_t)));
    SDL_PauseAudioDevice(device, 0);
    // a device that takes nothing is not waited for
    const Uint32 end = SDL_GetTicks() + 2000;
    while (!stop && SDL_GetQueuedAudioSize(device) > 0 && static_cast<Sint32>(end - SDL_GetTicks()) > 0)
        SDL_Delay(10);
    if (!stop)
        SDL_Delay(2 * 1000 * 1024 / SOUND_RATE); // what the device has got already
    SDL_CloseAudioDevice(device);
    playing = false;
}

void play_unlock()
{
    std::lock_guard guard(lock);
    // The second of two unlocks at once has no sound of its own.
    if (SDL_WasInit(SDL_INIT_AUDIO) == 0 || playing)
        return;
    if (thread.joinable())
        thread.join();
    playing = true;
    stop = false;
    thread = std::thread(play);
}

void stop_sound()
{
    std::lock_guard guard(lock);
    stop = true;
    if (thread.joinable())
        thread.join();
}

}
