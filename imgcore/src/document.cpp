// ============================================================================
// document.cpp -- Context and Document (spec Section 4).
// ============================================================================
#include "internal.hpp"
#include "imgcore/io.h"

using namespace imgcore;

extern "C" {

// ---- Context ---------------------------------------------------------------
img_result_t img_context_create(img_context_t** out_ctx) {
  if (!out_ctx) return fail(IMG_ERR_INVALID_ARGUMENT, "out_ctx is null");
  if (!engine_initialized())
    return fail(IMG_ERR_INTERNAL, "img_init must be called before img_context_create");
  *out_ctx = H(new Context());
  return ok();
}

void img_context_release(img_context_t* ctx) { delete U(ctx); }

img_result_t img_context_set_progress_cb(img_context_t* ctx,
                                         img_progress_cb cb, void* user_data) {
  auto* c = U(ctx);
  if (!c) return fail(IMG_ERR_INVALID_ARGUMENT, "ctx is null");
  c->progress = cb; c->progress_user = user_data;
  return ok();
}

img_result_t img_context_memory_stats(img_context_t* ctx, img_memory_stats_t* out_stats) {
  auto* c = U(ctx);
  if (!c || !out_stats) return fail(IMG_ERR_INVALID_ARGUMENT, "null argument");
  size_t resident = 0;
  if (c->doc)
    for (auto& l : c->doc->layers)
      if (l->image)
        resident += l->image->tiles.size() * size_t(IMG_TILE_SIZE) * IMG_TILE_SIZE * sizeof(RGBA);
  out_stats->resident_bytes = resident;
  out_stats->paged_bytes = 0;
  out_stats->budget_bytes = 0;
  return ok();
}

// ---- Document --------------------------------------------------------------
img_result_t img_document_create(img_context_t* ctx, uint32_t width, uint32_t height,
                                 img_color_profile_t* profile, img_document_t** out_doc) {
  auto* c = U(ctx);
  if (!c || !out_doc) return fail(IMG_ERR_INVALID_ARGUMENT, "null argument");
  if (width == 0 || height == 0) return fail(IMG_ERR_INVALID_ARGUMENT, "zero canvas dimension");
  auto doc = std::make_unique<Document>();
  doc->ctx = ctx;
  doc->w = width; doc->h = height;
  doc->profile = profile ? std::make_shared<ColorProfile>(*U(profile))
                         : std::make_shared<ColorProfile>();
  c->doc = std::move(doc);
  *out_doc = H(c->doc.get());
  return ok();
}

img_result_t img_document_open(img_context_t* ctx, const char* path,
                               const img_open_options_t* /*options*/,
                               img_document_t** out_doc) {
  auto* c = U(ctx);
  if (!c || !path || !out_doc) return fail(IMG_ERR_INVALID_ARGUMENT, "null argument");
  img_image_t* loaded = nullptr;
  img_result_t r = img_io_load_image(path, IMG_CODEC_AUTO, nullptr, &loaded);
  if (r != IMG_OK) return r; // last error already set by codec
  Image* img = U(loaded);

  auto doc = std::make_unique<Document>();
  doc->ctx = ctx;
  doc->w = img->w; doc->h = img->h;
  doc->profile = std::make_shared<ColorProfile>();

  auto layer = std::make_unique<Layer>();
  layer->kind = IMG_LAYER_RASTER;
  layer->name = "Background";
  layer->owner = H(doc.get());
  layer->image.reset(img); // take ownership of the decoded image
  doc->layers.push_back(std::move(layer));

  c->doc = std::move(doc);
  *out_doc = H(c->doc.get());
  return ok();
}

img_result_t img_document_save(img_document_t* doc, const char* path,
                               const img_save_options_t* /*options*/) {
  auto* d = U(doc);
  if (!d || !path) return fail(IMG_ERR_INVALID_ARGUMENT, "null argument");
  Image composite;
  img_result_t r = composite_document(d, composite);
  if (r != IMG_OK) return r;
  return img_io_save_image(H(&composite), path, IMG_CODEC_AUTO);
}

void img_document_release(img_document_t* doc) {
  // The document is owned by its context; releasing the context frees it.
  // Provided for ABI symmetry -- detaches from the owning context if present.
  auto* d = U(doc);
  if (!d) return;
  if (d->ctx) {
    auto* c = U(d->ctx);
    if (c && c->doc.get() == d) c->doc.reset();
  }
}

img_result_t img_document_get_size(img_document_t* doc, uint32_t* out_w, uint32_t* out_h) {
  auto* d = U(doc);
  if (!d) return fail(IMG_ERR_INVALID_ARGUMENT, "doc is null");
  if (out_w) *out_w = d->w;
  if (out_h) *out_h = d->h;
  return ok();
}

img_result_t img_document_resize_canvas(img_document_t* doc, uint32_t w, uint32_t h,
                                        int32_t /*anchor_x*/, int32_t /*anchor_y*/) {
  auto* d = U(doc);
  if (!d) return fail(IMG_ERR_INVALID_ARGUMENT, "doc is null");
  if (w == 0 || h == 0) return fail(IMG_ERR_INVALID_ARGUMENT, "zero canvas dimension");
  d->w = w; d->h = h;
  return ok();
}

img_result_t img_document_get_color_profile(img_document_t* doc,
                                            img_color_profile_t** out_profile) {
  auto* d = U(doc);
  if (!d || !out_profile) return fail(IMG_ERR_INVALID_ARGUMENT, "null argument");
  *out_profile = H(new ColorProfile(d->profile ? *d->profile : ColorProfile{}));
  return ok();
}

img_result_t img_document_flatten(img_document_t* doc, img_image_t** out_image) {
  auto* d = U(doc);
  if (!d || !out_image) return fail(IMG_ERR_INVALID_ARGUMENT, "null argument");
  auto* out = new Image();
  img_result_t r = composite_document(d, *out);
  if (r != IMG_OK) { delete out; return r; }
  *out_image = H(out);
  return ok();
}

img_result_t img_document_get_composite(img_document_t* doc, const img_rect_t* region,
                                        img_image_t** out_image) {
  // [API-009]: MVP evaluates eagerly. Full document composite, then crop.
  auto* d = U(doc);
  if (!d || !out_image) return fail(IMG_ERR_INVALID_ARGUMENT, "null argument");
  Image full;
  img_result_t r = composite_document(d, full);
  if (r != IMG_OK) return r;
  if (!region) { *out_image = H(new Image(full)); return ok(); }
  auto* out = new Image();
  out->allocate(region->w, region->h);
  for (uint32_t y = 0; y < region->h; ++y)
    for (uint32_t x = 0; x < region->w; ++x)
      out->set(x, y, full.get(region->x + int32_t(x), region->y + int32_t(y)));
  *out_image = H(out);
  return ok();
}

img_result_t img_document_layer_count(img_document_t* doc, size_t* out_count) {
  auto* d = U(doc);
  if (!d || !out_count) return fail(IMG_ERR_INVALID_ARGUMENT, "null argument");
  *out_count = d->layers.size();
  return ok();
}

img_result_t img_document_get_layer(img_document_t* doc, size_t index,
                                    img_layer_t** out_layer) {
  auto* d = U(doc);
  if (!d || !out_layer) return fail(IMG_ERR_INVALID_ARGUMENT, "null argument");
  if (index >= d->layers.size()) return fail(IMG_ERR_NOT_FOUND, "layer index out of range");
  *out_layer = H(d->layers[index].get());
  return ok();
}

} // extern "C"
