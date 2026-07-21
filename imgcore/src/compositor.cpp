// ============================================================================
// compositor.cpp -- Layer-stack evaluation (spec Section 4: DAG evaluator).
//
// The user-facing layer stack is evaluated bottom-to-top into a single
// premultiplied-linear RGBA buffer. Raster layers are blended with their blend
// mode and opacity; adjustment layers transform the accumulated result below
// them (the standard non-destructive-adjustment model).
//
// Blend math operates on straight (un-premultiplied) color, then re-composites
// with source-over using the general Porter-Duff / photoshop separable-blend
// formulation:
//   Cr = (1 - ab)*Cs + ab*B(Cb, Cs)      [separable blends]
//   result = Cs_over_Cb with the blended source color
// All 16 spec blend modes are implemented (12 separable + 4 non-separable HSL).
// ============================================================================
#include "internal.hpp"

using namespace imgcore;

namespace {

struct Col { float r, g, b; };

inline float clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

// ---- Separable blend functions (operate per-channel on straight color) -----
inline float b_multiply(float b, float s)   { return b * s; }
inline float b_screen(float b, float s)     { return b + s - b * s; }
inline float b_overlay(float b, float s)    { return b <= 0.5f ? 2*b*s : 1 - 2*(1-b)*(1-s); }
inline float b_darken(float b, float s)     { return std::min(b, s); }
inline float b_lighten(float b, float s)    { return std::max(b, s); }
inline float b_color_dodge(float b, float s){ return s >= 1 ? 1 : std::min(1.0f, b / (1 - s)); }
inline float b_color_burn(float b, float s) { return s <= 0 ? 0 : 1 - std::min(1.0f, (1 - b) / s); }
inline float b_hard_light(float b, float s) { return b_overlay(s, b); }
inline float b_soft_light(float b, float s) {
  if (s <= 0.5f) return b - (1 - 2*s) * b * (1 - b);
  float d = (b <= 0.25f) ? ((16*b - 12)*b + 4)*b : std::sqrt(b);
  return b + (2*s - 1) * (d - b);
}
inline float b_difference(float b, float s) { return std::fabs(b - s); }
inline float b_exclusion(float b, float s)  { return b + s - 2*b*s; }

float separable(img_blend_mode_t mode, float b, float s) {
  switch (mode) {
    case IMG_BLEND_MULTIPLY:    return b_multiply(b, s);
    case IMG_BLEND_SCREEN:      return b_screen(b, s);
    case IMG_BLEND_OVERLAY:     return b_overlay(b, s);
    case IMG_BLEND_DARKEN:      return b_darken(b, s);
    case IMG_BLEND_LIGHTEN:     return b_lighten(b, s);
    case IMG_BLEND_COLOR_DODGE: return b_color_dodge(b, s);
    case IMG_BLEND_COLOR_BURN:  return b_color_burn(b, s);
    case IMG_BLEND_HARD_LIGHT:  return b_hard_light(b, s);
    case IMG_BLEND_SOFT_LIGHT:  return b_soft_light(b, s);
    case IMG_BLEND_DIFFERENCE:  return b_difference(b, s);
    case IMG_BLEND_EXCLUSION:   return b_exclusion(b, s);
    default:                    return s; // NORMAL
  }
}

// ---- Non-separable (HSL) blends -- W3C compositing formulation --------------
inline float lum(Col c) { return 0.3f*c.r + 0.59f*c.g + 0.11f*c.b; }
Col clip_color(Col c) {
  float l = lum(c);
  float n = std::min({c.r, c.g, c.b});
  float x = std::max({c.r, c.g, c.b});
  if (n < 0) {
    float d = l - n; if (d != 0) { c.r = l + (c.r-l)*l/d; c.g = l + (c.g-l)*l/d; c.b = l + (c.b-l)*l/d; }
  }
  if (x > 1) {
    float d = x - l; if (d != 0) { c.r = l + (c.r-l)*(1-l)/d; c.g = l + (c.g-l)*(1-l)/d; c.b = l + (c.b-l)*(1-l)/d; }
  }
  return c;
}
Col set_lum(Col c, float l) { float d = l - lum(c); c.r+=d; c.g+=d; c.b+=d; return clip_color(c); }
inline float sat(Col c) { return std::max({c.r,c.g,c.b}) - std::min({c.r,c.g,c.b}); }
Col set_sat(Col c, float s) {
  float* v[3] = { &c.r, &c.g, &c.b };
  // sort indices by value
  int mn=0, md=1, mx=2;
  if (*v[mn] > *v[md]) std::swap(mn, md);
  if (*v[md] > *v[mx]) std::swap(md, mx);
  if (*v[mn] > *v[md]) std::swap(mn, md);
  if (*v[mx] > *v[mn]) {
    *v[md] = (*v[md] - *v[mn]) * s / (*v[mx] - *v[mn]);
    *v[mx] = s;
  } else { *v[md] = 0; *v[mx] = 0; }
  *v[mn] = 0;
  return c;
}

Col non_separable(img_blend_mode_t mode, Col b, Col s) {
  switch (mode) {
    case IMG_BLEND_HUE:        return set_lum(set_sat(s, sat(b)), lum(b));
    case IMG_BLEND_SATURATION: return set_lum(set_sat(b, sat(s)), lum(b));
    case IMG_BLEND_COLOR:      return set_lum(s, lum(b));
    case IMG_BLEND_LUMINOSITY: return set_lum(b, lum(s));
    default:                   return s;
  }
}

bool is_hsl(img_blend_mode_t m) {
  return m == IMG_BLEND_HUE || m == IMG_BLEND_SATURATION ||
         m == IMG_BLEND_COLOR || m == IMG_BLEND_LUMINOSITY;
}

// Blend premultiplied source `S` (with opacity applied) over premultiplied
// backdrop `B`, using the given blend mode. Returns premultiplied result.
RGBA blend_over(const RGBA& B, RGBA S, img_blend_mode_t mode) {
  if (S.a <= 0.0f) return B;
  // Un-premultiply both to straight color for the blend function.
  Col cs{ S.r / S.a, S.g / S.a, S.b / S.a };
  Col cb = (B.a > 0) ? Col{ B.r / B.a, B.g / B.a, B.b / B.a } : Col{0,0,0};

  Col mixed;
  if (is_hsl(mode)) mixed = non_separable(mode, cb, cs);
  else { mixed.r = separable(mode, cb.r, cs.r);
         mixed.g = separable(mode, cb.g, cs.g);
         mixed.b = separable(mode, cb.b, cs.b); }

  // Per the compositing spec, the effective source color is a mix of the raw
  // source and the blended result weighted by the backdrop alpha:
  //   Cs' = (1 - ab)*Cs + ab*Blend(Cb,Cs)
  float ab = B.a;
  Col eff{ (1-ab)*cs.r + ab*mixed.r,
           (1-ab)*cs.g + ab*mixed.g,
           (1-ab)*cs.b + ab*mixed.b };

  // Source-over with straight `eff` at source alpha S.a over backdrop.
  float as = S.a;
  float ao = as + ab * (1 - as);
  RGBA out;
  out.a = ao;
  // premultiplied source-over: out = S_pm_eff + B*(1-as)
  out.r = eff.r * as + B.r * (1 - as);
  out.g = eff.g * as + B.g * (1 - as);
  out.b = eff.b * as + B.b * (1 - as);
  return out;
}

} // namespace

namespace imgcore {

// ---- Adjustment evaluation -------------------------------------------------
// Operates on a premultiplied-linear pixel. Un-premultiplies, transforms the
// straight color, re-premultiplies. Alpha is preserved.
RGBA apply_adjustment(const Adjustment& adj, RGBA src) {
  if (!adj.configured || src.a <= 0.0f) {
    if (src.a <= 0.0f) return src;
  }
  float a = src.a;
  float r = a > 0 ? src.r / a : 0, g = a > 0 ? src.g / a : 0, b = a > 0 ? src.b / a : 0;

  switch (adj.type) {
    case IMG_ADJ_EXPOSURE: {
      float m = std::pow(2.0f, adj.stops);
      r *= m; g *= m; b *= m;
      break;
    }
    case IMG_ADJ_LEVELS:
    case IMG_ADJ_CURVES: {
      // brightness (additive) then contrast (about mid-grey 0.18 linear).
      r += adj.brightness; g += adj.brightness; b += adj.brightness;
      float c = 1.0f + adj.contrast;
      const float pivot = 0.18f;
      r = (r - pivot) * c + pivot;
      g = (g - pivot) * c + pivot;
      b = (b - pivot) * c + pivot;
      break;
    }
    case IMG_ADJ_HUE_SATURATION: {
      // Desaturate toward luma for saturation<0, boost for >0; lightness add.
      float luma = 0.2126f*r + 0.7152f*g + 0.0722f*b;
      float s = 1.0f + adj.saturation;
      r = luma + (r - luma) * s;
      g = luma + (g - luma) * s;
      b = luma + (b - luma) * s;
      r += adj.lightness; g += adj.lightness; b += adj.lightness;
      // Hue rotation is approximated as identity in the MVP (documented).
      break;
    }
    default: break;
  }
  r = std::max(0.0f, r); g = std::max(0.0f, g); b = std::max(0.0f, b);
  return RGBA{ r * a, g * a, b * a, a };
}

// ---- Full document composite -----------------------------------------------
img_result_t composite_document(Document* doc, Image& out) {
  if (!doc) return fail(IMG_ERR_INVALID_ARGUMENT, "doc is null");
  out.allocate(doc->w, doc->h);
  out.format = IMG_FORMAT_RGBA_F32;
  out.profile = doc->profile;

  img_context_t* ctxh = doc->ctx;
  Context* ctx = ctxh ? U(ctxh) : nullptr;

  size_t total = size_t(doc->w) * doc->h;
  size_t done = 0;

  for (uint32_t y = 0; y < doc->h; ++y) {
    for (uint32_t x = 0; x < doc->w; ++x) {
      RGBA acc{}; // transparent backdrop
      for (auto& lp : doc->layers) {
        Layer* l = lp.get();
        if (!l->visible || l->opacity <= 0.0f) continue;
        if (l->kind == IMG_LAYER_ADJUSTMENT) {
          if (!l->adjustment.configured) continue;
          RGBA adjusted = apply_adjustment(l->adjustment, acc);
          // Adjustment opacity blends between original and adjusted result.
          float op = l->opacity;
          acc.r = acc.r*(1-op) + adjusted.r*op;
          acc.g = acc.g*(1-op) + adjusted.g*op;
          acc.b = acc.b*(1-op) + adjusted.b*op;
          acc.a = acc.a*(1-op) + adjusted.a*op;
        } else if (l->image) {
          RGBA s = l->image->get(x, y);
          s.r *= l->opacity; s.g *= l->opacity; s.b *= l->opacity; s.a *= l->opacity;
          acc = blend_over(acc, s, l->blend);
        }
      }
      out.set(x, y, acc);
    }
    done += doc->w;
    if (ctx && ctx->progress && (y % 32 == 0))
      ctx->progress(float(done) / float(total ? total : 1), ctx->progress_user);
  }
  if (ctx && ctx->progress) ctx->progress(1.0f, ctx->progress_user);
  return ok();
}

} // namespace imgcore
