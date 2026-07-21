# photoshopapp — imgcore / imgstudio

A reference implementation of the **imgcore / imgstudio** software
specification: a headless image-editing engine (`imgcore`) exposed through a
stable, versioned **C ABI**, with a CLI reference application (`imgstudio`) and
a Python binding (`imgcore-py`).

The specification describes a Photoshop-class product (tiled float engine, DAG
compositor, color management, GPU RHI, Qt GUI, sandbox host, plugin tiers,
broad codec support). This repository implements a **faithful, runnable MVP**
of that contract. See **[`docs/MVP-STATUS.md`](docs/MVP-STATUS.md)** for exactly
what is and isn't implemented, and **[`docs/spec/`](docs/spec/)** for the
specification chapters this code realizes.

## What works today

- **imgcore engine** — tiled (256px) RGBA-F32 premultiplied **linear** buffers;
  zero-copy tile access; documents & raster/adjustment layers; **all 16 blend
  modes**; Exposure / Levels / Hue-Saturation adjustments; layer-stack
  compositing/flatten; PNG import/export (libpng); the spec's C ABI conventions
  (result codes, opaque handles, versioning, growable structs, futures).
- **imgstudio CLI** — compose layered images with per-layer blend mode & opacity.
- **imgcore-py** — a `ctypes` binding with a Pythonic `Engine/Document/Layer/Image` API.
- **Tests** — C++ (37 checks) + Python, via CTest.

## Repository layout (per spec §2)

```
imgcore/           C++ engine + public C ABI headers (include/imgcore/*.h)
imgcore-py/        Python (ctypes) binding + examples
imgstudio/         CLI reference application (Qt6 GUI substitute in the MVP)
tests/             C++ and Python tests
docs/              spec chapters + MVP status
```

## Build

Requires a C++17 compiler, CMake ≥ 3.16, and **libpng + zlib** (dev headers).

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

This builds `libimgcore.so`, the `imgstudio` CLI, and the test binaries.

## Usage

### CLI

```sh
# inspect an image
./build/imgstudio/imgstudio info photo.png

# composite a stack: bottom-to-top, each layer LAYER[:blend=MODE][:opacity=0..1]
./build/imgstudio/imgstudio compose --out result.png \
    background.png \
    texture.png:blend=multiply \
    glow.png:blend=screen:opacity=0.7

# blend modes: normal multiply screen overlay darken lighten color-dodge
#              color-burn hard-light soft-light difference exclusion
#              hue saturation color luminosity
```

### Python

```python
import imgcore

with imgcore.Engine() as eng:
    ctx = eng.context()
    doc = ctx.create_document(512, 512)

    bg = doc.add_layer("background")
    bg.image.fill(0.05, 0.08, 0.15, 1.0)      # linear RGBA

    glow = doc.add_layer("glow")
    glow.image.fill(0.7, 0.4, 0.2, 1.0)
    glow.blend_mode = imgcore.BLEND_SCREEN
    glow.opacity = 0.7

    exposure = doc.add_adjustment("exposure")  # non-destructive
    exposure.configure_exposure(0.5)           # +0.5 stops

    doc.save("out.png")
```

### C

```c
#include "imgcore.h"

img_init_options_t opt = { .struct_size = sizeof(opt) };
img_init(&opt);

img_context_t* ctx; img_context_create(&ctx);
img_document_t* doc; img_document_create(ctx, 512, 512, NULL, &doc);

img_layer_t* layer; img_layer_create(doc, IMG_LAYER_RASTER, "bg", &layer);
img_image_t* img;   img_layer_get_image(layer, &img);
img_image_fill(img, 0.2f, 0.4f, 0.8f, 1.0f);

img_document_save(doc, "out.png", NULL);
img_context_release(ctx);
img_shutdown();
```

## License

See the specification and repository owner for licensing terms.
