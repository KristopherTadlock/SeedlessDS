#include "sound.h"

#include <algorithm>
#include <cmath>

#include "audio.h"

namespace ra {

std::vector<int16_t> unlock_samples(unsigned rate)
{
    static constexpr struct { double pitch, seconds; } notes[] = { { 659.25, 0.13 }, { 987.77, 0.26 } };
    std::vector<int16_t> samples;
    for (const auto &note : notes) {
        const int count = static_cast<int>(rate * note.seconds);
        for (int i = 0; i < count; i++) {
            const double t = static_cast<double>(i) / rate;
            const double strength = std::min(1.0, t / 0.008) * std::exp(-6.0 * t);
            samples.push_back(static_cast<int16_t>(std::sin(2 * M_PI * note.pitch * t) * strength * 0.5 * 32767));
        }
    }
    return samples;
}

void play_unlock()
{
    const unsigned rate = audio_rate();
    if (rate == 0)
        return;
    // made with the first unlock, and never freed: the device may be reading it
    static const std::vector<int16_t> &samples = *new std::vector<int16_t>(unlock_samples(rate));
    audio_add(samples.data(), samples.size());
}

}
