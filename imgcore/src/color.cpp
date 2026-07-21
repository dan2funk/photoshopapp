// ============================================================================
// color.cpp -- Color profiles (spec Section 5.2), MVP fidelity.
// ============================================================================
#include "internal.hpp"

using namespace imgcore;

extern "C" {

img_result_t img_color_profile_from_builtin(img_builtin_profile_t builtin,
                                             img_color_profile_t** out_profile) {
  if (!out_profile) return fail(IMG_ERR_INVALID_ARGUMENT, "out_profile is null");
  auto* p = new ColorProfile();
  p->builtin = builtin;
  switch (builtin) {
    case IMG_PROFILE_SRGB:          p->name = "sRGB IEC61966-2.1"; p->is_linear = false; break;
    case IMG_PROFILE_ADOBE_RGB:     p->name = "Adobe RGB (1998)";  p->is_linear = false; break;
    case IMG_PROFILE_LINEAR_REC2020:p->name = "Linear Rec.2020";   p->is_linear = true;  break;
    case IMG_PROFILE_ACESCG:        p->name = "ACEScg";            p->is_linear = true;  break;
    case IMG_PROFILE_GRAY_GAMMA22:  p->name = "Gray Gamma 2.2";    p->is_linear = false; break;
    default:
      delete p;
      return fail(IMG_ERR_INVALID_ARGUMENT, "unknown builtin profile");
  }
  *out_profile = H(p);
  return ok();
}

img_result_t img_color_profile_load(const char* /*icc_path*/,
                                     img_color_profile_t** /*out_profile*/) {
  // Full ICC parsing (LittleCMS) is out of MVP scope.
  return fail(IMG_ERR_UNSUPPORTED_FORMAT,
              "ICC profile loading not available in MVP; use a builtin profile");
}

void img_color_profile_release(img_color_profile_t* profile) {
  delete U(profile);
}

img_result_t img_color_profile_name(img_color_profile_t* profile,
                                     char* buf, size_t buf_size, size_t* out_len) {
  auto* p = U(profile);
  if (!p) return fail(IMG_ERR_INVALID_ARGUMENT, "profile is null");
  if (out_len) *out_len = p->name.size();
  if (buf && buf_size > 0) {
    size_t n = std::min(buf_size - 1, p->name.size());
    std::memcpy(buf, p->name.data(), n);
    buf[n] = '\0';
  }
  return ok();
}

img_result_t img_color_convert_image(img_image_t* src,
                                      img_color_profile_t* dst_profile,
                                      img_render_intent_t /*intent*/,
                                      bool /*bpc*/,
                                      img_image_t** out_image) {
  // MVP: since all working buffers are held in the same scene-linear space,
  // a profile "conversion" re-tags the copy. Full colorimetric conversion
  // (matrix + TRC) is part of the Color Engine in the complete spec.
  auto* s = U(src);
  auto* dp = U(dst_profile);
  if (!s || !dp || !out_image)
    return fail(IMG_ERR_INVALID_ARGUMENT, "null argument to color_convert_image");
  auto* dstImg = new Image();
  dstImg->allocate(s->w, s->h);
  dstImg->format = s->format;
  dstImg->tiles = s->tiles;
  dstImg->profile = std::make_shared<ColorProfile>(*dp);
  *out_image = H(dstImg);
  return ok();
}

} // extern "C"
