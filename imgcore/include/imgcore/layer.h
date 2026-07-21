/* ============================================================================
 * imgcore/layer.h  --  Layer model, blend modes, adjustment layers (Section 4).
 *
 * Layers form the user-facing stack over the internal DAG (spec Section 4).
 * MVP implements raster and adjustment layers with the full 16-mode blend
 * enumeration; text/vector/group/smart-object kinds are declared for ABI
 * completeness and rejected with IMG_ERR_UNSUPPORTED_FORMAT at create time.
 * ==========================================================================*/
#ifndef IMGCORE_LAYER_H
#define IMGCORE_LAYER_H

#include "imgcore/core.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum img_layer_kind {
  IMG_LAYER_RASTER,
  IMG_LAYER_ADJUSTMENT,
  IMG_LAYER_TEXT,
  IMG_LAYER_VECTOR,
  IMG_LAYER_GROUP,
  IMG_LAYER_SMART_OBJECT
} img_layer_kind_t;

typedef enum img_blend_mode {
  IMG_BLEND_NORMAL,      IMG_BLEND_MULTIPLY,   IMG_BLEND_SCREEN,     IMG_BLEND_OVERLAY,
  IMG_BLEND_DARKEN,      IMG_BLEND_LIGHTEN,    IMG_BLEND_COLOR_DODGE,IMG_BLEND_COLOR_BURN,
  IMG_BLEND_HARD_LIGHT,  IMG_BLEND_SOFT_LIGHT, IMG_BLEND_DIFFERENCE, IMG_BLEND_EXCLUSION,
  IMG_BLEND_HUE,         IMG_BLEND_SATURATION, IMG_BLEND_COLOR,      IMG_BLEND_LUMINOSITY
} img_blend_mode_t;

IMG_API img_result_t img_layer_create(img_document_t* doc, img_layer_kind_t kind,
                                       const char* name, img_layer_t** out_layer);
IMG_API img_result_t img_layer_delete(img_layer_t* layer);
IMG_API img_result_t img_layer_duplicate(img_layer_t* layer, img_layer_t** out_copy);

IMG_API img_result_t img_layer_get_kind(img_layer_t* layer, img_layer_kind_t* out_kind);
IMG_API img_result_t img_layer_get_name(img_layer_t* layer,
                                         char* buf, size_t buf_size, size_t* out_len);
IMG_API img_result_t img_layer_set_name(img_layer_t* layer, const char* name);

IMG_API img_result_t img_layer_set_visible(img_layer_t* layer, bool visible);
IMG_API img_result_t img_layer_get_visible(img_layer_t* layer, bool* out_visible);
IMG_API img_result_t img_layer_set_opacity(img_layer_t* layer, float opacity_0_1);
IMG_API img_result_t img_layer_get_opacity(img_layer_t* layer, float* out_opacity);
IMG_API img_result_t img_layer_set_blend_mode(img_layer_t* layer, img_blend_mode_t mode);
IMG_API img_result_t img_layer_get_blend_mode(img_layer_t* layer, img_blend_mode_t* out_mode);
IMG_API img_result_t img_layer_set_locked(img_layer_t* layer, bool locked);
IMG_API img_result_t img_layer_reorder(img_layer_t* layer, int32_t new_index);

/* Raster layer pixel access. The returned image is owned by the layer; callers
 * mutate in place through the image API and MUST NOT release it. */
IMG_API img_result_t img_layer_get_image(img_layer_t* layer, img_image_t** out_image);
IMG_API img_result_t img_layer_set_image_region(img_layer_t* layer,
                                                 const img_rect_t* region,
                                                 const img_image_t* src);

/* --- Adjustment layers ----------------------------------------------------- */
typedef enum img_adjustment_type {
  IMG_ADJ_CURVES, IMG_ADJ_LEVELS, IMG_ADJ_HUE_SATURATION, IMG_ADJ_COLOR_BALANCE,
  IMG_ADJ_EXPOSURE, IMG_ADJ_BLACK_WHITE, IMG_ADJ_CHANNEL_MIXER, IMG_ADJ_SELECTIVE_COLOR
} img_adjustment_type_t;

/* MVP-supported parameter structs (adjustments.h in the full spec). */
typedef struct img_brightness_contrast_params {
  size_t struct_size;
  float  brightness; /* -1..1 additive in linear light */
  float  contrast;   /* -1..1 */
} img_brightness_contrast_params_t;

typedef struct img_exposure_params {
  size_t struct_size;
  float  stops;      /* photographic stops, multiplies linear light by 2^stops */
} img_exposure_params_t;

typedef struct img_hue_saturation_params {
  size_t struct_size;
  float  hue_degrees;    /* -180..180 */
  float  saturation;     /* -1..1 */
  float  lightness;      /* -1..1 */
} img_hue_saturation_params_t;

IMG_API img_result_t img_adjustment_layer_configure(img_layer_t* layer,
                                                     img_adjustment_type_t type,
                                                     const void* params,
                                                     size_t params_size);

#ifdef __cplusplus
} /* extern "C" */
#endif
#endif /* IMGCORE_LAYER_H */
