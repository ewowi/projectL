// Sprint 2 tests: PhysMap class, GridLayout::buildPhysMap, and DriverLayer PhysMap projection.
//
// Coverage:
//   PhysMap: resize, set, at, NO_VIRT sentinel, empty/clear, out-of-range safety
//   PhysMap: 1:0 (NO_VIRT slot), 1:1 identity, 1:1 shuffled, 1:N (shared virtual index)
//   GridLayout::buildPhysMap: straight grid (identity), serpentine grid
//   DriverLayer + GridLayout: output byte-identical to direct blend for identity mapping
//   DriverLayer + serpentine GridLayout: pixels correctly reordered in physical strip

#include <doctest/doctest.h>
#include "core/PhysMap.h"
#include "modules/layers/DriverLayer.h"
#include "modules/layers/EffectsLayer.h"
#include "modules/layouts/GridLayout.h"
#include "modules/effects/SineEffect.h"

// ---- PhysMap unit tests -------------------------------------------------------

TEST_CASE("PhysMap - default constructed is empty") {
    PhysMap m;
    CHECK(m.empty());
    CHECK(m.physCount() == 0);
}

TEST_CASE("PhysMap - resize initialises all slots to NO_VIRT") {
    PhysMap m;
    m.resize(4);
    CHECK(m.physCount() == 4);
    CHECK_FALSE(m.empty());
    for (uint32_t i = 0; i < 4; ++i)
        CHECK(m.at(i) == PhysMap::NO_VIRT);
}

TEST_CASE("PhysMap - set and at round-trip") {
    PhysMap m;
    m.resize(3);
    m.set(0, 7);
    m.set(1, 42);
    m.set(2, 0);
    CHECK(m.at(0) == 7u);
    CHECK(m.at(1) == 42u);
    CHECK(m.at(2) == 0u);
}

TEST_CASE("PhysMap - out-of-range at returns NO_VIRT") {
    PhysMap m;
    m.resize(2);
    CHECK(m.at(2) == PhysMap::NO_VIRT);
    CHECK(m.at(999) == PhysMap::NO_VIRT);
}

TEST_CASE("PhysMap - out-of-range set is a no-op") {
    PhysMap m;
    m.resize(2);
    m.set(5, 99);  // out of range
    CHECK(m.at(5) == PhysMap::NO_VIRT);
}

TEST_CASE("PhysMap - clear resets to empty") {
    PhysMap m;
    m.resize(4);
    m.set(0, 1);
    m.clear();
    CHECK(m.empty());
    CHECK(m.physCount() == 0);
}

TEST_CASE("PhysMap - resize again re-initialises") {
    PhysMap m;
    m.resize(3);
    m.set(0, 5);
    m.resize(3);  // same size, should reset
    CHECK(m.at(0) == PhysMap::NO_VIRT);
}

TEST_CASE("PhysMap - 1:0 mapping (NO_VIRT slot)") {
    PhysMap m;
    m.resize(4);
    m.set(0, 0);
    m.set(1, PhysMap::NO_VIRT);  // explicitly black
    m.set(2, 2);
    // slot 3 stays NO_VIRT (default)
    CHECK(m.at(0) == 0u);
    CHECK(m.at(1) == PhysMap::NO_VIRT);
    CHECK(m.at(2) == 2u);
    CHECK(m.at(3) == PhysMap::NO_VIRT);
}

TEST_CASE("PhysMap - 1:1 identity mapping") {
    PhysMap m;
    m.resize(5);
    for (uint32_t i = 0; i < 5; ++i) m.set(i, i);
    for (uint32_t i = 0; i < 5; ++i) CHECK(m.at(i) == i);
}

TEST_CASE("PhysMap - 1:1 shuffled mapping") {
    PhysMap m;
    m.resize(4);
    // Reverse order
    m.set(0, 3); m.set(1, 2); m.set(2, 1); m.set(3, 0);
    CHECK(m.at(0) == 3u);
    CHECK(m.at(1) == 2u);
    CHECK(m.at(2) == 1u);
    CHECK(m.at(3) == 0u);
}

TEST_CASE("PhysMap - 1:N mapping (shared virtual index)") {
    PhysMap m;
    m.resize(4);
    // Both physical LEDs 0 and 2 map to virtual index 7 (mirror effect).
    m.set(0, 7); m.set(1, 1); m.set(2, 7); m.set(3, 3);
    CHECK(m.at(0) == 7u);
    CHECK(m.at(2) == 7u);
    // Verify at least two physical slots share a virtual index.
    int sharedCount = 0;
    for (uint32_t p = 0; p < 4; ++p)
        if (m.at(p) == 7u) ++sharedCount;
    CHECK(sharedCount == 2);
}

// ---- GridLayout::buildPhysMap ------------------------------------------------

TEST_CASE("GridLayout buildPhysMap - straight 2x2 is identity") {
    GridLayout g(2, 2);
    g.setup();

    PhysMap m;
    g.buildPhysMap(m);

    REQUIRE(m.physCount() == 4u);
    // Straight: strip order == logical order.
    for (uint32_t p = 0; p < 4; ++p)
        CHECK(m.at(p) == p);

    g.teardown();
}

TEST_CASE("GridLayout buildPhysMap - straight 3x2 is identity") {
    GridLayout g(3, 2);
    g.setup();

    PhysMap m;
    g.buildPhysMap(m);

    REQUIRE(m.physCount() == 6u);
    for (uint32_t p = 0; p < 6; ++p)
        CHECK(m.at(p) == p);

    g.teardown();
}

TEST_CASE("GridLayout buildPhysMap - serpentine 4x2: row 0 forward, row 1 reversed") {
    GridLayout g(4, 2);
    g.setup();
    g.setControl("serpentine", 1.0f);  // toggle serpentine on

    PhysMap m;
    g.buildPhysMap(m);

    REQUIRE(m.physCount() == 8u);

    // Row 0 (y=0): strip 0..3 -> logical (0,0)..(3,0), i.e. 0..3 (identity).
    CHECK(m.at(0) == 0u);  // (0,0)
    CHECK(m.at(1) == 1u);  // (1,0)
    CHECK(m.at(2) == 2u);  // (2,0)
    CHECK(m.at(3) == 3u);  // (3,0)

    // Row 1 (y=1, serpentine): strip 4..7 -> logical (3,1),(2,1),(1,1),(0,1)
    // logical(x,y) = y*width + x = 1*4 + x = 4+x
    CHECK(m.at(4) == 7u);  // (3,1) -> logical 4+3=7
    CHECK(m.at(5) == 6u);  // (2,1) -> logical 4+2=6
    CHECK(m.at(6) == 5u);  // (1,1) -> logical 4+1=5
    CHECK(m.at(7) == 4u);  // (0,1) -> logical 4+0=4

    g.teardown();
}

TEST_CASE("GridLayout buildPhysMap - straight same as buildMappings identity") {
    // For a straight grid, buildPhysMap should produce an identity mapping.
    GridLayout g(3, 3, 2);
    g.setup();

    PhysMap m;
    g.buildPhysMap(m);

    REQUIRE(m.physCount() == 18u);
    for (uint32_t p = 0; p < 18u; ++p)
        CHECK(m.at(p) == p);

    g.teardown();
}

// ---- DriverLayer + PhysMap: regression and projection tests ------------------

TEST_CASE("DriverLayer with straight GridLayout: output byte-identical to no-layout blend") {
    // Build two identical pipelines: one with a GridLayout child, one without.
    // With identity PhysMap, outputs must be byte-identical.

    EffectsLayer eff1(4, 4);
    EffectsLayer eff2(4, 4);
    SineEffectModule sine1, sine2;
    sine1.setInput("layer", &eff1);
    sine2.setInput("layer", &eff2);

    // Pipeline A: no layout
    DriverLayer drvA(4, 4);
    drvA.addSource(&eff1);

    // Pipeline B: GridLayout child (straight, should be identity)
    DriverLayer drvB;
    GridLayout  grid(4, 4);

    eff1.setup(); sine1.setup(); drvA.setup();
    eff2.setup(); sine2.setup();
    grid.setup();
    drvB.addSource(&eff2);
    drvB.setup();
    // Manually wire grid as child (simulates ModuleManager wiring).
    drvB.addChild(&grid);
    drvB.onChildrenReady();
    grid.setLayoutParent(&drvB);

    // Run identical inputs through both pipelines.
    sine1.loop(); eff1.publish();
    sine2.loop(); eff2.publish();
    drvA.loop();
    drvB.loop();

    Channel* chA = drvA.readyChannel();
    Channel* chB = drvB.readyChannel();
    REQUIRE(chA != nullptr);
    REQUIRE(chB != nullptr);
    REQUIRE(chA->pixels != nullptr);
    REQUIRE(chB->pixels != nullptr);

    // Both channels must have the same pixel count.
    CHECK(chA->size() == chB->size());

    // Byte-identical output.
    for (uint32_t i = 0; i < chA->size(); ++i) {
        CHECK(chA->pixels[i].r == chB->pixels[i].r);
        CHECK(chA->pixels[i].g == chB->pixels[i].g);
        CHECK(chA->pixels[i].b == chB->pixels[i].b);
    }

    sine1.teardown(); eff1.teardown(); drvA.teardown();
    sine2.teardown(); eff2.teardown(); grid.teardown(); drvB.teardown();
}

TEST_CASE("DriverLayer with serpentine GridLayout: physical pixel at strip 4 matches logical (3,1)") {
    // 4x2 serpentine: row 1 runs right-to-left.
    // Physical strip position 4 should hold the pixel that was at logical (3,1).

    EffectsLayer eff(4, 2);
    SineEffectModule sine;
    sine.setInput("layer", &eff);

    DriverLayer drv;
    GridLayout  grid(4, 2);

    eff.setup(); sine.setup();
    grid.setup();
    grid.setControl("serpentine", 1.0f);
    drv.addSource(&eff);
    drv.setup();
    drv.addChild(&grid);
    drv.onChildrenReady();
    grid.setLayoutParent(&drv);

    sine.loop(); eff.publish(); drv.loop();

    Channel* ch = drv.readyChannel();
    REQUIRE(ch != nullptr);
    REQUIRE(ch->size() == 8u);

    // In the virtual blend, logical pixel (3,1) is at index 1*4+3 = 7.
    // After serpentine PhysMap: physical strip 4 -> logical 7.
    // Verify by reading EffectsLayer's published buffer.
    Channel* effCh = eff.readyChannel();
    REQUIRE(effCh != nullptr);
    // Virtual pixel at logical index 7 should appear at physical strip 4.
    CHECK(ch->pixels[4].r == effCh->pixels[7].r);
    CHECK(ch->pixels[4].g == effCh->pixels[7].g);
    CHECK(ch->pixels[4].b == effCh->pixels[7].b);

    // Conversely, physical strip 7 -> logical 4 (pixel (0,1) in serpentine).
    CHECK(ch->pixels[7].r == effCh->pixels[4].r);
    CHECK(ch->pixels[7].g == effCh->pixels[4].g);
    CHECK(ch->pixels[7].b == effCh->pixels[4].b);

    sine.teardown(); eff.teardown(); grid.teardown(); drv.teardown();
}

TEST_CASE("DriverLayer without Layout still produces output (identity path)") {
    EffectsLayer eff(4, 4);
    SineEffectModule sine;
    sine.setInput("layer", &eff);
    DriverLayer drv(4, 4);
    drv.addSource(&eff);

    eff.setup(); sine.setup(); drv.setup();
    sine.loop(); eff.publish(); drv.loop();

    Channel* ch = drv.readyChannel();
    REQUIRE(ch != nullptr);
    CHECK(ch->size() == 16u);

    uint32_t total = 0;
    for (uint32_t i = 0; i < ch->size(); ++i)
        total += ch->pixels[i].r + ch->pixels[i].g + ch->pixels[i].b;
    CHECK(total > 0);  // sine produces non-zero pixels

    sine.teardown(); eff.teardown(); drv.teardown();
}
