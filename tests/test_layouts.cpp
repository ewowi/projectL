// Tests for layout classes: RingLayout, WheelLayout, XmasTreeLayout, and multi-layout
// PhysMap composition. Verifies extent(), physCount, landmark virtual-index mappings,
// and the union bounding-box algorithm used by DriverLayer::onChildrenReady().

#include <doctest/doctest.h>
#include <algorithm>
#include <cmath>
#include "modules/layouts/GridLayout.h"
#include "modules/layouts/RingLayout.h"
#include "modules/layouts/WheelLayout.h"
#include "modules/layouts/XmasTreeLayout.h"
#include "core/PhysMap.h"

// ---- RingLayout ----

TEST_CASE("RingLayout - extent is (2*radius+1) squared by 1") {
    RingLayout ring;
    ring.setup();  // defaults: ledCount=60, radius=30 → 61×61×1
    uint16_t w = 0, h = 0, d = 0;
    ring.extent(w, h, d);
    CHECK(w == 61);
    CHECK(h == 61);
    CHECK(d == 1);
    ring.teardown();
}

TEST_CASE("RingLayout - physCount matches ledCount") {
    RingLayout ring;
    ring.setup();
    PhysMap map;
    ring.buildPhysMap(map);
    CHECK(map.physCount() == 60u);
    ring.teardown();
}

TEST_CASE("RingLayout - LED 0 maps to rightmost grid cell (angle=0)") {
    RingLayout ring;
    ring.setup();  // radius=30, cx=cy=30, grid=61x61
    PhysMap map;
    ring.buildPhysMap(map);
    // angle=0: x = round(30 + 30*cos(0)) = 60, y = round(30 + 30*sin(0)) = 30
    uint32_t expected = 30u * 61u + 60u;  // y*w + x
    CHECK(map.at(0) == expected);
    ring.teardown();
}

TEST_CASE("RingLayout - LEDs are distributed around the circle (no clustering at one point)") {
    RingLayout ring;
    ring.setup();  // 60 LEDs on radius 30 → plenty of grid cells
    PhysMap map;
    ring.buildPhysMap(map);
    // Count unique virtual indices — with 60 LEDs on radius 30 most should be distinct
    std::vector<uint32_t> seen;
    for (uint32_t i = 0; i < map.physCount(); ++i) {
        uint32_t v = map.at(i);
        if (std::find(seen.begin(), seen.end(), v) == seen.end())
            seen.push_back(v);
    }
    CHECK(seen.size() >= 50u);  // at least 50/60 unique virtual cells for r=30
    ring.teardown();
}

// ---- WheelLayout ----

TEST_CASE("WheelLayout - extent is (2*ledsPerSpoke+1) squared by 1") {
    WheelLayout wheel;
    wheel.setup();  // defaults: spokes=8, ledsPerSpoke=15 → 31×31×1
    uint16_t w = 0, h = 0, d = 0;
    wheel.extent(w, h, d);
    CHECK(w == 31);
    CHECK(h == 31);
    CHECK(d == 1);
    wheel.teardown();
}

TEST_CASE("WheelLayout - physCount equals spokes x ledsPerSpoke") {
    WheelLayout wheel;
    wheel.setup();  // 8 spokes * 15 = 120
    PhysMap map;
    wheel.buildPhysMap(map);
    CHECK(map.physCount() == 120u);
    wheel.teardown();
}

TEST_CASE("WheelLayout - spoke 0 innermost LED is one step right of centre") {
    WheelLayout wheel;
    wheel.setup();  // cx=cy=15, grid=31x31
    PhysMap map;
    wheel.buildPhysMap(map);
    // Spoke 0 (angle=0), p=1: x = round(15 + 1*cos(0)) = 16, y = round(15 + 1*sin(0)) = 15
    uint32_t expected = 15u * 31u + 16u;
    CHECK(map.at(0) == expected);
    wheel.teardown();
}

TEST_CASE("WheelLayout - spoke 0 outermost LED is 15 steps right of centre") {
    WheelLayout wheel;
    wheel.setup();  // cx=cy=15, ledsPerSpoke=15
    PhysMap map;
    wheel.buildPhysMap(map);
    // Spoke 0, p=15: x = round(15 + 15*cos(0)) = 30, y = round(15 + 15*sin(0)) = 15
    uint32_t expected = 15u * 31u + 30u;
    CHECK(map.at(14) == expected);  // phys index 14 = spoke 0, last LED
    wheel.teardown();
}

// ---- XmasTreeLayout ----

TEST_CASE("XmasTreeLayout - extent is (2h-1) x h x 1") {
    XmasTreeLayout tree;
    tree.setup();  // default height=8 → 15×8×1
    uint16_t w = 0, h = 0, d = 0;
    tree.extent(w, h, d);
    CHECK(w == 15);
    CHECK(h == 8);
    CHECK(d == 1);
    tree.teardown();
}

TEST_CASE("XmasTreeLayout - physCount equals height squared") {
    XmasTreeLayout tree;
    tree.setup();  // height=8 → 64 LEDs (1+3+5+7+9+11+13+15)
    PhysMap map;
    tree.buildPhysMap(map);
    CHECK(map.physCount() == 64u);
    tree.teardown();
}

TEST_CASE("XmasTreeLayout - apex LED (row 0) maps to top-centre of virtual grid") {
    XmasTreeLayout tree;
    tree.setup();  // height=8, vw=15, centre x = height-1 = 7
    PhysMap map;
    tree.buildPhysMap(map);
    // Row 0: 1 LED at x=7, y=0 → index 7
    CHECK(map.at(0) == 7u);
    tree.teardown();
}

TEST_CASE("XmasTreeLayout - row 1 maps to three consecutive cells centred in row") {
    XmasTreeLayout tree;
    tree.setup();  // height=8, vw=15
    PhysMap map;
    tree.buildPhysMap(map);
    // Row 1: x=6,7,8, y=1 → indices 1*15+6=21, 22, 23
    CHECK(map.at(1) == 21u);
    CHECK(map.at(2) == 22u);
    CHECK(map.at(3) == 23u);
    tree.teardown();
}

TEST_CASE("XmasTreeLayout - bottom row spans full virtual width") {
    XmasTreeLayout tree;
    tree.setup();  // height=8, last row = row 7
    PhysMap map;
    tree.buildPhysMap(map);
    // Row 7: 15 LEDs at x=0..14, y=7. Phys offset = 1+3+5+7+9+11+13 = 49
    // First in row 7: x=0, y=7 → 7*15+0 = 105
    // Last in row 7:  x=14, y=7 → 7*15+14 = 119
    CHECK(map.at(49) == 105u);
    CHECK(map.at(63) == 119u);
    tree.teardown();
}

TEST_CASE("XmasTreeLayout - all virtual indices within grid bounds") {
    XmasTreeLayout tree;
    tree.setup();
    PhysMap map;
    tree.buildPhysMap(map);
    uint32_t vw = 15, vh = 8;
    uint32_t grid_size = vw * vh;  // 120
    for (uint32_t i = 0; i < map.physCount(); ++i) {
        CHECK(map.at(i) < grid_size);
    }
    tree.teardown();
}

// ---- Multi-layout: PhysMap composition (replicates DriverLayer::onChildrenReady()) ----

TEST_CASE("Multi-layout: two offset GridLayouts produce union bounding box") {
    GridLayout a(4, 2, 1), b(4, 2, 1);
    a.setup(); b.setup();

    uint16_t aw, ah, ad, bw, bh, bd;
    a.extent(aw, ah, ad);
    b.extent(bw, bh, bd);

    // Offsets: a at (0,0,0), b at (4,0,0)
    const uint32_t W = std::max(0u + aw, 4u + bw);
    const uint32_t H = std::max(0u + ah, 0u + bh);

    CHECK(W == 8u);
    CHECK(H == 2u);

    a.teardown(); b.teardown();
}

TEST_CASE("Multi-layout: composed PhysMap routes each sub-layout to its virtual sub-region") {
    GridLayout a(4, 2, 1), b(4, 2, 1);
    a.setup(); b.setup();

    PhysMap map_a, map_b;
    a.buildPhysMap(map_a);
    b.buildPhysMap(map_b);

    const uint32_t ox_b = 4;
    const uint16_t W = 8, H = 2;
    const uint32_t totalPhys = map_a.physCount() + map_b.physCount();

    PhysMap composed;
    composed.resize(totalPhys);

    // Layout a at offset (0,0,0)
    for (uint32_t p = 0; p < map_a.physCount(); ++p) {
        Coord3D local = index_to_coords(map_a.at(p), 4, 2);
        composed.set(p, coords_to_index(local, W, H));
    }
    // Layout b at offset (4,0,0)
    for (uint32_t p = 0; p < map_b.physCount(); ++p) {
        Coord3D local = index_to_coords(map_b.at(p), 4, 2);
        Coord3D global = { (uint16_t)(local.x + ox_b), local.y, local.z };
        composed.set(map_a.physCount() + p, coords_to_index(global, W, H));
    }

    CHECK(composed.physCount() == 16u);
    // grid_a LED 0: local (0,0) → global (0,0) → index 0*8+0 = 0
    CHECK(composed.at(0) == 0u);
    // grid_a LED 4: local (0,1) → global (0,1) → index 1*8+0 = 8
    CHECK(composed.at(4) == 8u);
    // grid_b LED 0: local (0,0) + offset (4,0) → global (4,0) → index 0*8+4 = 4
    CHECK(composed.at(8) == 4u);
    // grid_b LED 4: local (0,1) + offset (4,0) → global (4,1) → index 1*8+4 = 12
    CHECK(composed.at(12) == 12u);

    a.teardown(); b.teardown();
}

TEST_CASE("Multi-layout: physMap covers entire union canvas without gaps") {
    GridLayout a(3, 2, 1), b(3, 2, 1);
    a.setup(); b.setup();

    PhysMap map_a, map_b;
    a.buildPhysMap(map_a);
    b.buildPhysMap(map_b);

    const uint16_t W = 6, H = 2;
    PhysMap composed;
    composed.resize(map_a.physCount() + map_b.physCount());

    for (uint32_t p = 0; p < map_a.physCount(); ++p) {
        Coord3D local = index_to_coords(map_a.at(p), 3, 2);
        composed.set(p, coords_to_index(local, W, H));
    }
    for (uint32_t p = 0; p < map_b.physCount(); ++p) {
        Coord3D local = index_to_coords(map_b.at(p), 3, 2);
        Coord3D global = { (uint16_t)(local.x + 3), local.y, local.z };
        composed.set(map_a.physCount() + p, coords_to_index(global, W, H));
    }

    // All 12 virtual cells in the 6x2 canvas should appear exactly once
    std::vector<bool> seen((size_t)W * H, false);
    for (uint32_t p = 0; p < composed.physCount(); ++p) {
        uint32_t v = composed.at(p);
        CHECK(v < (uint32_t)W * H);
        CHECK(!seen[v]);  // no duplicates
        seen[v] = true;
    }
    for (bool s : seen) CHECK(s);  // no gaps

    a.teardown(); b.teardown();
}
