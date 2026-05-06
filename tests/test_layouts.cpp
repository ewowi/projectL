// Tests for layout classes: RingLayout, WheelLayout, XmasTreeLayout, and multi-layout
// PhysMap composition. Verifies extent(), physCount, landmark virtual-index mappings,
// and the union bounding-box algorithm used by DriverLayer::onChildrenReady().

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>

#include "core/PhysMap.h"
#include "modules/layouts/GridLayout.h"
#include "modules/layouts/RingLayout.h"
#include "modules/layouts/WheelLayout.h"
#include "modules/layouts/XmasTreeLayout.h"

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
    if (std::find(seen.begin(), seen.end(), v) == seen.end()) seen.push_back(v);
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

// ---- XmasTreeLayout (3D cone) ----

TEST_CASE("XmasTreeLayout - extent is (2h-1) x h x (2h-1)") {
  XmasTreeLayout tree;
  tree.setup();  // default height=12 → 23×12×23
  uint16_t w = 0, h = 0, d = 0;
  tree.extent(w, h, d);
  CHECK(w == 23);
  CHECK(h == 12);
  CHECK(d == 23);
  tree.teardown();
}

TEST_CASE("XmasTreeLayout - depth equals width (square footprint)") {
  XmasTreeLayout tree;
  tree.setup();
  uint16_t w = 0, h = 0, d = 0;
  tree.extent(w, h, d);
  CHECK(d == w);
  tree.teardown();
}

TEST_CASE("XmasTreeLayout - physCount equals strings * ledsPerString") {
  XmasTreeLayout tree;
  tree.setup();  // default: 1 string * 50 LEDs = 50
  PhysMap map;
  tree.buildPhysMap(map);
  CHECK(map.physCount() == 50u);
  tree.teardown();
}

TEST_CASE("XmasTreeLayout - first LED maps to bottom layer (y=0)") {
  XmasTreeLayout tree;
  tree.setup();  // default height=12, vw=23, vh=12
  PhysMap map;
  tree.buildPhysMap(map);
  uint16_t vw = 23, vh = 12;
  Coord3D c = index_to_coords(map.at(0), vw, vh);
  CHECK(c.y == 0);
  tree.teardown();
}

TEST_CASE("XmasTreeLayout - last LED maps to tip at centre top (y=height-1, x=cx, z=cz)") {
  XmasTreeLayout tree;
  tree.setup();  // height=12, cx=cz=11, last LED = index 49
  PhysMap map;
  tree.buildPhysMap(map);
  uint16_t vw = 23, vh = 12;
  Coord3D c = index_to_coords(map.at(49), vw, vh);
  CHECK(c.y == 11);  // top layer
  CHECK(c.x == 11);  // centre x
  CHECK(c.z == 11);  // centre z
  tree.teardown();
}

TEST_CASE("XmasTreeLayout - all virtual indices within 3D grid bounds") {
  XmasTreeLayout tree;
  tree.setup();  // height=12, vw=vd=23, vh=12
  PhysMap map;
  tree.buildPhysMap(map);
  uint32_t vw = 23, vh = 12, vd = 23;
  uint32_t grid_size = vw * vh * vd;
  for (uint32_t i = 0; i < map.physCount(); ++i) {
    CHECK(map.at(i) < grid_size);
  }
  tree.teardown();
}

TEST_CASE("XmasTreeLayout - two strings produce double the LED count") {
  XmasTreeLayout tree;
  tree.setup();
  tree.setControl("strings", 2.0f);  // update after setup registers the control
  PhysMap map;
  tree.buildPhysMap(map);
  CHECK(map.physCount() == 100u);  // 2 * 50
  tree.teardown();
}

// ---- Multi-layout: PhysMap composition (replicates DriverLayer::onChildrenReady()) ----

TEST_CASE("Multi-layout: two offset GridLayouts produce union bounding box") {
  GridLayout a(4, 2, 1), b(4, 2, 1);
  a.setup();
  b.setup();

  uint16_t aw, ah, ad, bw, bh, bd;
  a.extent(aw, ah, ad);
  b.extent(bw, bh, bd);

  // Offsets: a at (0,0,0), b at (4,0,0)
  const uint32_t W = std::max(0u + aw, 4u + bw);
  const uint32_t H = std::max(0u + ah, 0u + bh);

  CHECK(W == 8u);
  CHECK(H == 2u);

  a.teardown();
  b.teardown();
}

TEST_CASE("Multi-layout: composed PhysMap routes each sub-layout to its virtual sub-region") {
  GridLayout a(4, 2, 1), b(4, 2, 1);
  a.setup();
  b.setup();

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
    Coord3D global = {(uint16_t)(local.x + ox_b), local.y, local.z};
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

  a.teardown();
  b.teardown();
}

TEST_CASE("Multi-layout: physMap covers entire union canvas without gaps") {
  GridLayout a(3, 2, 1), b(3, 2, 1);
  a.setup();
  b.setup();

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
    Coord3D global = {(uint16_t)(local.x + 3), local.y, local.z};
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

  a.teardown();
  b.teardown();
}

// ---- GridLayout: onUpdate dimension validation ----

TEST_CASE("GridLayout - growing dimensions updates mappingCount") {
  GridLayout g;
  g.setup();  // defaults: 10x10x1 = 100 pixels
  CHECK(g.mappingCount() == 100u);

  g.setControl("width", 16.0f);
  CHECK(g.mappingCount() == 160u);  // 16x10x1

  g.setControl("height", 16.0f);
  CHECK(g.mappingCount() == 256u);  // 16x16x1

  g.teardown();
}

TEST_CASE("GridLayout - shrinking dimensions updates mappingCount") {
  GridLayout g(32, 32, 1);
  g.setup();
  CHECK(g.mappingCount() == 1024u);

  g.setControl("width", 8.0f);
  CHECK(g.mappingCount() == 256u);  // 8x32x1

  g.setControl("height", 8.0f);
  CHECK(g.mappingCount() == 64u);  // 8x8x1

  g.teardown();
}

TEST_CASE("GridLayout - healthReport reflects current dimensions after resize") {
  GridLayout g;
  g.setup();  // 10x10x1
  g.setControl("width", 20.0f);
  g.setControl("height", 15.0f);

  char buf[128];
  g.healthReport(buf, sizeof(buf));
  CHECK(std::string(buf).find("width=20") != std::string::npos);
  CHECK(std::string(buf).find("height=15") != std::string::npos);

  g.teardown();
}
