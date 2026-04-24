# XmasTreeLayout

`XmasTreeLayout` is a **Layout** module that maps a triangular Christmas-tree fixture to a sparse virtual grid. Row 0 (top) has 1 LED; each successive row adds 2 more, so row `r` has `2r+1` LEDs. Total physical LEDs: `height^2`. This layout demonstrates the 1:0 (NO_VIRT) path in `PhysMap` — most virtual cells have no physical LED.

## Purpose

Irregular shaped fixtures like Christmas trees cannot be expressed as a rectangular grid. With `XmasTreeLayout` any 2D effect renders on the full virtual canvas and tree LEDs light up only the cells that correspond to their triangular positions. A sweeping lines effect produces streaks that travel across the tree shape; a colour wave sweeps diagonally through the triangle.

## Controls

| Key | UI type | Min | Max | Default | Description |
|---|---|---|---|---|---|
| `height` | slider | 2 | 32 | 8 | Number of rows; total LEDs = height squared |

## Wiring

Add as a child of a `DriverLayer`:

```json
{ "type": "XmasTreeLayout", "id": "tree1", "parent_id": "driver1",
  "props": { "height": 10 } }
```

## Behaviour

- **Virtual grid:** `(2*height-1) x height x 1`. Default height=8 → 15 x 8 canvas with 120 virtual cells and 64 physical LEDs.
- **Row mapping:** row `r` has `2r+1` LEDs at virtual `x = height-1-r .. height-1+r`, `y = r`. Rows are centred horizontally.
- **Physical index order:** top row left-to-right, then next row, etc.
- **Sparse density:** for height=8 only 64 of 120 virtual cells have physical LEDs. The remaining 56 cells appear black in the preview; the WebGL point cloud renders only the lit positions.
- **onUpdate:** a `height` change triggers `onChildrenReady()` on the parent `DriverLayer` to rebuild the PhysMap.

## LED count formula

| height | LEDs | virtual grid |
|--------|------|-------------|
| 5 | 25 | 9 x 5 |
| 8 | 64 | 15 x 8 |
| 10 | 100 | 19 x 10 |
| 16 | 256 | 31 x 16 |

## Test coverage

See [Non-Rectangular Layouts](../../status/test-results.md#test_layoutscpp) — extent dimensions, physCount (height squared), apex at top-centre, row 1 three-cell span, bottom-row boundary indices, all-in-bounds guard.

## Source

- [src/modules/layouts/XmasTreeLayout.h](https://github.com/ewowi/projectMM/blob/main/src/modules/layouts/XmasTreeLayout.h)
- [tests/test_layouts.cpp](https://github.com/ewowi/projectMM/blob/main/tests/test_layouts.cpp)
