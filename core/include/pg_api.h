/* Export de l'API publique de pong3d_core.
 * Build statique (clients actuels) : PG_API est vide, les déclarations
 * restent identiques. DLL Windows : dllexport à la construction
 * (PG_BUILD_DLL), dllimport à la consommation (PG_USE_DLL).
 * Hors Windows : visibilité par défaut, pour MSVC comme pour GCC/Clang. */
#ifndef PG_API_H
#define PG_API_H

#if defined(_WIN32) && defined(PG_BUILD_DLL)
#define PG_API __declspec(dllexport)
#elif defined(_WIN32) && defined(PG_USE_DLL)
#define PG_API __declspec(dllimport)
#elif defined(_WIN32)
#define PG_API
#else
#define PG_API __attribute__((visibility("default")))
#endif

#endif /* PG_API_H */
