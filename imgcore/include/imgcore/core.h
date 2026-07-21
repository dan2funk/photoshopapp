/* ============================================================================
 * imgcore/core.h  --  Core ABI: result codes, versioning, engine lifecycle,
 *                     last-error retrieval, and asynchronous operations.
 *
 * This header realizes the conventions of the software specification,
 * Section 3 ("Headless Library API -- Conventions") and the lifecycle portion
 * of Section 4. Requirement identifiers from the spec are cited as [API-NNN].
 *
 * ABI contract summary:
 *   - Every function that can fail returns img_result_t; values come back via
 *     out-parameters only.                                        [API-001]
 *   - C++ exceptions never cross this boundary.                   [API-002]
 *   - Handles are opaque pointers to incomplete types.            [API-003]
 *   - Header/runtime major versions must match.                  [API-004]
 *   - Growable structs begin with size_t struct_size.            [API-005]
 * ==========================================================================*/
#ifndef IMGCORE_CORE_H
#define IMGCORE_CORE_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32)
#  if defined(IMGCORE_BUILD)
#    define IMG_API __declspec(dllexport)
#  else
#    define IMG_API __declspec(dllimport)
#  endif
#else
#  define IMG_API __attribute__((visibility("default")))
#endif

/* --- Result codes --------------------------------------------------- [API-001] */
typedef enum img_result {
  IMG_OK                     = 0,
  IMG_ERR_INVALID_ARGUMENT   = -1,
  IMG_ERR_OUT_OF_MEMORY      = -2,
  IMG_ERR_IO                 = -3,
  IMG_ERR_UNSUPPORTED_FORMAT = -4,
  IMG_ERR_CORRUPT_DATA       = -5,
  IMG_ERR_NOT_FOUND          = -6,
  IMG_ERR_VERSION_MISMATCH   = -7,
  IMG_ERR_SANDBOX_FAILURE    = -8,
  IMG_ERR_CANCELLED          = -9,
  IMG_ERR_TIMEOUT            = -10,
  IMG_ERR_INTERNAL           = -99
} img_result_t;

/* --- ABI versioning ------------------------------------------------- [API-004] */
#define IMG_ABI_VERSION_MAJOR 1
#define IMG_ABI_VERSION_MINOR 0

IMG_API void img_abi_version(int* major, int* minor);

/* --- Last-error retrieval (thread-local) ---------------------------- [API-002] */
/* Valid until the next imgcore call on the same thread. */
IMG_API img_result_t img_last_error(char* buf, size_t buf_size, size_t* out_len);
IMG_API img_result_t img_last_error_code(img_result_t* out_code);

/* --- Opaque handles ------------------------------------------------- [API-003] */
typedef struct img_context        img_context_t;   /* one per open document */
typedef struct img_document       img_document_t;
typedef struct img_layer          img_layer_t;
typedef struct img_image          img_image_t;      /* tiled pixel buffer */
typedef struct img_mask           img_mask_t;
typedef struct img_path           img_path_t;
typedef struct img_color_profile  img_color_profile_t;
typedef struct img_history        img_history_t;
typedef struct img_future         img_future_t;     /* async operation handle */
typedef struct img_plugin_host    img_plugin_host_t;

/* --- Engine lifecycle ------------------------------------------------------ */
typedef struct img_init_options {
  size_t struct_size;          /* = sizeof(img_init_options_t)        [API-005] */
  const char* scratch_dir;     /* mmap scratch store location (reserved, MVP) */
  size_t      memory_budget_bytes; /* tile cache budget; 0 = default */
  bool        enable_gpu;      /* false forces CPU fallback path (MVP: always CPU) */
  int         worker_thread_count; /* 0 = auto-detect */
} img_init_options_t;

IMG_API img_result_t img_init(const img_init_options_t* options);
IMG_API void         img_shutdown(void);

/* --- Asynchronous operations ---------------------------------------- [API-006] */
typedef void (*img_progress_cb)(float fraction_done, void* user_data);
typedef void (*img_complete_cb)(img_result_t result, void* user_data);

IMG_API img_result_t img_future_cancel(img_future_t* future);
IMG_API img_result_t img_future_wait(img_future_t* future, uint32_t timeout_ms);
IMG_API img_result_t img_future_poll(img_future_t* future, bool* out_done);
IMG_API void         img_future_release(img_future_t* future);

/* --- Common geometry ------------------------------------------------------- */
typedef struct img_rect { int32_t x, y; uint32_t w, h; } img_rect_t;

typedef struct img_memory_stats {
  size_t struct_size;
  size_t resident_bytes;
  size_t paged_bytes;
  size_t budget_bytes;
} img_memory_stats_t;

#ifdef __cplusplus
} /* extern "C" */
#endif
#endif /* IMGCORE_CORE_H */
