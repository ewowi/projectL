#pragma once
#include <cstdint>

// Coord3D — a logical 3-D pixel coordinate used by Layout modules.
//
// Layouts (e.g. GridLayout) map logical coordinates to physical LED strip
// indices. Effects write pixels at (x, y, z); the layout translates those
// coordinates to the sequential index the DriverLayer and LED driver expect.
//
// depth = 1 gives a flat 2-D grid; z is always 0 in that case.
struct Coord3D {
    uint16_t x = 0;
    uint16_t y = 0;
    uint16_t z = 0;

    bool operator==(const Coord3D& o) const { return x == o.x && y == o.y && z == o.z; }
    bool operator!=(const Coord3D& o) const { return !(*this == o); }

    // Sentinel used by modifiers to black out a physical LED.
    // CheckerboardModifier sets p = Coord3D::masked(); DriverLayer outputs black.
    static Coord3D masked() { return {0xFFFFu, 0xFFFFu, 0xFFFFu}; }
    bool isMasked() const { return x == 0xFFFFu && y == 0xFFFFu && z == 0xFFFFu; }
};

// Convert a logical (x, y, z) coordinate to a flat pixel-buffer index.
// Layout: z-major, then y-major, then x (row-major within each slice):
//   index = z * width * height + y * width + x
// Returns 0 for out-of-bounds coordinates (caller is responsible for bounds).
inline uint32_t coords_to_index(Coord3D c, uint16_t width, uint16_t height) {
    return (uint32_t)c.z * width * height
         + (uint32_t)c.y * width
         + c.x;
}

// Inverse: flat index → Coord3D (useful for iterating all pixels).
inline Coord3D index_to_coords(uint32_t idx, uint16_t width, uint16_t height) {
    Coord3D c;
    c.x = (uint16_t)(idx % width);
    c.y = (uint16_t)((idx / width) % height);
    c.z = (uint16_t)(idx / ((uint32_t)width * height));
    return c;
}
