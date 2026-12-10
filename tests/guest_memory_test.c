#include "guest_memory.h"
/* Return a unique failure code; works without an OS or C library. */
int main(void) {
    uint8_t a[16] = {0}, b[8] = {0};
    GuestRegion r[] = {{0x10000u, sizeof(a), a}, {0xfffffff8u, sizeof(b), b}};
    uint32_t v = 0;
    if (!guest_write32(r, 2, 0x10001u, 0x12345678u)) return 1;
    if (a[1] != 0x78 || a[4] != 0x12) return 2;
    if (!guest_read32(r, 2, 0x10001u, &v) || v != 0x12345678u) return 3;
    if (guest_write32(r, 2, 0x1000du, 0u)) return 4;
    if (guest_translate(r, 2, 0xffffffffu, 2)) return 5;
    if (!guest_write32(r, 2, 0xfffffffcu, 0xaabbccddu)) return 6;
    if (guest_translate(r, 2, 0x10000u, 0)) return 7;
    if (guest_translate(r, 2, 0x20000u, 1)) return 8;
    return 0;
}
