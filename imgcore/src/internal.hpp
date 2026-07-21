// ============================================================================
// internal.hpp -- Private engine types shared across imgcore translation units.
// Not part of the public ABI. Corresponds to the imgcore internal modules
// listed in spec Section 2 (Document/Graph, Tile Store, Color Engine, ...),
// implemented at MVP fidelity.
// ============================================================================
#pragma once
#include "imgcore.h"

#include <cstdint>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>
#include <memory>
#include <algorithm>

namespace imgcore {

// ---- Last-error (thread-local) --------------------------------------- [API-002]
void set_last_error(img_result_t code, const std::string& msg);
img_result_t last_error_code();
const std::string& last_error_message();

// Convenience: record and return in one step.
inline img_result_t fail(img_result_t code, const std::string& msg) {
  set_last_error(code, msg);
  return code;
}
inline img_result_t ok() { set_last_error(IMG_OK, ""); return IMG_OK; }

// ---- Color transfer functions (spec Section 5: linear working space) -------
// The working buffer is scene-linear. Import from / export to sRGB display.
inline float srgb_to_linear(float c) {
  return (c <= 0.04045f) ? (c / 12.92f)
                         : std::pow((c + 0.055f) / 1.055f, 2.4f);
}
inline float linear_to_srgb(float c) {
  c = std::max(0.0f, std::min(1.0f, c));
  return (c <= 0.0031308f) ? (c * 12.92f)
                           : (1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f);
}

// ---- Color profile (MVP: transfer-function tag only) -----------------------
struct ColorProfile {
  img_builtin_profile_t builtin = IMG_PROFILE_SRGB;
  std::string name = "sRGB IEC61966-2.1";
  bool is_linear = false; // true for LINEAR_REC2020 / ACESCG working spaces
};

// ---- RGBA float pixel (premultiplied, linear) ------------------------------
struct RGBA {
  float r = 0, g = 0, b = 0, a = 0;
};

// ---- Tiled image ------------------------------------------------------------
// Fixed 256px tiles per ABI v1. Pixels are RGBA_F32, premultiplied, linear.
// The Tile Store of the spec (LRU/mmap paging) is simplified to a fully
// resident tile vector for the MVP; the zero-copy lock/unlock contract is
// preserved so callers see spec-faithful behavior.                    [API-010]
struct Tile {
  std::vector<RGBA> px; // TILE*TILE, row-major
  Tile() : px(size_t(IMG_TILE_SIZE) * IMG_TILE_SIZE) {}
};

struct Image {
  uint32_t w = 0, h = 0;
  img_pixel_format_t format = IMG_FORMAT_RGBA_F32;
  std::shared_ptr<ColorProfile> profile;
  uint32_t tiles_x = 0, tiles_y = 0;
  std::vector<Tile> tiles;

  void allocate(uint32_t width, uint32_t height) {
    w = width; h = height;
    tiles_x = (w + IMG_TILE_SIZE - 1) / IMG_TILE_SIZE;
    tiles_y = (h + IMG_TILE_SIZE - 1) / IMG_TILE_SIZE;
    tiles.assign(size_t(tiles_x) * tiles_y, Tile());
  }
  Tile& tile(uint32_t tx, uint32_t ty) { return tiles[size_t(ty) * tiles_x + tx]; }
  const Tile& tile(uint32_t tx, uint32_t ty) const { return tiles[size_t(ty) * tiles_x + tx]; }

  // Sample a pixel with bounds clamping; out-of-canvas reads are transparent.
  RGBA get(int64_t x, int64_t y) const {
    if (x < 0 || y < 0 || x >= (int64_t)w || y >= (int64_t)h) return RGBA{};
    const Tile& t = tile(uint32_t(x) / IMG_TILE_SIZE, uint32_t(y) / IMG_TILE_SIZE);
    return t.px[(uint32_t(y) % IMG_TILE_SIZE) * IMG_TILE_SIZE + (uint32_t(x) % IMG_TILE_SIZE)];
  }
  void set(int64_t x, int64_t y, const RGBA& c) {
    if (x < 0 || y < 0 || x >= (int64_t)w || y >= (int64_t)h) return;
    Tile& t = tile(uint32_t(x) / IMG_TILE_SIZE, uint32_t(y) / IMG_TILE_SIZE);
    t.px[(uint32_t(y) % IMG_TILE_SIZE) * IMG_TILE_SIZE + (uint32_t(x) % IMG_TILE_SIZE)] = c;
  }
};

// ---- Adjustment parameters (resolved) --------------------------------------
struct Adjustment {
  img_adjustment_type_t type = IMG_ADJ_EXPOSURE;
  // brightness/contrast
  float brightness = 0.0f, contrast = 0.0f;
  // exposure
  float stops = 0.0f;
  // hue/sat
  float hue_degrees = 0.0f, saturation = 0.0f, lightness = 0.0f;
  bool configured = false;
};

// ---- Layer ------------------------------------------------------------------
struct Layer {
  img_layer_kind_t kind = IMG_LAYER_RASTER;
  std::string name;
  bool visible = true;
  bool locked = false;
  float opacity = 1.0f;
  img_blend_mode_t blend = IMG_BLEND_NORMAL;
  std::unique_ptr<Image> image;   // for raster layers
  Adjustment adjustment;          // for adjustment layers
  img_document_t* owner = nullptr;
};

// ---- Document ---------------------------------------------------------------
struct Document {
  img_context_t* ctx = nullptr;
  uint32_t w = 0, h = 0;
  std::shared_ptr<ColorProfile> profile;
  std::vector<std::unique_ptr<Layer>> layers; // back-to-front (index 0 = bottom)
};

// ---- Context ----------------------------------------------------------------
struct Context {
  std::unique_ptr<Document> doc;
  img_progress_cb progress = nullptr;
  void* progress_user = nullptr;
};

// ---- Handle casts (opaque <-> concrete) ------------------------------ [API-003]
inline img_context_t*  H(Context* c)  { return reinterpret_cast<img_context_t*>(c); }
inline Context*        U(img_context_t* c)  { return reinterpret_cast<Context*>(c); }
inline img_document_t* H(Document* d) { return reinterpret_cast<img_document_t*>(d); }
inline Document*       U(img_document_t* d) { return reinterpret_cast<Document*>(d); }
inline img_layer_t*    H(Layer* l)    { return reinterpret_cast<img_layer_t*>(l); }
inline Layer*          U(img_layer_t* l)    { return reinterpret_cast<Layer*>(l); }
inline img_image_t*    H(Image* i)    { return reinterpret_cast<img_image_t*>(i); }
inline Image*          U(img_image_t* i)    { return reinterpret_cast<Image*>(i); }
inline img_color_profile_t* H(ColorProfile* p) { return reinterpret_cast<img_color_profile_t*>(p); }
inline ColorProfile*        U(img_color_profile_t* p) { return reinterpret_cast<ColorProfile*>(p); }

// Compositing entry point (compositor.cpp).
img_result_t composite_document(Document* doc, Image& out);

// Apply an adjustment in place to a premultiplied-linear pixel (compositor.cpp).
RGBA apply_adjustment(const Adjustment& adj, RGBA src);

// Global init flag.
bool engine_initialized();
void set_engine_initialized(bool v);

} // namespace imgcore
