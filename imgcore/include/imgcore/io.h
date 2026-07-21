/* ============================================================================
 * imgcore/io.h  --  Image codecs (spec Section 7).
 *
 * MVP codec: PNG (8/16-bit, via libpng) for both image import/export and the
 * flattened-document save path. Additional codecs (JPEG/TIFF/WebP/EXR/RAW/PSD/
 * native) are part of the full spec and out of MVP scope.
 * ==========================================================================*/
#ifndef IMGCORE_IO_H
#define IMGCORE_IO_H

#include "imgcore/core.h"
#include "imgcore/image.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum img_codec {
  IMG_CODEC_AUTO,   /* detect from extension / signature */
  IMG_CODEC_PNG
} img_codec_t;

/* Decode a file into a fresh image (converted to the linear working space). */
IMG_API img_result_t img_io_load_image(const char* path, img_codec_t codec,
                                        img_color_profile_t* assume_profile,
                                        img_image_t** out_image);

/* Encode an image to a file. For PNG the working-space pixels are converted to
 * 8-bit sRGB and un-premultiplied on the way out. */
IMG_API img_result_t img_io_save_image(img_image_t* image, const char* path,
                                        img_codec_t codec);

#ifdef __cplusplus
} /* extern "C" */
#endif
#endif /* IMGCORE_IO_H */
