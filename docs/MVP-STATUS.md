# imgcore / imgstudio — MVP status

This repository is a **runnable MVP** of the image-editing product described by
the software specification (see `docs/spec/`). The full spec describes a
Photoshop-class application — a headless C++ engine with a stable C ABI, a Qt 6
GUI, a Python binding, an out-of-process sandbox host, GPU compute, and a broad
codec/plugin surface — which is a multi-engineer, multi-year effort. This MVP
implements a faithful, working **slice** of that contract so the architecture is
real and exercisable end-to-end, and documents precisely where it stops.

## What is implemented ✅

**Engine (`imgcore`, C++ behind the spec's C ABI)**
- ABI conventions (spec §3): `img_result_t` on every fallible call `[API-001]`;
  no exceptions across the boundary `[API-002]`; opaque handles `[API-003]`;
  runtime version query `[API-004]`; growable structs via `struct_size`
  `[API-005]`; thread-local last-error.
- Engine lifecycle: `img_init` / `img_shutdown`, `img_context_*`.
- Tiled float pixel buffer (spec §5): fixed 256px tiles, RGBA-F32,
  premultiplied, **scene-linear** working space; zero-copy `lock_tile` returning
  a pointer directly into the tile store `[API-010]`; bulk `read_region` /
  `write_region`; `create_from_buffer` ingestion.
- Documents & layers (spec §4): create/open/save; canvas size; raster layers
  with visibility, opacity, blend mode, lock, reorder, duplicate, delete;
  layer-stack introspection.
- **All 16 blend modes** from the spec enum: Normal, Multiply, Screen, Overlay,
  Darken, Lighten, Color-Dodge, Color-Burn, Hard-Light, Soft-Light, Difference,
  Exclusion, and the four non-separable HSL modes (Hue, Saturation, Color,
  Luminosity) — implemented with the W3C compositing formulation.
- Adjustment layers: Exposure (stops), Levels/Curves (brightness+contrast),
  Hue/Saturation (saturation + lightness), applied non-destructively to the
  accumulated backdrop.
- Layer-stack composite / flatten (spec §4 DAG evaluator, evaluated eagerly).
- Color profiles: built-in profile handles + linear/sRGB transfer functions used
  on PNG import/export.
- PNG codec via libpng (spec §7): 8/16-bit, palette/gray expansion, alpha,
  sRGB↔linear on the boundary.
- Async ABI shape (`img_future_*`) preserved `[API-006]` (MVP runs synchronously).

**Application (`imgstudio`)** — CLI reference app (see "Deviations" re: Qt):
`info` and `compose` (load layers, per-layer blend/opacity, flatten, save).

**Python binding (`imgcore-py`)** — `ctypes` wrapper exposing
`Engine/Context/Document/Layer/Image` with a Pythonic API + example.

**Tests (`tests/`)** — C++ unit/integration tests (37 checks) and a Python
binding test, both wired into CTest. Coverage: version, error channel, tile
read/write across tile boundaries, zero-copy lock, Normal/Multiply compositing,
opacity/visibility, exposure adjustment, PNG round-trip, layer-stack ops.

## What is deliberately NOT implemented (out of MVP scope) ⛔

- **Qt 6 GUI (spec §9).** Qt is unavailable in the build environment; the CLI
  `imgstudio` stands in as the reference front-end, driving the same engine API
  a GUI would. The library/GUI boundary the spec mandates is preserved.
- **GPU / RHI (Vulkan/Metal), work-stealing scheduler (spec §8, §14).** The MVP
  is single-threaded CPU. `enable_gpu` / `worker_thread_count` are accepted but
  ignored; futures complete synchronously.
- **Out-of-core tile paging / mmap scratch store (spec §8/§9).** Tiles are fully
  resident. The zero-copy lock contract is honoured; paging is not.
- **Sandbox host & plugin tiers (C ABI / Python / WASM) (spec §12).**
- **Codecs beyond PNG (spec §7):** JPEG/TIFF/WebP/EXR/RAW/PSD and the native
  document format are not implemented; the layered document is not persisted
  (save flattens to PNG).
- **Text, vector, brush, selection/mask engines; smart objects; groups
  (spec §4/§15–§18).** Layer kinds are declared in the ABI but rejected at
  create time with `IMG_ERR_UNSUPPORTED_FORMAT`.
- **Full ICC/LittleCMS + OCIO color management, soft-proofing (spec §5/§6).**
  Built-ins only; `img_color_profile_load` (ICC) returns unsupported.
- **History/undo, crash-recovery journal, EXIF/IPTC/XMP metadata (spec §13/§20/§21).**
- **Curves/hue rotation math** are approximated (documented inline in
  `compositor.cpp`).

## Fidelity notes

- Requirement IDs (`[API-NNN]`) in the headers and tests reference the spec's
  own normative identifiers so conformance can be tracked.
- Where the MVP narrows or substitutes a spec choice (e.g. F32 in place of the
  F16 working option, CLI in place of Qt), it is called out in the relevant
  header/source comment.

## Build & run

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure

# CLI
./build/imgstudio/imgstudio compose --out out.png \
    base.png over.png:blend=screen:opacity=0.7

# Python
python3 imgcore-py/examples/demo.py demo.png
```
