/* ============================================================================
 * imgcore/image.h  --  Tiled float pixel buffer and color management.
 * Realizes specification Section 5 ("Headless Library API -- Image & Color").
 *
 * The internal working model is a tiled, 32-bit float, linear-light,
 * premultiplied-alpha buffer (spec Section 5). Fixed 256px square tiles for
 * ABI v1.
 * ==========================================================================*/
#ifndef IMGCORE_IMAGE_H
#define IMGCORE_IMAGE_H

#include "imgcore/core.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum img_pixel_format {
  IMG_FORMAT_RGBA_F16,   /* reserved (MVP stores F32 internally) */
  IMG_FORMAT_RGBA_F32,   /* internal working format */
  IMG_FORMAT_RGBA_U8,    /* import/export depth */
  IMG_FORMAT_RGBA_U16,   /* import/export depth */
  IMG_FORMAT_MASK_F16    /* single-channel (reserved, MVP) */
} img_pixel_format_t;

#define IMG_TILE_SIZE 256  /* pixels; fixed for ABI v1 */

typedef enum img_lock_mode {
  IMG_LOCK_READ,
  IMG_LOCK_WRITE,
  IMG_LOCK_READ_WRITE
} img_lock_mode_t;

/* --- Construction / lifetime ----------------------------------------------- */
IMG_API img_result_t img_image_create(uint32_t w, uint32_t h,
                                       img_pixel_format_t format,
                                       img_color_profile_t* profile,
                                       img_image_t** out_image);
IMG_API img_result_t img_image_create_from_buffer(uint32_t w, uint32_t h,
                                                   img_pixel_format_t format,
                                                   const void* pixels, size_t pixels_size,
                                                   size_t row_stride,
                                                   img_image_t** out_image);
IMG_API void         img_image_release(img_image_t* image);

IMG_API img_result_t img_image_get_size(img_image_t* image,
                                         uint32_t* out_w, uint32_t* out_h);
IMG_API img_result_t img_image_get_format(img_image_t* image,
                                           img_pixel_format_t* out_format);

/* --- Zero-copy tile access ------------------------------------------ [API-010] */
/* Pointer is valid until the next mutating call on `image`. Tiles are
 * IMG_TILE_SIZE^2 RGBA_F32 (premultiplied, linear). out_stride is in bytes. */
IMG_API img_result_t img_image_lock_tile(img_image_t* image,
                                          int32_t tile_x, int32_t tile_y,
                                          img_lock_mode_t mode, void** out_ptr,
                                          size_t* out_stride);
IMG_API img_result_t img_image_unlock_tile(img_image_t* image,
                                            int32_t tile_x, int32_t tile_y);

/* --- Bulk convenience (copies; not zero-copy) ------------------------------ */
/* Buffers are RGBA_F32, premultiplied linear, matching the working model. */
IMG_API img_result_t img_image_read_region(img_image_t* image, const img_rect_t* region,
                                            void* out_buf, size_t buf_size,
                                            size_t row_stride);
IMG_API img_result_t img_image_write_region(img_image_t* image, const img_rect_t* region,
                                             const void* buf, size_t buf_size,
                                             size_t row_stride);

IMG_API img_result_t img_image_convert_format(img_image_t* image,
                                               img_pixel_format_t target,
                                               img_image_t** out_image);

/* --- Fill helper (MVP convenience; premultiplied linear RGBA) --------------- */
IMG_API img_result_t img_image_fill(img_image_t* image,
                                    float r, float g, float b, float a);

#ifdef __cplusplus
} /* extern "C" */
#endif
#endif /* IMGCORE_IMAGE_H */
