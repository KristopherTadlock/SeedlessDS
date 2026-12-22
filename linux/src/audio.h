/* A short sound over that of the game, on the same device: many handhelds have
 * only one that a program can open. For any thread. */
#ifndef AUDIO_H
#define AUDIO_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

unsigned audio_rate(void);      /* samples a second; 0 without a device */
/* One channel. It starts again when it is still playing. The samples have to
 * stay for good, and there is one sound for the whole program. */
void audio_add(const int16_t *samples, size_t count);

#ifdef __cplusplus
}
#endif

#endif
