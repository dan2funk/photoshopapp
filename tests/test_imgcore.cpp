// ============================================================================
// test_imgcore.cpp -- Unit/integration tests for the imgcore MVP.
// Maps to spec requirement IDs where applicable. Zero external test deps.
// ============================================================================
#include "imgcore.h"

#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <string>
#include <vector>

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond, msg) do { \
  ++g_checks; \
  if (!(cond)) { ++g_failures; std::printf("  FAIL: %s (%s:%d)\n", msg, __FILE__, __LINE__); } \
} while (0)

#define CHECK_OK(expr, msg) do { \
  ++g_checks; \
  img_result_t _r = (expr); \
  if (_r != IMG_OK) { ++g_failures; \
    char _b[256]; size_t _l=0; img_last_error(_b, sizeof(_b), &_l); \
    std::printf("  FAIL: %s -> result %d: %s (%s:%d)\n", msg, (int)_r, _b, __FILE__, __LINE__); } \
} while (0)

static bool nearf(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) < eps; }

// --- helpers ----------------------------------------------------------------
static img_image_t* make_solid(uint32_t w, uint32_t h, float r, float g, float b, float a) {
  img_image_t* img = nullptr;
  img_image_create(w, h, IMG_FORMAT_RGBA_F32, nullptr, &img);
  img_image_fill(img, r, g, b, a); // premultiplied internally
  return img;
}

static img_result_t make_layer_from_solid(img_document_t* doc, img_layer_kind_t kind,
                                           const char* name, img_layer_t** out) {
  return img_layer_create(doc, kind, name, out);
}

// [API-004] version query
static void test_version() {
  std::printf("test_version\n");
  int maj = -1, min = -1;
  img_abi_version(&maj, &min);
  CHECK(maj == IMG_ABI_VERSION_MAJOR, "abi major matches header");
  CHECK(min == IMG_ABI_VERSION_MINOR, "abi minor matches header");
}

// [API-001/002] error channel + last-error
static void test_error_channel() {
  std::printf("test_error_channel\n");
  img_result_t r = img_image_create(0, 0, IMG_FORMAT_RGBA_F32, nullptr, nullptr);
  CHECK(r == IMG_ERR_INVALID_ARGUMENT, "null out returns invalid argument");
  img_result_t code = IMG_OK;
  img_last_error_code(&code);
  CHECK(code == IMG_ERR_INVALID_ARGUMENT, "last-error code recorded");
  char buf[128]; size_t len = 0;
  img_last_error(buf, sizeof(buf), &len);
  CHECK(len > 0, "last-error message non-empty");
}

// image round-trip through the tiled buffer + read/write region
static void test_image_readwrite() {
  std::printf("test_image_readwrite\n");
  img_image_t* img = make_solid(300, 300, 0.5f, 0.25f, 0.75f, 1.0f); // spans multiple tiles
  uint32_t w = 0, h = 0;
  CHECK_OK(img_image_get_size(img, &w, &h), "get_size");
  CHECK(w == 300 && h == 300, "size preserved");

  // read a region straddling a tile boundary (IMG_TILE_SIZE = 256)
  img_rect_t rgn{ 250, 250, 10, 10 };
  std::vector<float> buf(size_t(10) * 10 * 4);
  CHECK_OK(img_image_read_region(img, &rgn, buf.data(), buf.size() * sizeof(float), 0),
           "read_region across tile boundary");
  // premultiplied by alpha=1 => values unchanged
  CHECK(nearf(buf[0], 0.5f), "R preserved across tiles");
  CHECK(nearf(buf[1], 0.25f), "G preserved across tiles");
  CHECK(nearf(buf[2], 0.75f), "B preserved across tiles");
  img_image_release(img);
}

// [API-010] zero-copy tile lock returns a pointer into the store
static void test_zero_copy_lock() {
  std::printf("test_zero_copy_lock\n");
  img_image_t* img = make_solid(256, 256, 1.0f, 0.0f, 0.0f, 1.0f);
  void* p1 = nullptr; size_t stride = 0;
  CHECK_OK(img_image_lock_tile(img, 0, 0, IMG_LOCK_READ_WRITE, &p1, &stride), "lock tile");
  CHECK(p1 != nullptr, "tile pointer non-null");
  CHECK(stride == size_t(IMG_TILE_SIZE) * 4 * sizeof(float), "tile stride correct");
  // mutate through the pointer, then confirm it is visible without a copy
  float* px = static_cast<float*>(p1);
  px[0] = 0.123f; // R of pixel (0,0), premultiplied
  img_image_unlock_tile(img, 0, 0);
  void* p2 = nullptr;
  img_image_lock_tile(img, 0, 0, IMG_LOCK_READ, &p2, &stride);
  CHECK(p1 == p2, "lock returns same backing pointer (zero-copy)");
  CHECK(nearf(static_cast<float*>(p2)[0], 0.123f), "mutation visible without copy");
  img_image_unlock_tile(img, 0, 0);
  img_image_release(img);
}

// compositing: NORMAL source-over
static void test_composite_normal() {
  std::printf("test_composite_normal\n");
  img_context_t* ctx = nullptr;
  img_context_create(&ctx);
  img_document_t* doc = nullptr;
  img_document_create(ctx, 4, 4, nullptr, &doc);

  img_layer_t* bg = nullptr; make_layer_from_solid(doc, IMG_LAYER_RASTER, "bg", &bg);
  img_image_t* bgimg = nullptr; img_layer_get_image(bg, &bgimg);
  img_image_fill(bgimg, 1.0f, 0.0f, 0.0f, 1.0f); // opaque red

  img_layer_t* fg = nullptr; make_layer_from_solid(doc, IMG_LAYER_RASTER, "fg", &fg);
  img_image_t* fgimg = nullptr; img_layer_get_image(fg, &fgimg);
  img_image_fill(fgimg, 0.0f, 0.0f, 1.0f, 0.5f); // 50% blue

  img_image_t* flat = nullptr;
  CHECK_OK(img_document_flatten(doc, &flat), "flatten");
  img_rect_t r{ 0, 0, 1, 1 };
  float px[4];
  img_image_read_region(flat, &r, px, sizeof(px), 0);
  // result premultiplied: 0.5*blue over opaque red => R=0.5, B=0.5, A=1
  CHECK(nearf(px[0], 0.5f), "normal: red backdrop half-covered");
  CHECK(nearf(px[2], 0.5f), "normal: blue source contributes 0.5");
  CHECK(nearf(px[3], 1.0f), "normal: result opaque");
  img_image_release(flat);
  img_context_release(ctx);
}

// compositing: MULTIPLY of two opaque greys
static void test_composite_multiply() {
  std::printf("test_composite_multiply\n");
  img_context_t* ctx = nullptr; img_context_create(&ctx);
  img_document_t* doc = nullptr; img_document_create(ctx, 2, 2, nullptr, &doc);

  img_layer_t* bg = nullptr; img_layer_create(doc, IMG_LAYER_RASTER, "bg", &bg);
  img_image_t* bgimg = nullptr; img_layer_get_image(bg, &bgimg);
  img_image_fill(bgimg, 0.6f, 0.6f, 0.6f, 1.0f);

  img_layer_t* fg = nullptr; img_layer_create(doc, IMG_LAYER_RASTER, "fg", &fg);
  img_image_t* fgimg = nullptr; img_layer_get_image(fg, &fgimg);
  img_image_fill(fgimg, 0.5f, 0.5f, 0.5f, 1.0f);
  img_layer_set_blend_mode(fg, IMG_BLEND_MULTIPLY);

  img_image_t* flat = nullptr; img_document_flatten(doc, &flat);
  img_rect_t r{ 0, 0, 1, 1 }; float px[4];
  img_image_read_region(flat, &r, px, sizeof(px), 0);
  CHECK(nearf(px[0], 0.3f), "multiply: 0.6*0.5 = 0.3");
  img_image_release(flat);
  img_context_release(ctx);
}

// opacity + visibility
static void test_opacity_visibility() {
  std::printf("test_opacity_visibility\n");
  img_context_t* ctx = nullptr; img_context_create(&ctx);
  img_document_t* doc = nullptr; img_document_create(ctx, 2, 2, nullptr, &doc);
  img_layer_t* bg = nullptr; img_layer_create(doc, IMG_LAYER_RASTER, "bg", &bg);
  img_image_t* bgimg = nullptr; img_layer_get_image(bg, &bgimg);
  img_image_fill(bgimg, 1.0f, 1.0f, 1.0f, 1.0f);

  img_layer_t* fg = nullptr; img_layer_create(doc, IMG_LAYER_RASTER, "fg", &fg);
  img_image_t* fgimg = nullptr; img_layer_get_image(fg, &fgimg);
  img_image_fill(fgimg, 0.0f, 0.0f, 0.0f, 1.0f);
  img_layer_set_visible(fg, false); // hidden -> backdrop shows through

  img_image_t* flat = nullptr; img_document_flatten(doc, &flat);
  img_rect_t r{ 0, 0, 1, 1 }; float px[4];
  img_image_read_region(flat, &r, px, sizeof(px), 0);
  CHECK(nearf(px[0], 1.0f), "hidden layer does not composite");
  img_image_release(flat);
  img_context_release(ctx);
}

// adjustment layer: exposure +1 stop doubles linear light
static void test_adjustment_exposure() {
  std::printf("test_adjustment_exposure\n");
  img_context_t* ctx = nullptr; img_context_create(&ctx);
  img_document_t* doc = nullptr; img_document_create(ctx, 2, 2, nullptr, &doc);
  img_layer_t* bg = nullptr; img_layer_create(doc, IMG_LAYER_RASTER, "bg", &bg);
  img_image_t* bgimg = nullptr; img_layer_get_image(bg, &bgimg);
  img_image_fill(bgimg, 0.2f, 0.2f, 0.2f, 1.0f);

  img_layer_t* adj = nullptr; img_layer_create(doc, IMG_LAYER_ADJUSTMENT, "expose", &adj);
  img_exposure_params_t ep{}; ep.struct_size = sizeof(ep); ep.stops = 1.0f;
  CHECK_OK(img_adjustment_layer_configure(adj, IMG_ADJ_EXPOSURE, &ep, sizeof(ep)),
           "configure exposure");

  img_image_t* flat = nullptr; img_document_flatten(doc, &flat);
  img_rect_t r{ 0, 0, 1, 1 }; float px[4];
  img_image_read_region(flat, &r, px, sizeof(px), 0);
  CHECK(nearf(px[0], 0.4f), "exposure +1 stop: 0.2 -> 0.4");
  img_image_release(flat);
  img_context_release(ctx);
}

// PNG round-trip: save a composite and reload it, checking sRGB round-trip
static void test_png_roundtrip() {
  std::printf("test_png_roundtrip\n");
  img_context_t* ctx = nullptr; img_context_create(&ctx);
  img_document_t* doc = nullptr; img_document_create(ctx, 16, 16, nullptr, &doc);
  img_layer_t* bg = nullptr; img_layer_create(doc, IMG_LAYER_RASTER, "bg", &bg);
  img_image_t* bgimg = nullptr; img_layer_get_image(bg, &bgimg);
  img_image_fill(bgimg, 0.5f, 0.25f, 0.75f, 1.0f); // linear values

  const char* path = "test_roundtrip.png";
  CHECK_OK(img_document_save(doc, path, nullptr), "save png");

  img_context_t* ctx2 = nullptr; img_context_create(&ctx2);
  img_document_t* doc2 = nullptr;
  CHECK_OK(img_document_open(ctx2, path, nullptr, &doc2), "open png");
  uint32_t w = 0, h = 0; img_document_get_size(doc2, &w, &h);
  CHECK(w == 16 && h == 16, "reopened size matches");

  img_image_t* flat = nullptr; img_document_flatten(doc2, &flat);
  img_rect_t r{ 0, 0, 1, 1 }; float px[4];
  img_image_read_region(flat, &r, px, sizeof(px), 0);
  // 8-bit sRGB round-trip tolerance is coarse near these values.
  CHECK(nearf(px[0], 0.5f, 0.02f), "R survives sRGB 8-bit round-trip");
  CHECK(nearf(px[1], 0.25f, 0.02f), "G survives sRGB 8-bit round-trip");
  CHECK(nearf(px[2], 0.75f, 0.02f), "B survives sRGB 8-bit round-trip");
  img_image_release(flat);
  img_context_release(ctx);
  img_context_release(ctx2);
  std::remove(path);
}

// layer stack operations: create/reorder/duplicate/delete
static void test_layer_ops() {
  std::printf("test_layer_ops\n");
  img_context_t* ctx = nullptr; img_context_create(&ctx);
  img_document_t* doc = nullptr; img_document_create(ctx, 8, 8, nullptr, &doc);
  img_layer_t* a = nullptr; img_layer_create(doc, IMG_LAYER_RASTER, "a", &a);
  img_layer_t* b = nullptr; img_layer_create(doc, IMG_LAYER_RASTER, "b", &b);
  size_t n = 0; img_document_layer_count(doc, &n);
  CHECK(n == 2, "two layers created");

  img_layer_t* dup = nullptr;
  CHECK_OK(img_layer_duplicate(a, &dup), "duplicate layer");
  img_document_layer_count(doc, &n);
  CHECK(n == 3, "duplicate added");

  CHECK_OK(img_layer_reorder(b, 0), "reorder to bottom");
  img_layer_t* bottom = nullptr; img_document_get_layer(doc, 0, &bottom);
  char name[64]; size_t len = 0; img_layer_get_name(bottom, name, sizeof(name), &len);
  CHECK(std::string(name) == "b", "b is now bottom layer");

  CHECK_OK(img_layer_delete(dup), "delete layer");
  img_document_layer_count(doc, &n);
  CHECK(n == 2, "delete removed a layer");
  img_context_release(ctx);
}

int main() {
  img_init_options_t opt{}; opt.struct_size = sizeof(opt);
  if (img_init(&opt) != IMG_OK) { std::printf("img_init failed\n"); return 1; }

  test_version();
  test_error_channel();
  test_image_readwrite();
  test_zero_copy_lock();
  test_composite_normal();
  test_composite_multiply();
  test_opacity_visibility();
  test_adjustment_exposure();
  test_png_roundtrip();
  test_layer_ops();

  img_shutdown();
  std::printf("\n%d checks, %d failure(s)\n", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
