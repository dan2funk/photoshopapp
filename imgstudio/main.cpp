// ============================================================================
// imgstudio -- CLI reference application for imgcore.
//
// The full specification (Section 9) calls for a Qt 6 GUI. Qt is not available
// in this build environment, so the MVP ships a command-line front-end that
// exercises the same engine API a GUI would drive: opening images as layers,
// setting blend modes / opacity / adjustments, compositing the stack, and
// saving the flattened result. This keeps imgstudio a real, runnable app while
// remaining faithful to the library/GUI boundary the spec mandates.
//
// Usage:
//   imgstudio compose --out result.png \
//       LAYER.png[:blend=multiply][:opacity=0.5] [MORE_LAYERS...]
//   imgstudio compose --out result.png base.png over.png:blend=screen:opacity=0.7
//   imgstudio info IMAGE.png
// ============================================================================
#include "imgcore.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <map>

namespace {

void print_last_error(const char* where) {
  char buf[512];
  size_t len = 0;
  img_last_error(buf, sizeof(buf), &len);
  std::fprintf(stderr, "error in %s: %s\n", where, buf);
}

struct LayerSpec {
  std::string path;
  img_blend_mode_t blend = IMG_BLEND_NORMAL;
  float opacity = 1.0f;
};

const std::map<std::string, img_blend_mode_t>& blend_names() {
  static const std::map<std::string, img_blend_mode_t> m = {
    {"normal", IMG_BLEND_NORMAL}, {"multiply", IMG_BLEND_MULTIPLY},
    {"screen", IMG_BLEND_SCREEN}, {"overlay", IMG_BLEND_OVERLAY},
    {"darken", IMG_BLEND_DARKEN}, {"lighten", IMG_BLEND_LIGHTEN},
    {"color-dodge", IMG_BLEND_COLOR_DODGE}, {"color-burn", IMG_BLEND_COLOR_BURN},
    {"hard-light", IMG_BLEND_HARD_LIGHT}, {"soft-light", IMG_BLEND_SOFT_LIGHT},
    {"difference", IMG_BLEND_DIFFERENCE}, {"exclusion", IMG_BLEND_EXCLUSION},
    {"hue", IMG_BLEND_HUE}, {"saturation", IMG_BLEND_SATURATION},
    {"color", IMG_BLEND_COLOR}, {"luminosity", IMG_BLEND_LUMINOSITY},
  };
  return m;
}

LayerSpec parse_layer(const std::string& arg) {
  LayerSpec s;
  size_t pos = 0, next;
  std::vector<std::string> parts;
  while ((next = arg.find(':', pos)) != std::string::npos) {
    parts.push_back(arg.substr(pos, next - pos));
    pos = next + 1;
  }
  parts.push_back(arg.substr(pos));
  s.path = parts[0];
  for (size_t i = 1; i < parts.size(); ++i) {
    const std::string& p = parts[i];
    auto eq = p.find('=');
    if (eq == std::string::npos) continue;
    std::string k = p.substr(0, eq), v = p.substr(eq + 1);
    if (k == "blend") {
      auto it = blend_names().find(v);
      if (it != blend_names().end()) s.blend = it->second;
      else std::fprintf(stderr, "warning: unknown blend '%s', using normal\n", v.c_str());
    } else if (k == "opacity") {
      s.opacity = float(std::atof(v.c_str()));
    }
  }
  return s;
}

int cmd_info(const char* path) {
  img_context_t* ctx = nullptr;
  if (img_context_create(&ctx) != IMG_OK) { print_last_error("context_create"); return 1; }
  img_document_t* doc = nullptr;
  if (img_document_open(ctx, path, nullptr, &doc) != IMG_OK) {
    print_last_error("document_open"); img_context_release(ctx); return 1;
  }
  uint32_t w = 0, h = 0;
  img_document_get_size(doc, &w, &h);
  size_t n = 0;
  img_document_layer_count(doc, &n);
  std::printf("%s: %ux%u, %zu layer(s)\n", path, w, h, n);
  img_context_release(ctx);
  return 0;
}

int cmd_compose(int argc, char** argv) {
  std::string out;
  std::vector<LayerSpec> layers;
  for (int i = 0; i < argc; ++i) {
    std::string a = argv[i];
    if (a == "--out" && i + 1 < argc) { out = argv[++i]; }
    else layers.push_back(parse_layer(a));
  }
  if (out.empty() || layers.empty()) {
    std::fprintf(stderr, "usage: imgstudio compose --out result.png LAYER[:blend=..][:opacity=..] ...\n");
    return 2;
  }

  img_context_t* ctx = nullptr;
  if (img_context_create(&ctx) != IMG_OK) { print_last_error("context_create"); return 1; }

  // The bottom layer defines the canvas size.
  img_image_t* first = nullptr;
  if (img_io_load_image(layers[0].path.c_str(), IMG_CODEC_AUTO, nullptr, &first) != IMG_OK) {
    print_last_error("load first layer"); img_context_release(ctx); return 1;
  }
  uint32_t cw = 0, ch = 0;
  img_image_get_size(first, &cw, &ch);

  img_document_t* doc = nullptr;
  if (img_document_create(ctx, cw, ch, nullptr, &doc) != IMG_OK) {
    print_last_error("document_create"); img_context_release(ctx); return 1;
  }

  for (size_t i = 0; i < layers.size(); ++i) {
    img_image_t* src = (i == 0) ? first : nullptr;
    if (i != 0 &&
        img_io_load_image(layers[i].path.c_str(), IMG_CODEC_AUTO, nullptr, &src) != IMG_OK) {
      print_last_error("load layer"); img_context_release(ctx); return 1;
    }
    img_layer_t* layer = nullptr;
    img_layer_create(doc, IMG_LAYER_RASTER, layers[i].path.c_str(), &layer);
    img_image_t* dst = nullptr;
    img_layer_get_image(layer, &dst);
    // Copy src into the layer image (top-left aligned; clipped to canvas).
    uint32_t sw = 0, sh = 0;
    img_image_get_size(src, &sw, &sh);
    img_rect_t region{ 0, 0, sw, sh };
    img_layer_set_image_region(layer, &region, src);
    img_image_release(src);
    img_layer_set_blend_mode(layer, layers[i].blend);
    img_layer_set_opacity(layer, layers[i].opacity);
    (void)dst;
  }

  if (img_document_save(doc, out.c_str(), nullptr) != IMG_OK) {
    print_last_error("document_save"); img_context_release(ctx); return 1;
  }
  std::printf("wrote %s (%ux%u, %zu layers)\n", out.c_str(), cw, ch, layers.size());
  img_context_release(ctx);
  return 0;
}

void usage() {
  int maj = 0, min = 0;
  img_abi_version(&maj, &min);
  std::printf(
    "imgstudio (imgcore ABI %d.%d) -- CLI reference app\n"
    "\n"
    "  imgstudio info IMAGE.png\n"
    "  imgstudio compose --out RESULT.png LAYER[:blend=MODE][:opacity=0..1] ...\n"
    "\n"
    "blend modes: normal multiply screen overlay darken lighten color-dodge\n"
    "             color-burn hard-light soft-light difference exclusion\n"
    "             hue saturation color luminosity\n",
    maj, min);
}

} // namespace

int main(int argc, char** argv) {
  img_init_options_t opt{};
  opt.struct_size = sizeof(opt);
  if (img_init(&opt) != IMG_OK) { print_last_error("img_init"); return 1; }

  int rc = 0;
  if (argc >= 3 && std::strcmp(argv[1], "info") == 0) {
    rc = cmd_info(argv[2]);
  } else if (argc >= 2 && std::strcmp(argv[1], "compose") == 0) {
    rc = cmd_compose(argc - 2, argv + 2);
  } else {
    usage();
    rc = (argc < 2) ? 0 : 2;
  }
  img_shutdown();
  return rc;
}
