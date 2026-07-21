// ============================================================================
// image.cpp -- Tiled float pixel buffer (spec Section 5.1).
// Internal working format: RGBA_F32, premultiplied, linear.
// ============================================================================
#include "internal.hpp"

using namespace imgcore;

namespace {
// Convert an interleaved import buffer (straight-alpha, encoding per `format`)
// into the premultiplied-linear working model.
RGBA import_pixel(const uint8_t* p, img_pixel_format_t format) {
  float r, g, b, a;
  switch (format) {
    case IMG_FORMAT_RGBA_U8: {
      r = p[0] / 255.0f; g = p[1] / 255.0f; b = p[2] / 255.0f; a = p[3] / 255.0f;
      r = srgb_to_linear(r); g = srgb_to_linear(g); b = srgb_to_linear(b);
      break;
    }
    case IMG_FORMAT_RGBA_U16: {
      const uint16_t* q = reinterpret_cast<const uint16_t*>(p);
      r = q[0] / 65535.0f; g = q[1] / 65535.0f; b = q[2] / 65535.0f; a = q[3] / 65535.0f;
      r = srgb_to_linear(r); g = srgb_to_linear(g); b = srgb_to_linear(b);
      break;
    }
    case IMG_FORMAT_RGBA_F32:
    default: {
      const float* q = reinterpret_cast<const float*>(p);
      r = q[0]; g = q[1]; b = q[2]; a = q[3];
      break;
    }
  }
  return RGBA{ r * a, g * a, b * a, a }; // premultiply
}
} // namespace

extern "C" {

img_result_t img_image_create(uint32_t w, uint32_t h,
                              img_pixel_format_t format,
                              img_color_profile_t* profile,
                              img_image_t** out_image) {
  if (!out_image) return fail(IMG_ERR_INVALID_ARGUMENT, "out_image is null");
  if (w == 0 || h == 0) return fail(IMG_ERR_INVALID_ARGUMENT, "zero image dimension");
  try {
    auto* img = new Image();
    img->allocate(w, h);
    img->format = IMG_FORMAT_RGBA_F32; // working format is always F32 in MVP
    (void)format;
    if (profile) img->profile = std::make_shared<ColorProfile>(*U(profile));
    *out_image = H(img);
    return ok();
  } catch (const std::bad_alloc&) {
    return fail(IMG_ERR_OUT_OF_MEMORY, "img_image_create: allocation failed");
  }
}

img_result_t img_image_create_from_buffer(uint32_t w, uint32_t h,
                                           img_pixel_format_t format,
                                           const void* pixels, size_t pixels_size,
                                           size_t row_stride,
                                           img_image_t** out_image) {
  if (!out_image || !pixels) return fail(IMG_ERR_INVALID_ARGUMENT, "null argument");
  if (w == 0 || h == 0) return fail(IMG_ERR_INVALID_ARGUMENT, "zero image dimension");
  size_t bpp = (format == IMG_FORMAT_RGBA_U8)  ? 4
             : (format == IMG_FORMAT_RGBA_U16) ? 8
             : 16; // F32
  if (row_stride == 0) row_stride = size_t(w) * bpp;
  if (pixels_size < row_stride * h)
    return fail(IMG_ERR_INVALID_ARGUMENT, "pixels_size too small for w*h*stride");
  try {
    auto* img = new Image();
    img->allocate(w, h);
    const uint8_t* base = static_cast<const uint8_t*>(pixels);
    for (uint32_t y = 0; y < h; ++y) {
      const uint8_t* row = base + size_t(y) * row_stride;
      for (uint32_t x = 0; x < w; ++x)
        img->set(x, y, import_pixel(row + size_t(x) * bpp, format));
    }
    *out_image = H(img);
    return ok();
  } catch (const std::bad_alloc&) {
    return fail(IMG_ERR_OUT_OF_MEMORY, "img_image_create_from_buffer: allocation failed");
  }
}

void img_image_release(img_image_t* image) { delete U(image); }

img_result_t img_image_get_size(img_image_t* image, uint32_t* out_w, uint32_t* out_h) {
  auto* i = U(image);
  if (!i) return fail(IMG_ERR_INVALID_ARGUMENT, "image is null");
  if (out_w) *out_w = i->w;
  if (out_h) *out_h = i->h;
  return ok();
}

img_result_t img_image_get_format(img_image_t* image, img_pixel_format_t* out_format) {
  auto* i = U(image);
  if (!i || !out_format) return fail(IMG_ERR_INVALID_ARGUMENT, "null argument");
  *out_format = i->format;
  return ok();
}

img_result_t img_image_lock_tile(img_image_t* image, int32_t tile_x, int32_t tile_y,
                                 img_lock_mode_t /*mode*/, void** out_ptr,
                                 size_t* out_stride) {
  auto* i = U(image);
  if (!i || !out_ptr) return fail(IMG_ERR_INVALID_ARGUMENT, "null argument");
  if (tile_x < 0 || tile_y < 0 ||
      (uint32_t)tile_x >= i->tiles_x || (uint32_t)tile_y >= i->tiles_y)
    return fail(IMG_ERR_INVALID_ARGUMENT, "tile index out of range");
  // [API-010] zero-copy: return a pointer directly into the tile store.
  *out_ptr = i->tile((uint32_t)tile_x, (uint32_t)tile_y).px.data();
  if (out_stride) *out_stride = size_t(IMG_TILE_SIZE) * sizeof(RGBA);
  return ok();
}

img_result_t img_image_unlock_tile(img_image_t* image, int32_t, int32_t) {
  if (!U(image)) return fail(IMG_ERR_INVALID_ARGUMENT, "image is null");
  return ok(); // fully-resident MVP tile store: nothing to flush
}

img_result_t img_image_read_region(img_image_t* image, const img_rect_t* region,
                                   void* out_buf, size_t buf_size, size_t row_stride) {
  auto* i = U(image);
  if (!i || !region || !out_buf) return fail(IMG_ERR_INVALID_ARGUMENT, "null argument");
  if (row_stride == 0) row_stride = size_t(region->w) * sizeof(RGBA);
  if (buf_size < row_stride * region->h)
    return fail(IMG_ERR_INVALID_ARGUMENT, "out_buf too small");
  auto* base = static_cast<uint8_t*>(out_buf);
  for (uint32_t y = 0; y < region->h; ++y) {
    RGBA* row = reinterpret_cast<RGBA*>(base + size_t(y) * row_stride);
    for (uint32_t x = 0; x < region->w; ++x)
      row[x] = i->get(region->x + int32_t(x), region->y + int32_t(y));
  }
  return ok();
}

img_result_t img_image_write_region(img_image_t* image, const img_rect_t* region,
                                    const void* buf, size_t buf_size, size_t row_stride) {
  auto* i = U(image);
  if (!i || !region || !buf) return fail(IMG_ERR_INVALID_ARGUMENT, "null argument");
  if (row_stride == 0) row_stride = size_t(region->w) * sizeof(RGBA);
  if (buf_size < row_stride * region->h)
    return fail(IMG_ERR_INVALID_ARGUMENT, "buf too small");
  auto* base = static_cast<const uint8_t*>(buf);
  for (uint32_t y = 0; y < region->h; ++y) {
    const RGBA* row = reinterpret_cast<const RGBA*>(base + size_t(y) * row_stride);
    for (uint32_t x = 0; x < region->w; ++x)
      i->set(region->x + int32_t(x), region->y + int32_t(y), row[x]);
  }
  return ok();
}

img_result_t img_image_convert_format(img_image_t* image, img_pixel_format_t target,
                                      img_image_t** out_image) {
  auto* i = U(image);
  if (!i || !out_image) return fail(IMG_ERR_INVALID_ARGUMENT, "null argument");
  // MVP holds a single internal representation; hand back a copy tagged target.
  auto* c = new Image(*i);
  c->format = target;
  *out_image = H(c);
  return ok();
}

img_result_t img_image_fill(img_image_t* image, float r, float g, float b, float a) {
  auto* i = U(image);
  if (!i) return fail(IMG_ERR_INVALID_ARGUMENT, "image is null");
  RGBA c{ r * a, g * a, b * a, a }; // premultiply
  for (auto& t : i->tiles) std::fill(t.px.begin(), t.px.end(), c);
  return ok();
}

} // extern "C"
