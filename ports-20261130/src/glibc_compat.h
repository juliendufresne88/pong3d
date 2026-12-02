/* Linux x86_64 : lie fmod/fmodf/pow/powf/expf aux anciennes versions de glibc
 * pour que le binaire tourne sur des distributions plus anciennes (glibc >= 2.34). */
#if defined(__linux__) && defined(__x86_64__) && defined(__GLIBC__)
__asm__(".symver fmod,fmod@GLIBC_2.2.5");
__asm__(".symver fmodf,fmodf@GLIBC_2.2.5");
__asm__(".symver pow,pow@GLIBC_2.2.5");
__asm__(".symver powf,powf@GLIBC_2.2.5");
__asm__(".symver expf,expf@GLIBC_2.2.5");
__asm__(".symver exp,exp@GLIBC_2.2.5");
__asm__(".symver log,log@GLIBC_2.2.5");
__asm__(".symver logf,logf@GLIBC_2.2.5");
#endif
