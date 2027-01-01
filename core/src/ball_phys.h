/* Constantes de balle partagées : cœur, IA et PhysX. */
#ifndef PONG3D_BALL_PHYS_H
#define PONG3D_BALL_PHYS_H

/* Mode ping-pong seulement. Pong classique : gravité 0, restitution 1, aucun Magnus. */
#define PG_BALL_GRAVITY 4.5f
#define PG_BALL_RESTITUTION 0.94f
/* a = k (ω × v), même coefficient que physx_ball.cpp. */
#define PG_BALL_MAGNUS 0.14f

#endif
