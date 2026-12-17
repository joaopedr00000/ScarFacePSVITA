#pragma once
#include <cstdint>
namespace scarface::guest {
// Stable, non-owning page lookup ABI. owner is used only on the slow path.
struct View { uint8_t** leaves[1024]{}; void* owner=nullptr; };
}
