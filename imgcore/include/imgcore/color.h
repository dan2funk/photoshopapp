/* ============================================================================
 * imgcore/color.h  --  Color profiles and conversion (spec Section 5.2).
 *
 * MVP scope: built-in profiles are represented by a transfer-function tag
 * (sRGB vs. linear) so import/export can move between display-referred sRGB
 * bytes and the linear working space. Full ICC/LittleCMS and OCIO paths are
 * declared for ABI stability but return IMG_ERR_UNSUPPORTED_FORMAT in the MVP.
 * ==========================================================================*/
#ifndef IMGCORE_COLOR_H
#define IMGCORE_COLOR_H

#include "imgcore/core.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum img_builtin_profile {
  IMG_PROFILE_SRGB,
  IMG_PROFILE_ADOBE_RGB,
  IMG_PROFILE_LINEAR_REC2020,
  IMG_PROFILE_ACESCG,
  IMG_PROFILE_GRAY_GAMMA22
} img_builtin_profile_t;

typedef enum img_render_intent {
  IMG_INTENT_PERCEPTUAL,
  IMG_INTENT_RELATIVE_COLORIMETRIC,
  IMG_INTENT_SATURATION,
  IMG_INTENT_ABSOLUTE_COLORIMETRIC
} img_render_intent_t;

IMG_API img_result_t img_color_profile_from_builtin(img_builtin_profile_t builtin,
                                                     img_color_profile_t** out_profile);
IMG_API img_result_t img_color_profile_load(const char* icc_path,
                                             img_color_profile_t** out_profile);
IMG_API void         img_color_profile_release(img_color_profile_t* profile);

IMG_API img_result_t img_color_profile_name(img_color_profile_t* profile,
                                             char* buf, size_t buf_size, size_t* out_len);

IMG_API img_result_t img_color_convert_image(img_image_t* src,
                                              img_color_profile_t* dst_profile,
                                              img_render_intent_t intent,
                                              bool black_point_compensation,
                                              img_image_t** out_image);

#ifdef __cplusplus
} /* extern "C" */
#endif
#endif /* IMGCORE_COLOR_H */
