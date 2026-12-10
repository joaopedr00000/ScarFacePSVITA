#ifndef SCARFACE_GUEST_MEMORY_H
#define SCARFACE_GUEST_MEMORY_H
#include <stdint.h>
#include <stddef.h>
/* Preliminary bounded guest mapping; does not yet replace upstream X86_MEM macros. */
typedef struct { uint32_t guest; uint32_t size; uint8_t *host; } GuestRegion;
uint8_t *guest_translate(const GuestRegion *regions, size_t count, uint32_t address, uint32_t length);
int guest_read32(const GuestRegion *regions, size_t count, uint32_t address, uint32_t *value);
int guest_write32(const GuestRegion *regions, size_t count, uint32_t address, uint32_t value);
#endif
