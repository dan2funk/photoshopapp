// ============================================================================
// io_png.cpp -- PNG import/export via libpng (spec Section 7, MVP codec).
//
// Import:  8/16-bit RGB(A) PNG -> RGBA_F32 premultiplied linear working buffer
//          (sRGB decode applied on the color channels).
// Export:  premultiplied linear working buffer -> 8-bit straight-alpha sRGB PNG.
// ============================================================================
#include "internal.hpp"
#include "imgcore/io.h"

#include <cstdio>
#include <png.h>

using namespace imgcore;

namespace {

inline float clamp01_local(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

bool has_png_extension(const char* path) {
  size_t n = std::strlen(path);
  return n >= 4 && (std::strcmp(path + n - 4, ".png") == 0 ||
                    std::strcmp(path + n - 4, ".PNG") == 0);
}

img_result_t load_png(const char* path, Image** out) {
  FILE* fp = std::fopen(path, "rb");
  if (!fp) return fail(IMG_ERR_IO, std::string("cannot open file: ") + path);

  png_byte sig[8];
  if (std::fread(sig, 1, 8, fp) != 8 || png_sig_cmp(sig, 0, 8)) {
    std::fclose(fp);
    return fail(IMG_ERR_UNSUPPORTED_FORMAT, "not a PNG file");
  }
  png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
  png_infop info = png ? png_create_info_struct(png) : nullptr;
  if (!png || !info) {
    if (png) png_destroy_read_struct(&png, info ? &info : nullptr, nullptr);
    std::fclose(fp);
    return fail(IMG_ERR_INTERNAL, "libpng init failed");
  }
  if (setjmp(png_jmpbuf(png))) {
    png_destroy_read_struct(&png, &info, nullptr);
    std::fclose(fp);
    return fail(IMG_ERR_CORRUPT_DATA, "libpng error while decoding");
  }
  png_init_io(png, fp);
  png_set_sig_bytes(png, 8);
  png_read_info(png, info);

  png_uint_32 w = png_get_image_width(png, info);
  png_uint_32 h = png_get_image_height(png, info);
  int bit_depth = png_get_bit_depth(png, info);
  int color_type = png_get_color_type(png, info);

  // Normalize to 8-bit RGBA.
  if (color_type == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
  if (color_type == PNG_COLOR_TYPE_GRAY && bit_depth < 8) png_set_expand_gray_1_2_4_to_8(png);
  if (png_get_valid(png, info, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(png);
  if (bit_depth == 16) png_set_strip_16(png);
  if (color_type == PNG_COLOR_TYPE_GRAY || color_type == PNG_COLOR_TYPE_GRAY_ALPHA)
    png_set_gray_to_rgb(png);
  if (color_type == PNG_COLOR_TYPE_RGB || color_type == PNG_COLOR_TYPE_GRAY ||
      color_type == PNG_COLOR_TYPE_PALETTE)
    png_set_add_alpha(png, 0xFF, PNG_FILLER_AFTER);
  png_read_update_info(png, info);

  std::vector<png_bytep> rows(h);
  std::vector<png_byte> buf(size_t(h) * png_get_rowbytes(png, info));
  size_t rb = png_get_rowbytes(png, info);
  for (png_uint_32 y = 0; y < h; ++y) rows[y] = buf.data() + size_t(y) * rb;
  png_read_image(png, rows.data());
  png_read_end(png, nullptr);
  png_destroy_read_struct(&png, &info, nullptr);
  std::fclose(fp);

  auto* img = new Image();
  img->allocate(w, h);
  img->profile = std::make_shared<ColorProfile>(); // sRGB assumed
  for (png_uint_32 y = 0; y < h; ++y) {
    const png_byte* row = rows[y];
    for (png_uint_32 x = 0; x < w; ++x) {
      const png_byte* px = row + size_t(x) * 4;
      float a = px[3] / 255.0f;
      float r = srgb_to_linear(px[0] / 255.0f);
      float g = srgb_to_linear(px[1] / 255.0f);
      float b = srgb_to_linear(px[2] / 255.0f);
      img->set(x, y, RGBA{ r * a, g * a, b * a, a }); // premultiply
    }
  }
  *out = img;
  return ok();
}

img_result_t save_png(Image* img, const char* path) {
  FILE* fp = std::fopen(path, "wb");
  if (!fp) return fail(IMG_ERR_IO, std::string("cannot open file for write: ") + path);

  png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
  png_infop info = png ? png_create_info_struct(png) : nullptr;
  if (!png || !info) {
    if (png) png_destroy_write_struct(&png, info ? &info : nullptr);
    std::fclose(fp);
    return fail(IMG_ERR_INTERNAL, "libpng init failed");
  }
  if (setjmp(png_jmpbuf(png))) {
    png_destroy_write_struct(&png, &info);
    std::fclose(fp);
    return fail(IMG_ERR_IO, "libpng error while encoding");
  }
  png_init_io(png, fp);
  png_set_IHDR(png, info, img->w, img->h, 8, PNG_COLOR_TYPE_RGBA,
               PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
  png_write_info(png, info);

  std::vector<png_byte> row(size_t(img->w) * 4);
  for (uint32_t y = 0; y < img->h; ++y) {
    for (uint32_t x = 0; x < img->w; ++x) {
      RGBA p = img->get(x, y);
      float a = p.a;
      float r = a > 0 ? p.r / a : 0; // un-premultiply
      float g = a > 0 ? p.g / a : 0;
      float b = a > 0 ? p.b / a : 0;
      auto to8 = [](float v){ int i = int(linear_to_srgb(v) * 255.0f + 0.5f);
                              return png_byte(i < 0 ? 0 : (i > 255 ? 255 : i)); };
      row[x*4+0] = to8(r);
      row[x*4+1] = to8(g);
      row[x*4+2] = to8(b);
      int ai = int(clamp01_local(a) * 255.0f + 0.5f);
      row[x*4+3] = png_byte(ai < 0 ? 0 : (ai > 255 ? 255 : ai));
    }
    png_write_row(png, row.data());
  }
  png_write_end(png, nullptr);
  png_destroy_write_struct(&png, &info);
  std::fclose(fp);
  return ok();
}

} // namespace

extern "C" {

img_result_t img_io_load_image(const char* path, img_codec_t codec,
                               img_color_profile_t* /*assume_profile*/,
                               img_image_t** out_image) {
  if (!path || !out_image) return fail(IMG_ERR_INVALID_ARGUMENT, "null argument");
  if (codec == IMG_CODEC_PNG || (codec == IMG_CODEC_AUTO && has_png_extension(path))) {
    Image* img = nullptr;
    img_result_t r = load_png(path, &img);
    if (r != IMG_OK) return r;
    *out_image = H(img);
    return ok();
  }
  return fail(IMG_ERR_UNSUPPORTED_FORMAT, "MVP codec supports PNG only");
}

img_result_t img_io_save_image(img_image_t* image, const char* path, img_codec_t codec) {
  auto* i = U(image);
  if (!i || !path) return fail(IMG_ERR_INVALID_ARGUMENT, "null argument");
  if (codec == IMG_CODEC_PNG || (codec == IMG_CODEC_AUTO && has_png_extension(path)))
    return save_png(i, path);
  return fail(IMG_ERR_UNSUPPORTED_FORMAT, "MVP codec supports PNG only");
}

} // extern "C"
