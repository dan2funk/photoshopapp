// ============================================================================
// layer.cpp -- Layer model and adjustment layers (spec Section 4).
// ============================================================================
#include "internal.hpp"

using namespace imgcore;

namespace {
Document* doc_of(Layer* l) { return l && l->owner ? U(l->owner) : nullptr; }

// Find a layer's index within its document's stack; returns -1 if absent.
long index_of(Document* d, Layer* l) {
  for (size_t i = 0; i < d->layers.size(); ++i)
    if (d->layers[i].get() == l) return long(i);
  return -1;
}
} // namespace

extern "C" {

img_result_t img_layer_create(img_document_t* doc, img_layer_kind_t kind,
                              const char* name, img_layer_t** out_layer) {
  auto* d = U(doc);
  if (!d || !out_layer) return fail(IMG_ERR_INVALID_ARGUMENT, "null argument");
  if (kind != IMG_LAYER_RASTER && kind != IMG_LAYER_ADJUSTMENT)
    return fail(IMG_ERR_UNSUPPORTED_FORMAT,
                "MVP supports raster and adjustment layers only");
  auto layer = std::make_unique<Layer>();
  layer->kind = kind;
  layer->name = name ? name : (kind == IMG_LAYER_RASTER ? "Layer" : "Adjustment");
  layer->owner = doc;
  if (kind == IMG_LAYER_RASTER) {
    layer->image = std::make_unique<Image>();
    layer->image->allocate(d->w, d->h); // transparent, canvas-sized
  }
  Layer* raw = layer.get();
  d->layers.push_back(std::move(layer)); // append on top
  *out_layer = H(raw);
  return ok();
}

img_result_t img_layer_delete(img_layer_t* layer) {
  auto* l = U(layer);
  Document* d = doc_of(l);
  if (!l || !d) return fail(IMG_ERR_INVALID_ARGUMENT, "layer not attached to a document");
  long idx = index_of(d, l);
  if (idx < 0) return fail(IMG_ERR_NOT_FOUND, "layer not found in document");
  d->layers.erase(d->layers.begin() + idx);
  return ok();
}

img_result_t img_layer_duplicate(img_layer_t* layer, img_layer_t** out_copy) {
  auto* l = U(layer);
  Document* d = doc_of(l);
  if (!l || !d || !out_copy) return fail(IMG_ERR_INVALID_ARGUMENT, "null argument");
  auto copy = std::make_unique<Layer>();
  copy->kind = l->kind;
  copy->name = l->name + " copy";
  copy->visible = l->visible;
  copy->locked = l->locked;
  copy->opacity = l->opacity;
  copy->blend = l->blend;
  copy->adjustment = l->adjustment;
  copy->owner = l->owner;
  if (l->image) copy->image = std::make_unique<Image>(*l->image);
  Layer* raw = copy.get();
  long idx = index_of(d, l);
  d->layers.insert(d->layers.begin() + idx + 1, std::move(copy));
  *out_copy = H(raw);
  return ok();
}

img_result_t img_layer_get_kind(img_layer_t* layer, img_layer_kind_t* out_kind) {
  auto* l = U(layer);
  if (!l || !out_kind) return fail(IMG_ERR_INVALID_ARGUMENT, "null argument");
  *out_kind = l->kind; return ok();
}

img_result_t img_layer_get_name(img_layer_t* layer, char* buf, size_t buf_size, size_t* out_len) {
  auto* l = U(layer);
  if (!l) return fail(IMG_ERR_INVALID_ARGUMENT, "layer is null");
  if (out_len) *out_len = l->name.size();
  if (buf && buf_size > 0) {
    size_t n = std::min(buf_size - 1, l->name.size());
    std::memcpy(buf, l->name.data(), n); buf[n] = '\0';
  }
  return ok();
}

img_result_t img_layer_set_name(img_layer_t* layer, const char* name) {
  auto* l = U(layer);
  if (!l || !name) return fail(IMG_ERR_INVALID_ARGUMENT, "null argument");
  l->name = name; return ok();
}

img_result_t img_layer_set_visible(img_layer_t* layer, bool visible) {
  auto* l = U(layer);
  if (!l) return fail(IMG_ERR_INVALID_ARGUMENT, "layer is null");
  l->visible = visible; return ok();
}
img_result_t img_layer_get_visible(img_layer_t* layer, bool* out_visible) {
  auto* l = U(layer);
  if (!l || !out_visible) return fail(IMG_ERR_INVALID_ARGUMENT, "null argument");
  *out_visible = l->visible; return ok();
}

img_result_t img_layer_set_opacity(img_layer_t* layer, float opacity_0_1) {
  auto* l = U(layer);
  if (!l) return fail(IMG_ERR_INVALID_ARGUMENT, "layer is null");
  l->opacity = std::max(0.0f, std::min(1.0f, opacity_0_1)); return ok();
}
img_result_t img_layer_get_opacity(img_layer_t* layer, float* out_opacity) {
  auto* l = U(layer);
  if (!l || !out_opacity) return fail(IMG_ERR_INVALID_ARGUMENT, "null argument");
  *out_opacity = l->opacity; return ok();
}

img_result_t img_layer_set_blend_mode(img_layer_t* layer, img_blend_mode_t mode) {
  auto* l = U(layer);
  if (!l) return fail(IMG_ERR_INVALID_ARGUMENT, "layer is null");
  l->blend = mode; return ok();
}
img_result_t img_layer_get_blend_mode(img_layer_t* layer, img_blend_mode_t* out_mode) {
  auto* l = U(layer);
  if (!l || !out_mode) return fail(IMG_ERR_INVALID_ARGUMENT, "null argument");
  *out_mode = l->blend; return ok();
}

img_result_t img_layer_set_locked(img_layer_t* layer, bool locked) {
  auto* l = U(layer);
  if (!l) return fail(IMG_ERR_INVALID_ARGUMENT, "layer is null");
  l->locked = locked; return ok();
}

img_result_t img_layer_reorder(img_layer_t* layer, int32_t new_index) {
  auto* l = U(layer);
  Document* d = doc_of(l);
  if (!l || !d) return fail(IMG_ERR_INVALID_ARGUMENT, "layer not attached");
  long idx = index_of(d, l);
  if (idx < 0) return fail(IMG_ERR_NOT_FOUND, "layer not found");
  int32_t n = std::max(0, std::min<int32_t>(new_index, int32_t(d->layers.size()) - 1));
  auto held = std::move(d->layers[idx]);
  d->layers.erase(d->layers.begin() + idx);
  d->layers.insert(d->layers.begin() + n, std::move(held));
  return ok();
}

img_result_t img_layer_get_image(img_layer_t* layer, img_image_t** out_image) {
  auto* l = U(layer);
  if (!l || !out_image) return fail(IMG_ERR_INVALID_ARGUMENT, "null argument");
  if (l->kind != IMG_LAYER_RASTER || !l->image)
    return fail(IMG_ERR_INVALID_ARGUMENT, "layer has no raster image");
  *out_image = H(l->image.get()); // borrowed; caller must not release
  return ok();
}

img_result_t img_layer_set_image_region(img_layer_t* layer, const img_rect_t* region,
                                        const img_image_t* src) {
  auto* l = U(layer);
  auto* s = U(const_cast<img_image_t*>(src));
  if (!l || !region || !s) return fail(IMG_ERR_INVALID_ARGUMENT, "null argument");
  if (l->kind != IMG_LAYER_RASTER || !l->image)
    return fail(IMG_ERR_INVALID_ARGUMENT, "layer has no raster image");
  for (uint32_t y = 0; y < region->h; ++y)
    for (uint32_t x = 0; x < region->w; ++x)
      l->image->set(region->x + int32_t(x), region->y + int32_t(y), s->get(x, y));
  return ok();
}

img_result_t img_adjustment_layer_configure(img_layer_t* layer,
                                             img_adjustment_type_t type,
                                             const void* params, size_t params_size) {
  auto* l = U(layer);
  if (!l || !params) return fail(IMG_ERR_INVALID_ARGUMENT, "null argument");
  if (l->kind != IMG_LAYER_ADJUSTMENT)
    return fail(IMG_ERR_INVALID_ARGUMENT, "not an adjustment layer");
  Adjustment& a = l->adjustment;
  a.type = type;
  switch (type) {
    case IMG_ADJ_EXPOSURE: {
      if (params_size < sizeof(img_exposure_params_t))
        return fail(IMG_ERR_INVALID_ARGUMENT, "exposure params too small");
      auto* p = static_cast<const img_exposure_params_t*>(params);
      a.stops = p->stops;
      break;
    }
    case IMG_ADJ_LEVELS:
    case IMG_ADJ_CURVES: {
      // MVP maps generic brightness/contrast params onto these slots.
      if (params_size < sizeof(img_brightness_contrast_params_t))
        return fail(IMG_ERR_INVALID_ARGUMENT, "brightness/contrast params too small");
      auto* p = static_cast<const img_brightness_contrast_params_t*>(params);
      a.brightness = p->brightness; a.contrast = p->contrast;
      break;
    }
    case IMG_ADJ_HUE_SATURATION: {
      if (params_size < sizeof(img_hue_saturation_params_t))
        return fail(IMG_ERR_INVALID_ARGUMENT, "hue/saturation params too small");
      auto* p = static_cast<const img_hue_saturation_params_t*>(params);
      a.hue_degrees = p->hue_degrees; a.saturation = p->saturation; a.lightness = p->lightness;
      break;
    }
    default:
      return fail(IMG_ERR_UNSUPPORTED_FORMAT, "adjustment type not supported in MVP");
  }
  a.configured = true;
  return ok();
}

} // extern "C"
