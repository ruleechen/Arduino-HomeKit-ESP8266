/* Minimal stub of the Arduino pgmspace.h for the host benchmark. */
#ifndef _PGMSPACE_H_
#define _PGMSPACE_H_

#include <stdint.h>
#include <string.h>

#define PROGMEM
#define PGM_P const char *
#define PSTR(s) (s)
#define pgm_read_byte(addr)  (*(const uint8_t *)(addr))
#define pgm_read_word(addr)  (*(const uint16_t *)(addr))
#define pgm_read_dword(addr) (*(const uint32_t *)(addr))
#define pgm_read_ptr(addr)   (*(void * const *)(addr))
#define memcpy_P   memcpy
#define strcpy_P   strcpy
#define strncpy_P  strncpy
#define strcat_P   strcat
#define strcmp_P   strcmp
#define strncmp_P  strncmp
#define strstr_P   strstr
#define strlen_P   strlen
#define snprintf_P snprintf
#define vsnprintf_P vsnprintf
#define sprintf_P  sprintf

#endif
