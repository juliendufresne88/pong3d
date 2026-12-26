/* Constantes de balle partagées : cœur, IA et PhysX. */
#ifndef PONG3D_BALL_PHYS_H
#define PONG3D_BALL_PHYS_H

/* Gravité en u/s². 4,5 garde le pas du ralenti 120 Hz dans la borne d'origine (1,08). */
#define PG_BALL_GRAVITY 4.5f
#define PG_BALL_RESTITUTION 0.94f
/* a = k (ω × v), même coefficient que physx_ball.cpp. */
#define PG_BALL_MAGNUS 0.14f

#endif
