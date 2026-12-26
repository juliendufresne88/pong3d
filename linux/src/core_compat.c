/* Compatibilité du client Linux avec le cœur de main (sans PhysX / usure d'arène). */
#include "pong3d.h"

#ifndef PG_LINUX_HAS_CORE_EXTRAS
float pg_arena_wear(int arena) {
    (void)arena;
    return 0.28f;
}

int pg_physx_boot(void) {
    return 0;
}

int pg_physx_active(void) {
    return 0;
}
#endif
