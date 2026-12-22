// RaSound of the app: two notes when an achievement is unlocked.
#pragma once

#include <cstdint>
#include <vector>

namespace ra {

std::vector<int16_t> unlock_samples(unsigned rate);

// Plays it over the game, from the client's thread, and returns at once.
void play_unlock();

}
