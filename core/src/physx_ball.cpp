/* NVIDIA PhysX 5, mode processeur : intégration de la balle.
 * Compilé seulement si PG_HAS_PHYSX. Le cœur reste la référence Mac
 * (PhysX 5 officiel ne cible pas macOS) et le repli si PhysX est absent.
 * PhysX sert seulement au mode ping-pong. Pong classique utilise le cœur C sur toutes les plateformes.
 * Gravité 4,5 (PG_BALL_GRAVITY) et restitution 0,94 : mêmes constantes que physics.c.
 * Le client Mac exclut ce fichier : hors PG_HAS_PHYSX il redéfinit les bouchons
 * déjà fournis par physics.c, et PhysX 5 officiel ne cible pas macOS. */
#include <math.h>

struct PgGame;
extern "C" {
/* Déclarations minimales : le cœur C++ ne doit pas inclure internal.h. */
}

#ifdef PG_HAS_PHYSX
#include "PxPhysicsAPI.h"
#include "extensions/PxRigidActorExt.h"
#include "pong3d.h"
#include "ball_phys.h"
using namespace physx;

static PxDefaultAllocator g_alloc;
static PxDefaultErrorCallback g_err;
static PxFoundation *g_foundation;
static PxPhysics *g_physics;
static PxScene *g_scene;
static PxMaterial *g_mat;
static PxRigidDynamic *g_ball;
static float g_radius;
static int g_ready;

static void physx_shutdown(void) {
    if (g_scene) g_scene->release();
    if (g_physics) g_physics->release();
    if (g_foundation) g_foundation->release();
    g_scene = NULL;
    g_physics = NULL;
    g_foundation = NULL;
    g_ball = NULL;
    g_ready = 0;
}

static int physx_boot(float radius, float wid, float ht) {
    PxSceneDesc desc{PxTolerancesScale()};
    if (g_ready && fabsf(g_radius - radius) < 1e-4f) return 1;
    physx_shutdown();
    g_foundation = PxCreateFoundation(PX_PHYSICS_VERSION, g_alloc, g_err);
    if (!g_foundation) return 0;
    g_physics = PxCreatePhysics(PX_PHYSICS_VERSION, *g_foundation, PxTolerancesScale(), true, NULL);
    if (!g_physics) return 0;
    desc.gravity = PxVec3(0.0f, -PG_BALL_GRAVITY, 0.0f);
    desc.cpuDispatcher = PxDefaultCpuDispatcherCreate(1);
    desc.filterShader = PxDefaultSimulationFilterShader;
    g_scene = g_physics->createScene(desc);
    g_mat = g_physics->createMaterial(0.12f, 0.08f, PG_BALL_RESTITUTION);
    /* Sol, plafond, bandes : plans statiques. Les bouts restent ouverts (buts). */
    g_scene->addActor(*PxCreatePlane(*g_physics, PxPlane(0, 1, 0, 0), *g_mat));
    g_scene->addActor(*PxCreatePlane(*g_physics, PxPlane(0, -1, 0, ht), *g_mat));
    g_scene->addActor(*PxCreatePlane(*g_physics, PxPlane(1, 0, 0, wid * 0.5f), *g_mat));
    g_scene->addActor(*PxCreatePlane(*g_physics, PxPlane(-1, 0, 0, wid * 0.5f), *g_mat));
    g_ball = g_physics->createRigidDynamic(PxTransform(PxVec3(0, 2, 0)));
    PxRigidActorExt::createExclusiveShape(*g_ball, PxSphereGeometry(radius), *g_mat);
    PxRigidBodyExt::updateMassAndInertia(*g_ball, 0.0027f);
    g_ball->setLinearDamping(0.02f);
    g_ball->setAngularDamping(0.35f);
    g_scene->addActor(*g_ball);
    g_radius = radius;
    g_ready = 1;
    return 1;
}

extern "C" int pg_physx_active(void) { return g_ready; }

extern "C" int pg_physx_boot(void) {
    return physx_boot(PG_BALL_RADIUS, PG_COURT_WID, PG_COURT_HT);
}

extern "C" int pg_physx_step_ball(PgGame *g, float pos[3], float vel[3], float spin[2], float rad, float dt) {
    PxVec3 v;
    float len = 0, wid = 0, ht = 0;
    if (!g || !pos || !vel || !spin || dt <= 0.0f) return 0;
    pg_scene_court(g, &len, &wid, &ht);
    if (!physx_boot(rad, wid, ht)) return 0;
    g_ball->setGlobalPose(PxTransform(PxVec3(pos[0], pos[1], pos[2])));
    g_ball->setLinearVelocity(PxVec3(vel[0], vel[1], vel[2]));
    /* Spin de jeu (x, y) → rotation PhysX autour de z et x. */
    g_ball->setAngularVelocity(PxVec3(spin[1] * 2.8f, spin[0] * 3.0f, spin[0] * 1.1f));
    g_scene->simulate(dt);
    g_scene->fetchResults(true);
    {
        PxTransform t = g_ball->getGlobalPose();
        pos[0] = t.p.x;
        pos[1] = t.p.y;
        pos[2] = t.p.z;
    }
    v = g_ball->getLinearVelocity();
    vel[0] = v.x;
    vel[1] = v.y;
    vel[2] = v.z;
    {
        PxVec3 w = g_ball->getAngularVelocity();
        float k = 1.0f - 1.4f * dt;
        if (k < 0.0f) k = 0.0f;
        spin[0] = (w.y / 3.0f) * k;
        spin[1] = (w.x / 2.8f) * k;
        /* Même Magnus que physics.c : a = k (ω × v). */
        vel[0] += PG_BALL_MAGNUS * spin[0] * vel[2] * dt;
        vel[1] += -PG_BALL_MAGNUS * spin[1] * vel[2] * dt;
        vel[2] += PG_BALL_MAGNUS * (spin[1] * vel[1] - spin[0] * vel[0]) * dt;
    }
    return 1;
}
#else
extern "C" int pg_physx_active(void) { return 0; }
extern "C" int pg_physx_boot(void) { return 0; }
extern "C" int pg_physx_step_ball(PgGame *g, float pos[3], float vel[3], float spin[2], float rad, float dt) {
    (void)g;
    (void)pos;
    (void)vel;
    (void)spin;
    (void)rad;
    (void)dt;
    return 0;
}
#endif
