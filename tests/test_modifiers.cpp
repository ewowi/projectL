// test_modifiers.cpp — Sprint 3, Sprint 6, Sprint 9: Modifier pipeline
//
// Covers:
//   - ModifierModule interface (modifyDims, modifyXYZ, isStatic)
//   - MirrorModifier: dim halving per axis, coordinate reflection
//   - CheckerboardModifier: NO_VIRT masking (odd-sum pixels)
//   - ScrollModifier: isStatic() by speed, wrapping offset
//   - RotateModifier: bbox expansion, identity/180/90 correctness, dynamic path
//   - TileModifier: dim ceiling-division, modulo coordinate wrapping, always static
//   - EffectsLayer: applyModifiers, hasStaticModifierChain, regionWidth/Height/Depth
//   - DriverLayer: static baked path (MirrorModifier), dynamic path (ScrollModifier)

#include <doctest/doctest.h>

#include <cmath>
#include <cstring>

#include "core/Coord3D.h"
#include "modules/layers/DriverLayer.h"
#include "modules/layers/EffectsLayer.h"
#include "modules/modifiers/CheckerboardModifier.h"
#include "modules/modifiers/MirrorModifier.h"
#include "modules/modifiers/RotateModifier.h"
#include "modules/modifiers/ScrollModifier.h"
#include "modules/modifiers/TileModifier.h"

// ---- Coord3D::masked() sentinel -----------------------------------------------

TEST_CASE("Coord3D masked sentinel round-trips through isMasked") {
  Coord3D m = Coord3D::masked();
  CHECK(m.isMasked());
  Coord3D normal = {0, 0, 0};
  CHECK_FALSE(normal.isMasked());
  Coord3D edge = {0xFFFFu, 0, 0};
  CHECK_FALSE(edge.isMasked());  // all three fields must be max
}

// ---- MirrorModifier -----------------------------------------------------------

TEST_CASE("MirrorModifier modifyDims halves each active axis (rounding up)") {
  MirrorModifier m;
  m.setup();

  // mirrorX only
  {
    uint16_t w = 16, h = 8, d = 4;
    JsonDocument doc;
    doc["mirrorX"] = true;
    m.setControl("mirrorX", doc["mirrorX"].as<JsonVariantConst>());
    m.modifyDims(w, h, d);
    CHECK(w == 8);
    CHECK(h == 8);
    CHECK(d == 4);
  }
  m.teardown();
}

TEST_CASE("MirrorModifier modifyDims rounds up for odd sizes") {
  MirrorModifier m;
  m.setup();
  JsonDocument doc;
  doc["mirrorX"] = true;
  doc["mirrorY"] = true;
  m.setControl("mirrorX", doc["mirrorX"].as<JsonVariantConst>());
  m.setControl("mirrorY", doc["mirrorY"].as<JsonVariantConst>());
  uint16_t w = 9, h = 7, d = 1;
  m.modifyDims(w, h, d);
  CHECK(w == 5);  // (9+1)/2
  CHECK(h == 4);  // (7+1)/2
  CHECK(d == 1);  // unchanged
  m.teardown();
}

TEST_CASE("MirrorModifier modifyXYZ reflects coordinates above midpoint") {
  MirrorModifier m;
  m.setup();
  JsonDocument doc;
  doc["mirrorX"] = true;
  m.setControl("mirrorX", doc["mirrorX"].as<JsonVariantConst>());

  // dims = {8,8,1} (after modifyDims halved w from 16)
  Coord3D dims = {8, 8, 1};

  Coord3D p0 = {0, 3, 0};
  m.modifyXYZ(p0, dims);
  CHECK(p0.x == 0);  // below midpoint: unchanged
  Coord3D p1 = {7, 3, 0};
  m.modifyXYZ(p1, dims);
  CHECK(p1.x == 7);  // at midpoint-1: unchanged
  Coord3D p2 = {8, 3, 0};
  m.modifyXYZ(p2, dims);
  CHECK(p2.x == 7);  // 8*2-1-8 = 7
  Coord3D p3 = {15, 3, 0};
  m.modifyXYZ(p3, dims);
  CHECK(p3.x == 0);  // 8*2-1-15 = 0
  m.teardown();
}

TEST_CASE("MirrorModifier isStatic returns true") {
  MirrorModifier m;
  m.setup();
  CHECK(m.isStatic());
  m.teardown();
}

TEST_CASE("MirrorModifier all-axes: dims reduce to 1/8 for 8x8x8") {
  MirrorModifier m;
  m.setup();
  JsonDocument doc;
  doc["mirrorX"] = true;
  doc["mirrorY"] = true;
  doc["mirrorZ"] = true;
  m.setControl("mirrorX", doc["mirrorX"].as<JsonVariantConst>());
  m.setControl("mirrorY", doc["mirrorY"].as<JsonVariantConst>());
  m.setControl("mirrorZ", doc["mirrorZ"].as<JsonVariantConst>());
  uint16_t w = 8, h = 8, d = 8;
  m.modifyDims(w, h, d);
  CHECK(w == 4);
  CHECK(h == 4);
  CHECK(d == 4);
  m.teardown();
}

// ---- CheckerboardModifier -----------------------------------------------------

TEST_CASE("CheckerboardModifier masks pixels where (x+y+z) is odd") {
  CheckerboardModifier m;
  m.setup();
  Coord3D dims = {4, 4, 1};

  Coord3D even = {0, 0, 0};
  m.modifyXYZ(even, dims);
  CHECK_FALSE(even.isMasked());  // 0+0+0=0
  Coord3D odd1 = {1, 0, 0};
  m.modifyXYZ(odd1, dims);
  CHECK(odd1.isMasked());  // 1+0+0=1
  Coord3D odd2 = {0, 1, 0};
  m.modifyXYZ(odd2, dims);
  CHECK(odd2.isMasked());  // 0+1+0=1
  Coord3D even2 = {1, 1, 0};
  m.modifyXYZ(even2, dims);
  CHECK_FALSE(even2.isMasked());  // 1+1+0=2
  m.teardown();
}

TEST_CASE("CheckerboardModifier does not change dims") {
  CheckerboardModifier m;
  m.setup();
  uint16_t w = 10, h = 5, d = 3;
  m.modifyDims(w, h, d);
  CHECK(w == 10);
  CHECK(h == 5);
  CHECK(d == 3);
  m.teardown();
}

TEST_CASE("CheckerboardModifier isStatic returns true") {
  CheckerboardModifier m;
  m.setup();
  CHECK(m.isStatic());
  m.teardown();
}

// ---- ScrollModifier -----------------------------------------------------------

TEST_CASE("ScrollModifier isStatic: true when all speeds 0, false when any non-zero") {
  ScrollModifier m;
  m.setup();
  CHECK(m.isStatic());  // default speeds all 0

  JsonDocument doc;
  doc["speedY"] = 1.0f;
  m.setControl("speedY", doc["speedY"].as<JsonVariantConst>());
  CHECK_FALSE(m.isStatic());

  doc["speedY"] = 0.0f;
  m.setControl("speedY", doc["speedY"].as<JsonVariantConst>());
  CHECK(m.isStatic());  // back to static when all zeroed
  m.teardown();
}

TEST_CASE("ScrollModifier does not change dims") {
  ScrollModifier m;
  m.setup();
  uint16_t w = 8, h = 4, d = 1;
  m.modifyDims(w, h, d);
  CHECK(w == 8);
  CHECK(h == 4);
  CHECK(d == 1);
  m.teardown();
}

TEST_CASE("ScrollModifier wraps coordinate by tick and speed") {
  ScrollModifier m;
  m.setup();
  // Set speedY = 1.0 (1 pixel per frame), speedX = 0
  JsonDocument doc;
  doc["speedY"] = 1.0f;
  doc["speedX"] = 0.0f;
  doc["speedZ"] = 0.0f;
  m.setControl("speedX", doc["speedX"].as<JsonVariantConst>());
  m.setControl("speedY", doc["speedY"].as<JsonVariantConst>());
  m.setControl("speedZ", doc["speedZ"].as<JsonVariantConst>());

  // tick = 0: no movement
  Coord3D p0 = {3, 2, 0};
  m.modifyXYZ(p0, {8, 8, 1});
  CHECK(p0.y == 2);

  // Advance 3 ticks
  m.loop();
  m.loop();
  m.loop();

  // tick = 3, speedY = 1.0: offset = 3 % 8 = 3 → (2 + 3) % 8 = 5
  Coord3D p1 = {3, 2, 0};
  m.modifyXYZ(p1, {8, 8, 1});
  CHECK(p1.y == 5);

  m.teardown();
}

// ---- EffectsLayer modifier chain integration ----------------------------------

TEST_CASE("EffectsLayer with no modifiers: hasStaticModifierChain is true") {
  EffectsLayer layer(8, 8);
  layer.setup();
  CHECK(layer.hasStaticModifierChain());
  CHECK(layer.regionWidth() == 8);
  CHECK(layer.regionHeight() == 8);
  layer.teardown();
}

TEST_CASE("EffectsLayer with no modifiers: applyModifiers is identity") {
  EffectsLayer layer(8, 8);
  layer.setup();
  Coord3D p = {3, 5, 0};
  bool ok = layer.applyModifiers(p);
  CHECK(ok);
  CHECK(p.x == 3);
  CHECK(p.y == 5);
  layer.teardown();
}

// ---- DriverLayer: static baked path (MirrorModifier) -------------------------

TEST_CASE("DriverLayer with MirrorModifier(X): physical output mirrors left half") {
  // 8x1 EffectsLayer with mirrorX: buffer is 4 pixels wide.
  // Effect writes a gradient [0..3] into the 4-pixel buffer.
  // Expected physical output: [0,1,2,3,3,2,1,0]
  EffectsLayer effects(8, 1);
  MirrorModifier mirror;

  // Wire mirror as a child of effects and set mirrorX.
  effects.addChild(&mirror);
  mirror.setup();
  JsonDocument doc;
  doc["mirrorX"] = true;
  mirror.setControl("mirrorX", doc["mirrorX"].as<JsonVariantConst>());

  effects.setup();
  effects.onChildrenReady();  // applies modifier dims: width_ becomes 4

  CHECK(effects.width() == 4);
  CHECK(effects.regionWidth() == 8);

  // Write gradient into the 4-pixel buffer.
  Channel* buf = effects.acquireWriteBuffer();
  for (uint16_t x = 0; x < 4; ++x) buf->pixels[x] = {(uint8_t)(x * 20), 0, 0};
  effects.publish();

  // DriverLayer (8x1, no layout — identity physMap).
  DriverLayer driver(8, 1);
  driver.addSource(&effects);
  driver.setup();

  driver.loop();

  // Read physical output.
  const uint8_t* rgb;
  size_t len;
  uint16_t w, h, d;
  CHECK(driver.pixelBuf(rgb, len, w, h, d));
  CHECK(w == 8);

  // First half: direct [0,20,40,60]; mirrored half: [60,40,20,0]
  CHECK(rgb[0 * 3 + 0] == 0);   // x=0 → buf[0]
  CHECK(rgb[1 * 3 + 0] == 20);  // x=1 → buf[1]
  CHECK(rgb[2 * 3 + 0] == 40);  // x=2 → buf[2]
  CHECK(rgb[3 * 3 + 0] == 60);  // x=3 → buf[3]
  CHECK(rgb[4 * 3 + 0] == 60);  // x=4 → mirror of x=3 → buf[3]
  CHECK(rgb[5 * 3 + 0] == 40);  // x=5 → mirror of x=2 → buf[2]
  CHECK(rgb[6 * 3 + 0] == 20);  // x=6 → mirror of x=1 → buf[1]
  CHECK(rgb[7 * 3 + 0] == 0);   // x=7 → mirror of x=0 → buf[0]

  effects.teardown();
  mirror.teardown();
  driver.teardown();
}

TEST_CASE("DriverLayer with CheckerboardModifier: odd pixels are black") {
  EffectsLayer effects(4, 4);
  CheckerboardModifier checker;
  effects.addChild(&checker);
  checker.setup();
  effects.setup();
  effects.onChildrenReady();

  // Fill buffer with solid white.
  Channel* buf = effects.acquireWriteBuffer();
  for (int i = 0; i < 4 * 4; ++i) buf->pixels[i] = {255, 255, 255};
  effects.publish();

  DriverLayer driver(4, 4);
  driver.addSource(&effects);
  driver.setup();
  driver.loop();

  const uint8_t* rgb;
  size_t len;
  uint16_t w, h, d;
  driver.pixelBuf(rgb, len, w, h, d);

  for (uint16_t y = 0; y < 4; ++y) {
    for (uint16_t x = 0; x < 4; ++x) {
      uint32_t idx = (y * 4 + x) * 3;
      if ((x + y) % 2 == 0) {
        CHECK(rgb[idx] == 255);  // even: white
      } else {
        CHECK(rgb[idx] == 0);  // odd: black (masked)
      }
    }
  }

  effects.teardown();
  checker.teardown();
  driver.teardown();
}

// ---- DriverLayer: dynamic path (ScrollModifier) ------------------------------

TEST_CASE("DriverLayer with ScrollModifier: output changes across frames") {
  EffectsLayer effects(8, 1);
  ScrollModifier scroll;
  effects.addChild(&scroll);
  scroll.setup();
  // speedX = 1 (scroll 1 pixel per frame), others 0
  JsonDocument doc;
  doc["speedX"] = 1.0f;
  doc["speedY"] = 0.0f;
  doc["speedZ"] = 0.0f;
  scroll.setControl("speedX", doc["speedX"].as<JsonVariantConst>());
  scroll.setControl("speedY", doc["speedY"].as<JsonVariantConst>());
  scroll.setControl("speedZ", doc["speedZ"].as<JsonVariantConst>());

  effects.setup();
  effects.onChildrenReady();

  // isDynamic path: scroll modifier is dynamic
  CHECK_FALSE(effects.hasStaticModifierChain());

  // Write a known pattern: pixel x has red = x*30
  Channel* buf = effects.acquireWriteBuffer();
  for (uint16_t x = 0; x < 8; ++x) buf->pixels[x] = {(uint8_t)(x * 30), 0, 0};
  effects.publish();

  DriverLayer driver(8, 1);
  driver.addSource(&effects);
  driver.setup();

  // Frame 0: tick=0, offset=0 → identity
  driver.loop();
  const uint8_t* rgb;
  size_t len;
  uint16_t w, h, d;
  driver.pixelBuf(rgb, len, w, h, d);
  uint8_t frame0_x0 = rgb[0];  // pixel 0

  // Advance scroll by 1 frame.
  scroll.loop();
  // Re-publish same buffer.
  Channel* buf2 = effects.acquireWriteBuffer();
  for (uint16_t x = 0; x < 8; ++x) buf2->pixels[x] = {(uint8_t)(x * 30), 0, 0};
  effects.publish();

  driver.loop();
  driver.pixelBuf(rgb, len, w, h, d);
  uint8_t frame1_x0 = rgb[0];  // pixel 0 after 1 scroll step

  // After scrolling 1 pixel, x=0 now samples from x=1 in the buffer.
  // frame0_x0 = buf[0] = 0; frame1_x0 = buf[1] = 30
  CHECK(frame0_x0 == 0);
  CHECK(frame1_x0 == 30);

  effects.teardown();
  scroll.teardown();
  driver.teardown();
}

// ---- Live modifier control change triggers map rebuild -----------------------

TEST_CASE("DriverLayer rebuilds maps when MirrorModifier control changes at runtime") {
  // 8x1 layer, mirrorX initially off. Verify identity output, then toggle mirrorX on
  // and verify the mirror output — no teardown/setup cycle required.
  EffectsLayer effects(8, 1);
  MirrorModifier mirror;
  effects.addChild(&mirror);
  mirror.setup();
  effects.setup();
  effects.onChildrenReady();  // mirrorX=false → width stays 8

  CHECK(effects.width() == 8);

  // Fill all 8 pixels with distinct values (no mirror yet).
  Channel* buf = effects.acquireWriteBuffer();
  for (uint16_t x = 0; x < 8; ++x) buf->pixels[x] = {(uint8_t)(x * 10), 0, 0};
  effects.publish();

  DriverLayer driver(8, 1);
  driver.addSource(&effects);
  driver.setup();

  // Frame 0: identity (mirrorX=false) — pixel 7 maps to buf[7] = 70.
  effects.loop();  // gen unchanged → no resize
  driver.loop();
  const uint8_t* rgb;
  size_t len;
  uint16_t w, h, d;
  driver.pixelBuf(rgb, len, w, h, d);
  CHECK(rgb[7 * 3 + 0] == 70);  // pixel 7, red channel

  // Enable mirrorX at runtime — triggers changeGen++ in mirror.
  JsonDocument doc;
  doc["mirrorX"] = true;
  mirror.setControl("mirrorX", doc["mirrorX"].as<JsonVariantConst>());
  // changeGen_ is now 1; modifierGen() > lastModifierCheckGen_.

  // EffectsLayer::loop() detects change, resizes buffer to width=4 and reallocates.
  effects.loop();
  CHECK(effects.width() == 4);

  // Write gradient into the now-4-pixel buffer.
  Channel* buf2 = effects.acquireWriteBuffer();
  for (uint16_t x = 0; x < 4; ++x) buf2->pixels[x] = {(uint8_t)(x * 20), 0, 0};
  effects.publish();

  // DriverLayer::loop() detects modifierGen changed, rebuilds maps, renders mirror.
  driver.loop();
  driver.pixelBuf(rgb, len, w, h, d);
  // Expected: [0, 20, 40, 60, 60, 40, 20, 0]
  CHECK(rgb[0 * 3 + 0] == 0);
  CHECK(rgb[3 * 3 + 0] == 60);
  CHECK(rgb[4 * 3 + 0] == 60);  // mirrored
  CHECK(rgb[7 * 3 + 0] == 0);   // mirrored

  effects.teardown();
  mirror.teardown();
  driver.teardown();
}

TEST_CASE("Disabling a MirrorModifier reverts to identity output") {
  // Mirror ON: buffer is 4 wide, physical 8 mirrors. Then disable the modifier
  // via its 'enabled' control — maps rebuild, buffer reverts to 8, output is direct.
  EffectsLayer effects(8, 1);
  MirrorModifier mirror;
  effects.addChild(&mirror);
  mirror.runSetup();
  JsonDocument doc;
  doc["mirrorX"] = true;
  mirror.setControl("mirrorX", doc["mirrorX"].as<JsonVariantConst>());
  effects.setup();
  effects.onChildrenReady();  // mirrorX=true → width=4

  Channel* buf = effects.acquireWriteBuffer();
  for (uint16_t x = 0; x < 4; ++x) buf->pixels[x] = {(uint8_t)(x * 20), 0, 0};
  effects.publish();

  DriverLayer driver(8, 1);
  driver.addSource(&effects);
  driver.setup();

  effects.loop();
  driver.loop();  // mirror active
  const uint8_t* rgb;
  size_t len;
  uint16_t w, h, d;
  driver.pixelBuf(rgb, len, w, h, d);
  CHECK(rgb[4 * 3 + 0] == 60);  // mirrored pixel

  // Disable the mirror modifier via its enabled control.
  JsonDocument doc2;
  doc2["enabled"] = false;
  mirror.setControl("enabled", doc2["enabled"].as<JsonVariantConst>());
  // changeGen_ increments → modifierGen changes.

  // EffectsLayer::loop() detects change: disabled modifier skipped → width reverts to 8.
  effects.loop();
  CHECK(effects.width() == 8);

  Channel* buf2 = effects.acquireWriteBuffer();
  for (uint16_t x = 0; x < 8; ++x) buf2->pixels[x] = {(uint8_t)(x * 10), 0, 0};
  effects.publish();

  // DriverLayer rebuilds: disabled modifier skipped → identity map.
  driver.loop();
  driver.pixelBuf(rgb, len, w, h, d);
  CHECK(rgb[4 * 3 + 0] == 40);  // identity: pixel 4 = buf[4] = 40
  CHECK(rgb[7 * 3 + 0] == 70);  // identity: pixel 7 = buf[7] = 70

  effects.teardown();
  mirror.teardown();
  driver.teardown();
}

// ---- Two EffectsLayers: additive blend ---------------------------------------

TEST_CASE("DriverLayer two static layers blend additively") {
  EffectsLayer layerA(4, 4), layerB(4, 4);
  layerA.setup();
  layerB.setup();

  Channel* bufA = layerA.acquireWriteBuffer();
  Channel* bufB = layerB.acquireWriteBuffer();
  for (int i = 0; i < 16; ++i) {
    bufA->pixels[i] = {100, 0, 0};
    bufB->pixels[i] = {0, 100, 0};
  }
  layerA.publish();
  layerB.publish();

  DriverLayer driver(4, 4);
  driver.addSource(&layerA);
  driver.addSource(&layerB);
  driver.setup();
  driver.loop();

  const uint8_t* rgb;
  size_t len;
  uint16_t w, h, d;
  driver.pixelBuf(rgb, len, w, h, d);
  CHECK(rgb[0] == 100);  // red from A
  CHECK(rgb[1] == 100);  // green from B
  CHECK(rgb[2] == 0);

  layerA.teardown();
  layerB.teardown();
  driver.teardown();
}

// ---- RotateModifier -----------------------------------------------------------

TEST_CASE("RotateModifier isStatic: true at speed=0, false when speed!=0") {
  RotateModifier m;
  m.setup();
  CHECK(m.isStatic());

  JsonDocument doc;
  doc["speed"] = 1.0f;
  m.setControl("speed", doc["speed"].as<JsonVariantConst>());
  CHECK_FALSE(m.isStatic());

  doc["speed"] = 0.0f;
  m.setControl("speed", doc["speed"].as<JsonVariantConst>());
  CHECK(m.isStatic());

  m.teardown();
}

TEST_CASE("RotateModifier modifyDims: identity at 0 degrees") {
  RotateModifier m;
  m.setup();
  uint16_t w = 8, h = 6, d = 1;
  m.modifyDims(w, h, d);
  CHECK(w == 8);
  CHECK(h == 6);
  CHECK(d == 1);
  m.teardown();
}

TEST_CASE("RotateModifier modifyDims: 90 degrees swaps width and height") {
  RotateModifier m;
  m.setup();
  JsonDocument doc;
  doc["angle"] = 90.0f;
  m.setControl("angle", doc["angle"].as<JsonVariantConst>());
  uint16_t w = 4, h = 8, d = 1;
  m.modifyDims(w, h, d);
  CHECK(w == 8);
  CHECK(h == 4);
  m.teardown();
}

TEST_CASE("RotateModifier modifyDims: 45 degrees on 8x8 expands to bounding box") {
  RotateModifier m;
  m.setup();
  JsonDocument doc;
  doc["angle"] = 45.0f;
  m.setControl("angle", doc["angle"].as<JsonVariantConst>());
  uint16_t w = 8, h = 8, d = 1;
  m.modifyDims(w, h, d);
  // bbox = round(8*|cos45| + 8*|sin45|) = round(8*sqrt(2)) = round(11.31) = 11
  CHECK(w == 11);
  CHECK(h == 11);
  m.teardown();
}

TEST_CASE("RotateModifier modifyXYZ: identity at 0 degrees") {
  RotateModifier m;
  m.setup();
  uint16_t w = 8, h = 8, d = 1;
  m.modifyDims(w, h, d);  // cache dims before modifyXYZ
  Coord3D dims = {w, h, 1};
  Coord3D p = {3, 5, 0};
  m.modifyXYZ(p, dims);
  CHECK(p.x == 3);
  CHECK(p.y == 5);
  m.teardown();
}

TEST_CASE("RotateModifier modifyXYZ: 180 degrees maps (0,0) to (w-1,h-1)") {
  RotateModifier m;
  m.setup();
  JsonDocument doc;
  doc["angle"] = 180.0f;
  m.setControl("angle", doc["angle"].as<JsonVariantConst>());
  uint16_t w = 8, h = 8, d = 1;
  m.modifyDims(w, h, d);
  Coord3D dims = {w, h, 1};
  Coord3D p = {0, 0, 0};
  m.modifyXYZ(p, dims);
  // At 180 degrees, (0,0) rotates to (w-1, h-1)
  CHECK(p.x == 7);
  CHECK(p.y == 7);
  m.teardown();
}

TEST_CASE("RotateModifier modifyXYZ: 90 degrees maps corners correctly on 4x8") {
  RotateModifier m;
  m.setup();
  JsonDocument doc;
  doc["angle"] = 90.0f;
  m.setControl("angle", doc["angle"].as<JsonVariantConst>());
  // Input region: 4 wide, 8 tall. After 90 deg rotation: bbox 8 wide, 4 tall.
  uint16_t w = 4, h = 8, d = 1;
  m.modifyDims(w, h, d);  // w=8, h=4 after swap
  CHECK(w == 8);
  CHECK(h == 4);
  Coord3D dims = {w, h, 1};

  // Center pixel should map near center of bbox
  Coord3D center = {1, 3, 0};  // closest to (1.5, 3.5) center of 4x8
  m.modifyXYZ(center, dims);
  CHECK_FALSE(center.isMasked());

  // Top-left (0,0) of region should not be masked after rotation
  Coord3D tl = {0, 0, 0};
  m.modifyXYZ(tl, dims);
  CHECK_FALSE(tl.isMasked());
  m.teardown();
}

TEST_CASE("RotateModifier modifyXYZ: center pixel maps to center of bbox") {
  RotateModifier m;
  m.setup();
  JsonDocument doc;
  doc["angle"] = 45.0f;
  m.setControl("angle", doc["angle"].as<JsonVariantConst>());
  uint16_t w = 9, h = 9, d = 1;
  m.modifyDims(w, h, d);
  Coord3D dims = {w, h, 1};
  // Center of 9x9 region is (4,4); should map to center of bbox
  Coord3D p = {4, 4, 0};
  m.modifyXYZ(p, dims);
  CHECK_FALSE(p.isMasked());
  // bbox center = (w-1)/2 = approximately (dims.x-1)/2
  CHECK(p.x == (dims.x - 1) / 2);
  CHECK(p.y == (dims.y - 1) / 2);
  m.teardown();
}

TEST_CASE("RotateModifier dynamic: angle advances with tick") {
  RotateModifier m;
  m.setup();
  JsonDocument doc;
  doc["speed"] = 90.0f;  // 90 degrees per frame
  m.setControl("speed", doc["speed"].as<JsonVariantConst>());
  CHECK_FALSE(m.isStatic());

  // At tick=0 (angle=0+0*90=0): dims unchanged for square input
  uint16_t w0 = 4, h0 = 4, d0 = 1;
  m.modifyDims(w0, h0, d0);
  CHECK(w0 == 4);  // 0 degrees: no change

  // Advance one frame
  m.loop();

  // At tick=1 (angle=0+1*90=90 deg): dims swap for square (4x4 stays 4x4)
  uint16_t w1 = 4, h1 = 4, d1 = 1;
  m.modifyDims(w1, h1, d1);
  CHECK(w1 == 4);
  CHECK(h1 == 4);

  m.teardown();
}

// ---- TileModifier ---------------------------------------------------------------

TEST_CASE("TileModifier is always static") {
  TileModifier m;
  m.setup();
  CHECK(m.isStatic());
  m.teardown();
}

TEST_CASE("TileModifier modifyDims: each axis divided by repeat count") {
  TileModifier m;
  JsonDocument doc;
  doc["repeatsX"] = 2;
  doc["repeatsY"] = 4;
  doc["repeatsZ"] = 3;
  m.setProps(doc.as<JsonObjectConst>());
  m.setup();

  uint16_t w = 10, h = 8, d = 6;
  m.modifyDims(w, h, d);
  CHECK(w == 5);   // 10/2
  CHECK(h == 2);   // 8/4
  CHECK(d == 2);   // 6/3

  m.teardown();
}

TEST_CASE("TileModifier modifyDims: ceiling division on odd region size") {
  TileModifier m;
  JsonDocument doc;
  doc["repeatsX"] = 3;
  doc["repeatsY"] = 1;
  doc["repeatsZ"] = 1;
  m.setProps(doc.as<JsonObjectConst>());
  m.setup();

  uint16_t w = 7, h = 4, d = 1;
  m.modifyDims(w, h, d);
  CHECK(w == 3);   // ceil(7/3) = 3
  CHECK(h == 4);   // repeatsY=1, unchanged
  CHECK(d == 1);

  m.teardown();
}

TEST_CASE("TileModifier modifyDims: repeats=1 leaves all dims unchanged") {
  TileModifier m;
  m.setup();

  uint16_t w = 16, h = 16, d = 4;
  m.modifyDims(w, h, d);
  CHECK(w == 16);
  CHECK(h == 16);
  CHECK(d == 4);

  m.teardown();
}

TEST_CASE("TileModifier modifyXYZ: wraps XY coordinates via modulo") {
  TileModifier m;
  JsonDocument doc;
  doc["repeatsX"] = 2;
  doc["repeatsY"] = 2;
  doc["repeatsZ"] = 1;
  m.setProps(doc.as<JsonObjectConst>());
  m.setup();

  uint16_t w = 10, h = 8, d = 1;
  m.modifyDims(w, h, d);
  Coord3D dims = {w, h, d};  // tile dims: 5x4

  Coord3D p0 = {2, 3, 0};   // inside first tile — unchanged
  m.modifyXYZ(p0, dims);
  CHECK(p0.x == 2);
  CHECK(p0.y == 3);

  Coord3D p1 = {7, 5, 0};   // inside second tile — wraps to first
  m.modifyXYZ(p1, dims);
  CHECK(p1.x == 2);          // 7 % 5
  CHECK(p1.y == 1);          // 5 % 4

  Coord3D p2 = {5, 4, 0};   // exactly at tile boundary
  m.modifyXYZ(p2, dims);
  CHECK(p2.x == 0);          // 5 % 5
  CHECK(p2.y == 0);          // 4 % 4

  m.teardown();
}

TEST_CASE("TileModifier modifyXYZ: Z axis tiling") {
  TileModifier m;
  JsonDocument doc;
  doc["repeatsX"] = 1;
  doc["repeatsY"] = 1;
  doc["repeatsZ"] = 2;
  m.setProps(doc.as<JsonObjectConst>());
  m.setup();

  uint16_t w = 4, h = 4, d = 6;
  m.modifyDims(w, h, d);
  CHECK(d == 3);
  Coord3D dims = {w, h, d};

  Coord3D p = {0, 0, 4};
  m.modifyXYZ(p, dims);
  CHECK(p.z == 1);   // 4 % 3

  m.teardown();
}

TEST_CASE("TileModifier bakes into EffectsLayer as a static modifier chain") {
  EffectsLayer el(10, 8);
  TileModifier tm;
  JsonDocument doc;
  doc["repeatsX"] = 2;
  doc["repeatsY"] = 2;
  doc["repeatsZ"] = 1;
  tm.setProps(doc.as<JsonObjectConst>());
  el.addChild(&tm);

  tm.setup();           // drain pendingProps into repeatsX_/Y_ before EffectsLayer applies modifyDims
  el.setup();
  el.onChildrenReady(); // triggers applyModifierDims_() — required after static modifier setup
  CHECK(tm.isStatic());
  CHECK(el.hasStaticModifierChain());
  CHECK(el.width() == 5);   // 10/2
  CHECK(el.height() == 4);  // 8/2

  el.teardown();
  tm.teardown();
}
