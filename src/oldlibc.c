// Lets a program built on a new Linux run on older ones, back to glibc 2.35
// (Ubuntu 22.04, Debian 12, SteamOS). Building with glibc 2.38 or newer ties a
// program to functions that only those versions have; these stand in for them.
#include <features.h>
#if defined __x86_64__ && defined __GLIBC__ && (__GLIBC__ > 2 || __GLIBC_MINOR__ >= 38)
#include <stdarg.h>
#include <stddef.h>

// The names in quotes are the old functions.
long old_strtol(const char *, char **, int) __asm__("strtol");
unsigned long old_strtoul(const char *, char **, int) __asm__("strtoul");
long long old_strtoll(const char *, char **, int) __asm__("strtoll");
unsigned long long old_strtoull(const char *, char **, int) __asm__("strtoull");
long old_wcstol(const wchar_t *, wchar_t **, int) __asm__("wcstol");
int old_vsscanf(const char *, const char *, va_list) __asm__("vsscanf");
int old_vfscanf(void *, const char *, va_list) __asm__("vfscanf");
double old_fmod(double, double);
float old_fmodf(float, float);
__asm__(".symver old_fmod, fmod@GLIBC_2.2.5");
__asm__(".symver old_fmodf, fmodf@GLIBC_2.2.5");

long __isoc23_strtol(const char *s, char **end, int base) { return old_strtol(s, end, base); }
unsigned long __isoc23_strtoul(const char *s, char **end, int base) { return old_strtoul(s, end, base); }
long long __isoc23_strtoll(const char *s, char **end, int base) { return old_strtoll(s, end, base); }
unsigned long long __isoc23_strtoull(const char *s, char **end, int base) { return old_strtoull(s, end, base); }
long __isoc23_wcstol(const wchar_t *s, wchar_t **end, int base) { return old_wcstol(s, end, base); }
int __isoc23_vsscanf(const char *s, const char *format, va_list a) { return old_vsscanf(s, format, a); }
int __isoc23_sscanf(const char *s, const char *format, ...) {
    va_list a;
    va_start(a, format);
    int n = old_vsscanf(s, format, a);
    va_end(a);
    return n;
}
int __isoc23_fscanf(void *f, const char *format, ...) {
    va_list a;
    va_start(a, format);
    int n = old_vfscanf(f, format, a);
    va_end(a);
    return n;
}
double fmod(double a, double b) { return old_fmod(a, b); }
float fmodf(float a, float b) { return old_fmodf(a, b); }

#define COPY(name, T) \
    size_t name(T *to, const T *from, size_t size) { \
        size_t n = 0; \
        for (; from[n]; n++) if (n + 1 < size) to[n] = from[n]; \
        if (size) to[n < size ? n : size - 1] = 0; \
        return n; \
    }
#define APPEND(name, copy, T) \
    size_t name(T *to, const T *from, size_t size) { \
        size_t n = 0; \
        while (n < size && to[n]) n++; \
        return n + copy(to + n, from, size - n); \
    }
COPY(strlcpy, char)
COPY(wcslcpy, wchar_t)
APPEND(strlcat, strlcpy, char)
APPEND(wcslcat, wcslcpy, wchar_t)
#endif
