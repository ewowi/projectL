// test_coord3d.cpp — unit tests for Coord3D and coords_to_index / index_to_coords.
// Sprint 5: Coord3D is the logical-coordinate type required by Sprint 6 layout mapping.

#include <doctest/doctest.h>
#include "core/Coord3D.h"

TEST_CASE("Coord3D - default construction is (0,0,0)") {
    Coord3D c;
    CHECK(c.x == 0);
    CHECK(c.y == 0);
    CHECK(c.z == 0);
}

TEST_CASE("Coord3D - equality and inequality") {
    Coord3D a{1, 2, 3};
    Coord3D b{1, 2, 3};
    Coord3D c{1, 2, 4};
    CHECK(a == b);
    CHECK(a != c);
}

TEST_CASE("coords_to_index - flat 2D grid (depth=1)") {
    // 4×3 grid, z=0: index = y*width + x
    const uint16_t W = 4, H = 3;
    CHECK(coords_to_index({0, 0, 0}, W, H) == 0u);
    CHECK(coords_to_index({1, 0, 0}, W, H) == 1u);
    CHECK(coords_to_index({3, 0, 0}, W, H) == 3u);
    CHECK(coords_to_index({0, 1, 0}, W, H) == 4u);
    CHECK(coords_to_index({1, 2, 0}, W, H) == 9u);
    CHECK(coords_to_index({3, 2, 0}, W, H) == 11u);  // last pixel
}

TEST_CASE("coords_to_index - 3D volume") {
    // 3×3×3 cube: index = z*9 + y*3 + x
    const uint16_t W = 3, H = 3;
    CHECK(coords_to_index({0, 0, 0}, W, H) == 0u);
    CHECK(coords_to_index({2, 2, 0}, W, H) == 8u);   // last pixel of z=0 slice
    CHECK(coords_to_index({0, 0, 1}, W, H) == 9u);   // first pixel of z=1 slice
    CHECK(coords_to_index({2, 2, 2}, W, H) == 26u);  // last pixel of cube
}

TEST_CASE("index_to_coords - flat 2D grid (depth=1)") {
    const uint16_t W = 4, H = 3;
    Coord3D c = index_to_coords(9, W, H);
    CHECK(c.x == 1);
    CHECK(c.y == 2);
    CHECK(c.z == 0);
}

TEST_CASE("index_to_coords - 3D round-trip with coords_to_index") {
    const uint16_t W = 5, H = 4;
    for (uint16_t z = 0; z < 3; ++z)
        for (uint16_t y = 0; y < H; ++y)
            for (uint16_t x = 0; x < W; ++x) {
                Coord3D orig{x, y, z};
                uint32_t idx = coords_to_index(orig, W, H);
                Coord3D back = index_to_coords(idx, W, H);
                CHECK(back == orig);
            }
}

TEST_CASE("coords_to_index - matches EffectsLayer pixel layout") {
    // EffectsLayer documents: pixels[z*width*height + y*width + x]
    // Verify coords_to_index produces the same result.
    const uint16_t W = 10, H = 8;
    for (uint16_t z = 0; z < 2; ++z)
        for (uint16_t y = 0; y < H; ++y)
            for (uint16_t x = 0; x < W; ++x) {
                uint32_t expected = (uint32_t)z * W * H + (uint32_t)y * W + x;
                CHECK(coords_to_index({x, y, z}, W, H) == expected);
            }
}
