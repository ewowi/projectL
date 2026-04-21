#include <doctest/doctest.h>
#include "modules/layers/EffectsLayer.h"
#include "modules/effects/GameOfLifeEffect.h"
#include "modules/effects/NoiseEffect2D.h"
#include "modules/effects/DistortionWaves2DEffect.h"

// ---------------------------------------------------------------------------
// GameOfLifeEffect
// ---------------------------------------------------------------------------

TEST_CASE("GameOfLifeEffect - glider moves (+1,+1) after 4 generations") {
    // Standard Conway glider placed at top-left of a 10x10 grid (no wraparound).
    //   . X .       (1,0)
    //   . . X       (2,1)
    //   X X X       (0,2)(1,2)(2,2)
    // After 4 generations the glider should have moved by (+1,+1):
    //   . . .
    //   . . X       (2,1)
    //   . . . X     (3,2)
    //   . X X X     (1,3)(2,3)(3,3)
    //   . . X .     wait — actually (2,3) not (1,3)... see below
    // Verified manually: Gen4 = {(2,1),(3,2),(1,3),(2,3),(3,3)}, count=5.
    EffectsLayer layer(10, 10);
    GameOfLifeEffect effect;
    effect.setInput("layer", &layer);
    layer.setup();
    effect.setup();

    // Set glider pattern using the test helper.
    // clang-format off
    const uint8_t pat[3][3] = {
        {0, 1, 0},
        {0, 0, 1},
        {1, 1, 1},
    };
    // clang-format on
    effect.setPattern(reinterpret_cast<const uint8_t*>(pat), 3, 3);
    CHECK(effect.liveCount() == 5);

    for (int i = 0; i < 4; ++i)
        effect.stepGeneration();

    CHECK(effect.liveCount() == 5);

    // Gen 4 expected live cells: (2,1),(3,2),(1,3),(2,3),(3,3)
    CHECK(effect.getCell(2, 1) == 1);
    CHECK(effect.getCell(3, 2) == 1);
    CHECK(effect.getCell(1, 3) == 1);
    CHECK(effect.getCell(2, 3) == 1);
    CHECK(effect.getCell(3, 3) == 1);

    // Cells that should be dead
    CHECK(effect.getCell(0, 0) == 0);
    CHECK(effect.getCell(1, 0) == 0);
    CHECK(effect.getCell(2, 0) == 0);

    effect.teardown();
    layer.teardown();
}

TEST_CASE("GameOfLifeEffect - extinction triggers re-seed") {
    // A 2x2 all-alive block is stable (no extinction/stasis reset from stasis,
    // but we can construct a pattern that dies out and verify re-seed occurs).
    // A single live cell has 0 neighbours -> dies -> alive==0 -> re-seed.
    EffectsLayer layer(8, 8);
    GameOfLifeEffect effect;
    effect.setInput("layer", &layer);
    layer.setup();
    effect.setup();

    const uint8_t single[1][1] = {{1}};
    effect.setPattern(reinterpret_cast<const uint8_t*>(single), 1, 1);
    CHECK(effect.liveCount() == 1);

    // loop() internally calls stepGeneration and re-seeds on extinction.
    effect.loop();
    layer.publish();

    // After re-seed the grid should be non-empty.
    CHECK(effect.liveCount() > 0);

    effect.teardown();
    layer.teardown();
}

TEST_CASE("GameOfLifeEffect - renders non-zero pixels after loop") {
    EffectsLayer layer(8, 8);
    GameOfLifeEffect effect;
    effect.setInput("layer", &layer);
    layer.setup();
    effect.setup();

    for (int i = 0; i < 3; ++i) {
        effect.loop();
        layer.publish();
    }

    Channel* ch = layer.readyChannel();
    REQUIRE(ch != nullptr);
    CHECK(ch->checksum() != 0);

    effect.teardown();
    layer.teardown();
}

// ---------------------------------------------------------------------------
// NoiseEffect2D
// ---------------------------------------------------------------------------

TEST_CASE("NoiseEffect2D - renders non-zero pixels") {
    EffectsLayer layer(8, 8);
    NoiseEffect2D effect;
    effect.setInput("layer", &layer);
    layer.setup();
    effect.setup();

    effect.loop();
    layer.publish();

    Channel* ch = layer.readyChannel();
    REQUIRE(ch != nullptr);
    CHECK(ch->checksum() != 0);

    effect.teardown();
    layer.teardown();
}

TEST_CASE("NoiseEffect2D - output varies with position (scale>0 produces spatial variation)") {
    // Run twice with the same wall-clock offset: pixels should not all be identical,
    // i.e. there is spatial variation across the grid.
    EffectsLayer layer(8, 8);
    NoiseEffect2D effect;
    effect.setInput("layer", &layer);
    layer.setup();
    effect.setup();

    effect.loop();
    layer.publish();

    Channel* ch = layer.readyChannel();
    REQUIRE(ch != nullptr);

    // Check that not all pixels are the same colour.
    const RGB* px = ch->pixels;
    bool varied = false;
    for (int i = 1; i < 64; ++i) {
        if (px[i].r != px[0].r || px[i].g != px[0].g || px[i].b != px[0].b) {
            varied = true;
            break;
        }
    }
    CHECK(varied);

    effect.teardown();
    layer.teardown();
}

// ---------------------------------------------------------------------------
// DistortionWaves2DEffect
// ---------------------------------------------------------------------------

TEST_CASE("DistortionWaves2DEffect - renders non-zero pixels") {
    EffectsLayer layer(8, 8);
    DistortionWaves2DEffect effect;
    effect.setInput("layer", &layer);
    layer.setup();
    effect.setup();

    effect.loop();
    layer.publish();

    Channel* ch = layer.readyChannel();
    REQUIRE(ch != nullptr);
    CHECK(ch->checksum() != 0);

    effect.teardown();
    layer.teardown();
}

TEST_CASE("DistortionWaves2DEffect - spatial variation across pixels") {
    EffectsLayer layer(8, 8);
    DistortionWaves2DEffect effect;
    effect.setInput("layer", &layer);
    layer.setup();
    effect.setup();

    effect.loop();
    layer.publish();

    Channel* ch = layer.readyChannel();
    REQUIRE(ch != nullptr);

    const RGB* px = ch->pixels;
    bool varied = false;
    for (int i = 1; i < 64; ++i) {
        if (px[i].r != px[0].r || px[i].g != px[0].g || px[i].b != px[0].b) {
            varied = true;
            break;
        }
    }
    CHECK(varied);

    effect.teardown();
    layer.teardown();
}
