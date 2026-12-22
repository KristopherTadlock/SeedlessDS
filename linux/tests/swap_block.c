/* Stands in for Thimsy's display layer, which holds the game's next frame
 * while the Quick Menu is open: SDL_GL_SwapWindow() waits for as long as the
 * file named by SWAP_BLOCK is there. For LD_PRELOAD. */
#include <dlfcn.h>
#include <stdlib.h>
#include <unistd.h>

void SDL_GL_SwapWindow(void *window)
{
    static void (*swap)(void *);
    const char *file = getenv("SWAP_BLOCK");

    if (swap == NULL)
        swap = (void (*)(void *))dlsym(RTLD_NEXT, "SDL_GL_SwapWindow");
    while (file != NULL && access(file, F_OK) == 0)
        usleep(10000);
    swap(window);
}
