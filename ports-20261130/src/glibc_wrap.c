/* Linux : remplace fmod / fmodf (GLIBC_2.38) par une version locale, pour
 * que le binaire tourne sur glibc 2.34+ (Ubuntu 22.04, Debian 12, Fedora 35...). */
#include <math.h>
double __wrap_fmod(double x, double y) { return y == 0.0 ? NAN : x - trunc(x / y) * y; }
float __wrap_fmodf(float x, float y) { return y == 0.0f ? NAN : x - truncf(x / y) * y; }

/* SDL2 statique compilé avec glibc 2.38+ : fonctions C23 / BSD remplacées par
 * des versions locales (ce fichier est compilé en -std=c11 strict, sans _GNU_SOURCE,
 * donc strtol & co. y désignent les anciennes versions de glibc). */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
long __isoc23_strtol(const char *n, char **e, int b) { return strtol(n, e, b); }
unsigned long __isoc23_strtoul(const char *n, char **e, int b) { return strtoul(n, e, b); }
long long __isoc23_strtoll(const char *n, char **e, int b) { return strtoll(n, e, b); }
unsigned long long __isoc23_strtoull(const char *n, char **e, int b) { return strtoull(n, e, b); }
int __isoc23_vsscanf(const char *s, const char *f, va_list ap) { return vsscanf(s, f, ap); }
int __isoc23_sscanf(const char *s, const char *f, ...) { int r; va_list ap; va_start(ap, f); r = vsscanf(s, f, ap); va_end(ap); return r; }
size_t strlcpy(char *d, const char *s, size_t n) { size_t l = strlen(s); if (n) { size_t c = l < n - 1 ? l : n - 1; memcpy(d, s, c); d[c] = 0; } return l; }
size_t strlcat(char *d, const char *s, size_t n) { size_t dl = strnlen(d, n); if (dl == n) return n + strlen(s); return dl + strlcpy(d + dl, s, n - dl); }
size_t wcslcpy(wchar_t *d, const wchar_t *s, size_t n) { size_t l = wcslen(s); if (n) { size_t c = l < n - 1 ? l : n - 1; wmemcpy(d, s, c); d[c] = 0; } return l; }
size_t wcslcat(wchar_t *d, const wchar_t *s, size_t n) { size_t dl = 0; while (dl < n && d[dl]) dl++; if (dl == n) return n + wcslen(s); return dl + wcslcpy(d + dl, s, n - dl); }
