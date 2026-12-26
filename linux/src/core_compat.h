/* Déclarations de compatibilité si le cœur de main n'exporte pas encore ces API. */
#ifndef PONG3D_LINUX_CORE_COMPAT_H
#define PONG3D_LINUX_CORE_COMPAT_H

float pg_arena_wear(int arena);
int pg_physx_boot(void);
int pg_physx_active(void);

#endif
