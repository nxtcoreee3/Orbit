// Leaves out parts of the C library and the chip's software that nothing in Orbit uses, so the firmware still fits next to Launcher.
// The linker takes these instead of the big originals.
#include <stddef.h>
extern "C" {
int sscanf(const char*, const char*, ...) { return 0; }   // only wanted for time zones and for reading Bluetooth addresses from text
int siscanf(const char*, const char*, ...) { return 0; }
const char* esp_err_to_name(int) { return "error"; }       // the table with the name of every error; the number is printed as well
const char* esp_err_to_name_r(int, char* to, size_t n) { if (n) *to = 0; return to; }
}
