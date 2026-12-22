#include <stdatomic.h>
#include <stdio.h>

#include "audio.h"
#include "seedless.h"

/* The core's sound and microphone on SDL. The core asks for them from its own
 * thread. Without a device the game goes on without sound. */

#define OUTPUT_FRAMES 512               /* 12 ms */
#define MICROPHONE_BACKLOG_MS 100

static SDL_AudioDeviceID output;
static SDL_AudioDeviceID microphone;
static unsigned microphone_rate;
static nds_audio_fill_fn fill_samples;
static void *fill_user;

static atomic_uint output_rate;

/* the sound of audio_add() */
static _Atomic(const int16_t *) added;
static atomic_size_t added_count;
static atomic_uint added_number;        /* how many there were */
static unsigned playing_number;         /* of the device's thread, as the next one */
static size_t playing_at;

static void mix_added(int16_t *samples, size_t frames)
{
    const int16_t *sound = atomic_load(&added);
    const size_t count = atomic_load(&added_count);
    const unsigned number = atomic_load(&added_number);
    if (number != playing_number) {
        playing_number = number;
        playing_at = 0;
    }
    for (size_t i = 0; i < frames * 2 && playing_at < count; i++) {
        const int sum = samples[i] + sound[playing_at];
        samples[i] = (int16_t)(sum > INT16_MAX ? INT16_MAX : sum < INT16_MIN ? INT16_MIN : sum);
        playing_at += i & 1;
    }
}

static void SDLCALL fill(void *user, Uint8 *samples, int bytes)
{
    const size_t frames = (size_t)bytes / (2 * sizeof(int16_t));
    (void)user;
    fill_samples(fill_user, samples, frames);
    if (atomic_load_explicit(&added, memory_order_relaxed) != NULL)
        mix_added((int16_t *)samples, frames);
}

unsigned audio_rate(void) { return atomic_load(&output_rate); }

void audio_add(const int16_t *samples, size_t count)
{
    atomic_store(&added_count, count);
    atomic_store(&added, samples);
    atomic_fetch_add(&added_number, 1);
}

static int audio_open(void *user, unsigned rate, unsigned channels, nds_audio_fill_fn fn, void *fn_user)
{
    SDL_AudioSpec spec = {
        .freq = (int)rate, .format = AUDIO_S16SYS, .channels = (Uint8)channels, .samples = OUTPUT_FRAMES,
        .callback = fill,
    };
    (void)user;
    if (channels != 2 || SDL_WasInit(SDL_INIT_AUDIO) == 0)
        return -1;
    fill_samples = fn;
    fill_user = fn_user;
    output = SDL_OpenAudioDevice(NULL, 0, &spec, NULL, 0);
    if (output == 0) {
        fprintf(stderr, "seedlessds: cannot open the sound device: %s\n", SDL_GetError());
        return -1;
    }
    atomic_store(&output_rate, rate);
    SDL_PauseAudioDevice(output, 0);
    return 0;
}

static void audio_close(void *user)
{
    (void)user;
    if (output != 0)
        SDL_CloseAudioDevice(output);
    atomic_store(&output_rate, 0);
    output = 0;
}

static int microphone_open(void *user, unsigned rate)
{
    SDL_AudioSpec spec = { .freq = (int)rate, .format = AUDIO_S16SYS, .channels = 1, .samples = OUTPUT_FRAMES };
    (void)user;
    /* a device without a microphone is not worth a message */
    if (SDL_WasInit(SDL_INIT_AUDIO) == 0 || SDL_GetNumAudioDevices(1) == 0)
        return -1;
    microphone = SDL_OpenAudioDevice(NULL, 1, &spec, NULL, 0);
    if (microphone == 0)
        return -1;
    microphone_rate = rate;
    SDL_PauseAudioDevice(microphone, 0);
    return 0;
}

static int64_t microphone_read(void *user, void *samples, int64_t frames)
{
    (void)user;
    if (microphone == 0 || frames <= 0)
        return 0;
    /* The game reads at its own pace: drop what is too old to be of use. */
    if (SDL_GetQueuedAudioSize(microphone) > microphone_rate * MICROPHONE_BACKLOG_MS / 1000 * sizeof(int16_t))
        SDL_ClearQueuedAudio(microphone);
    return SDL_DequeueAudio(microphone, samples, (Uint32)frames * sizeof(int16_t)) / sizeof(int16_t);
}

static void microphone_close(void *user)
{
    (void)user;
    if (microphone != 0)
        SDL_CloseAudioDevice(microphone);
    microphone = 0;
}

const nds_platform_audio_t audio_callbacks = {
    .open = audio_open,
    .close = audio_close,
    .mic_open = microphone_open,
    .mic_read = microphone_read,
    .mic_close = microphone_close,
};
