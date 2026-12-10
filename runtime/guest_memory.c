#include "guest_memory.h"
uint8_t *guest_translate(const GuestRegion *r, size_t count, uint32_t a, uint32_t n) {
    if (!r || !n || n - 1u > UINT32_MAX - a) return NULL;
    for (size_t i = 0; i < count; ++i) {
        if (!r[i].host || !r[i].size || r[i].size - 1u > UINT32_MAX - r[i].guest ||
            a < r[i].guest) continue;
        uint32_t offset = a - r[i].guest;
        if (offset < r[i].size && n <= r[i].size - offset) return r[i].host + offset;
    }
    return NULL;
}
int guest_read32(const GuestRegion *r, size_t count, uint32_t a, uint32_t *v) {
    const uint8_t *p = guest_translate(r, count, a, 4);
    if (!p || !v) return 0;
    *v = (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
    return 1;
}
int guest_write32(const GuestRegion *r, size_t count, uint32_t a, uint32_t v) {
    uint8_t *p = guest_translate(r, count, a, 4);
    if (!p) return 0;
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(v >> (i * 8));
    return 1;
}
