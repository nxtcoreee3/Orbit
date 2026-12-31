// Leaves out parts of the C library and the chip's software that nothing in Orbit uses, so the firmware still fits next to Launcher.
// The linker takes these instead of the big originals.
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
extern "C" {
int sscanf(const char*, const char*, ...) { return 0; }   // only wanted for time zones and for reading Bluetooth addresses from text
int siscanf(const char*, const char*, ...) { return 0; }
const char* esp_err_to_name(int) { return "error"; }       // the table with the name of every error; the number is printed as well
const char* esp_err_to_name_r(int, char* to, size_t n) { if (n) *to = 0; return to; }
// Printing to the USB console: the C library brings the whole of printf a second and third time for it. This borrows the one for text.
int _vfprintf_r(struct _reent* r, FILE* f, const char* form, va_list a) { char b[200]; int n = vsnprintf(b, sizeof b, form, a); if (n > 0) _fwrite_r(r, b, 1, n < (int)sizeof b ? n : (int)sizeof b - 1, f); return n; }
int vfprintf(FILE* f, const char* form, va_list a) { return _vfprintf_r(_REENT, f, form, a); }
int _vfiprintf_r(struct _reent* r, FILE* f, const char* form, va_list a) { return _vfprintf_r(r, f, form, a); }
int vfiprintf(FILE* f, const char* form, va_list a) { return _vfprintf_r(_REENT, f, form, a); }
}
