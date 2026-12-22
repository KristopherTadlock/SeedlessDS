// RaSound of the app: two notes when an achievement is unlocked.
#pragma once

#include <cstdint>
#include <vector>

namespace ra {

constexpr int SOUND_RATE = 44100;
std::vector<int16_t> unlock_samples();

// Plays it over the game, from any thread, and returns at once. The device of
// the game is not touched: SDL opens a second one until the sound is over.
void play_unlock();
void stop_sound();

}
