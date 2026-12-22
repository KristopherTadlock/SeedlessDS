/* The core keeps for each of the user's cheats a pointer to its switch, in an
 * array that moves when a cheat is added and closes the gap when one is
 * removed, but it leaves the pointers as they were. So a cheat could be
 * written with the switch of another one, or with one of memory that is not
 * the core's any more. The app has the same mistake: it is in the core. This
 * sets the pointers again, and has the file and the list of active cheats
 * made once more. */
#include "core/nds_state.h"
#include "frontend/frontend.h"
#include "frontend/cheats/cheats.h"
#include "seedlessds/nds.h"

void cheats_repair_custom(nds_t *core)
{
    nds_t *machine = FRONTEND->machine;
    if (machine == NULL)
        return;
    cheats_t *cheats = &machine->cart.cheats;
    if (cheats->user_count == 0 || cheats->user_entries == NULL)
        return;
    for (uint32_t i = 0; i < cheats->user_count; i++)
        cheats->user_entries[i].enabled = &cheats->user_flags[i];
    nds_cheat_set_custom_enabled(core, 0, nds_cheat_custom_enabled(core, 0));
}
