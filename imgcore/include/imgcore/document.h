/* ============================================================================
 * imgcore/document.h  --  Context, Document (spec Section 4).
 *
 * A context owns one open document, its tile cache, and its history binding.
 * Contexts MUST NOT share documents.                               [API-008]
 * ==========================================================================*/
#ifndef IMGCORE_DOCUMENT_H
#define IMGCORE_DOCUMENT_H

#include "imgcore/core.h"

#ifdef __cplusplus
extern "C" {
#endif

/* --- Context --------------------------------------------------------------- */
IMG_API img_result_t img_context_create(img_context_t** out_ctx);
IMG_API void         img_context_release(img_context_t* ctx);

IMG_API img_result_t img_context_set_progress_cb(img_context_t* ctx,
                                                  img_progress_cb cb, void* user_data);
IMG_API img_result_t img_context_memory_stats(img_context_t* ctx,
                                               img_memory_stats_t* out_stats);

/* --- Open / save options (growable) --------------------------------- [API-005] */
typedef struct img_open_options {
  size_t struct_size;
  bool   read_only;
  bool   sandbox_untrusted_decoders; /* default true; MVP decodes in-process */
  const char* color_intent;          /* "relative", "perceptual", ... */
} img_open_options_t;

typedef struct img_save_options {
  size_t struct_size;
  int    png_compression_0_9;        /* -1 = library default */
  bool   embed_color_profile;
} img_save_options_t;

/* --- Document -------------------------------------------------------------- */
IMG_API img_result_t img_document_create(img_context_t* ctx,
                                          uint32_t width, uint32_t height,
                                          img_color_profile_t* profile,
                                          img_document_t** out_doc);
IMG_API img_result_t img_document_open(img_context_t* ctx, const char* path,
                                        const img_open_options_t* options,
                                        img_document_t** out_doc);
IMG_API img_result_t img_document_save(img_document_t* doc, const char* path,
                                        const img_save_options_t* options);
IMG_API void         img_document_release(img_document_t* doc);

IMG_API img_result_t img_document_get_size(img_document_t* doc,
                                            uint32_t* out_w, uint32_t* out_h);
IMG_API img_result_t img_document_resize_canvas(img_document_t* doc,
                                                 uint32_t w, uint32_t h,
                                                 int32_t anchor_x, int32_t anchor_y);
IMG_API img_result_t img_document_get_color_profile(img_document_t* doc,
                                                      img_color_profile_t** out_profile);

/* Composite the visible layer stack. [API-009]: returns the DAG evaluation
 * result. In the MVP the composite is evaluated eagerly on the calling thread. */
IMG_API img_result_t img_document_flatten(img_document_t* doc, img_image_t** out_image);
IMG_API img_result_t img_document_get_composite(img_document_t* doc,
                                                 const img_rect_t* region,
                                                 img_image_t** out_image);

/* Layer stack introspection (top-level, back-to-front order). */
IMG_API img_result_t img_document_layer_count(img_document_t* doc, size_t* out_count);
IMG_API img_result_t img_document_get_layer(img_document_t* doc, size_t index,
                                            img_layer_t** out_layer);

#ifdef __cplusplus
} /* extern "C" */
#endif
#endif /* IMGCORE_DOCUMENT_H */
