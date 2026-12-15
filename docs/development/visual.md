# The visual environment

## What it is

`abyss-visual` is a native window (Win32 + GDI) showing the cube, driven by the same
engine the solver uses. It is split into four layers:

| Layer | File | Responsibility |
|---|---|---|
| scene | `apps/visual/src/scene.cpp` | turns a `CubieCube` into 27 projected sticker quads |
| rasteriser | `apps/visual/src/renderer.cpp` | fills convex quads into an ARGB image with a z-buffer |
| shell | `apps/visual/src/application.cpp` | window, input, timers, GDI blit |
| session | `apps/visual/src/session.cpp` | cube state, history, solution playback, camera |

No cube mathematics lives in the visual app: colours come from `core::to_facelet`, and
state changes go through `Session::apply`, which calls the engine.

## Current projection

The viewer draws the classic isometric view (U on top, L left, F right), each face a
parallelogram subdivided into nine stickers in screen space, with a hairline inset
between stickers. It is exact by construction and can be tested pixel by pixel without
opening a window.

## Controls

| Key | Action |
|---|---|
| `U` `R` `F` `D` `L` `B` | quarter turn (Shift = counter-clockwise) |
| `C` | scramble (20 random moves) |
| `S` | solve with the two-phase solver |
| `P` | play/pause the solution |
| `Z` | undo the last move |
| `A` | reset to solved |
| Esc | quit |
| mouse drag / wheel | orbit / zoom the isometric view |

## Headless rendering

```bash
abyss-visual --render frame.ppm --scramble "R U F2" --size 640x480
abyss-visual --render state.ppm --state cx1:... --size 800x600
```

PPM (P6) output keeps the tool dependency-free; any image viewer or `PIL.Image.open`
reads it.

## Testing

`apps/visual/tests/test_renderer.cpp` renders without a window and checks that the
painted area is a plausible fraction of the frame, that rendering is deterministic, that
a different state produces a different image, that the palette is respected, that the
projection contains exactly 27 quads / 54 triangles, that PPM export writes a valid
header, and that the session's history and playback loop return the cube to solved.

## Why there is no Vulkan backend

The reference build environment has no Vulkan SDK, so a Vulkan renderer could not be
compiled or tested here - shipping an untested backend would be worse than shipping
none. The scene/rasteriser split is the seam where a GPU backend belongs: it consumes
the same `ScreenQuad` list that the software path rasterises.

## Roadmap

1. 3D camera (perspective projection, free rotation). The scene layer already produces
   camera-independent quads.
2. Search visualisation: IDA* bound growth, Kociemba phase transitions.
3. Experiment dashboard reading the SQLite store.
4. Optional Vulkan backend behind a CMake option, sharing the scene layer.
