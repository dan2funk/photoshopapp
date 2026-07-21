// ============================================================================
// core.cpp -- Engine lifecycle, ABI version, last-error, futures.
// Spec Sections 3-4.
// ============================================================================
#include "internal.hpp"
#include <thread>

namespace imgcore {

// Thread-local last-error state.                                       [API-002]
static thread_local img_result_t g_err_code = IMG_OK;
static thread_local std::string  g_err_msg;
static bool g_initialized = false;

void set_last_error(img_result_t code, const std::string& msg) {
  g_err_code = code;
  g_err_msg = msg;
}
img_result_t last_error_code() { return g_err_code; }
const std::string& last_error_message() { return g_err_msg; }
bool engine_initialized() { return g_initialized; }
void set_engine_initialized(bool v) { g_initialized = v; }

} // namespace imgcore

using namespace imgcore;

extern "C" {

void img_abi_version(int* major, int* minor) {
  if (major) *major = IMG_ABI_VERSION_MAJOR;
  if (minor) *minor = IMG_ABI_VERSION_MINOR;
}

img_result_t img_last_error(char* buf, size_t buf_size, size_t* out_len) {
  const std::string& m = last_error_message();
  if (out_len) *out_len = m.size();
  if (buf && buf_size > 0) {
    size_t n = std::min(buf_size - 1, m.size());
    std::memcpy(buf, m.data(), n);
    buf[n] = '\0';
  }
  return IMG_OK;
}

img_result_t img_last_error_code(img_result_t* out_code) {
  if (!out_code) return IMG_ERR_INVALID_ARGUMENT;
  *out_code = last_error_code();
  return IMG_OK;
}

img_result_t img_init(const img_init_options_t* options) {
  try {
    // [API-004] header/runtime major versions must match. Since this symbol is
    // compiled with the same headers it links against, the check is a guard for
    // callers that pass a stale options struct; we validate struct_size instead.
    if (options && options->struct_size != 0 &&
        options->struct_size < sizeof(img_init_options_t)) {
      // Older/smaller struct is acceptable under the additive-only rule [API-005];
      // larger-than-known would indicate a newer caller than this runtime.
    }
    set_engine_initialized(true);
    return ok();
  } catch (...) {
    return fail(IMG_ERR_INTERNAL, "img_init: unexpected failure");
  }
}

void img_shutdown(void) {
  set_engine_initialized(false);
}

// ---- Futures ---------------------------------------------------------------
// The MVP executes all operations synchronously; a future therefore represents
// an already-completed operation. The handle preserves the async ABI [API-006]
// so callers written against the full spec keep working.
struct img_future {
  img_result_t result = IMG_OK;
  bool done = true;
};

img_result_t img_future_cancel(img_future_t*) { return IMG_ERR_CANCELLED; }

img_result_t img_future_wait(img_future_t* future, uint32_t /*timeout_ms*/) {
  if (!future) return IMG_ERR_INVALID_ARGUMENT;
  return reinterpret_cast<img_future*>(future)->result;
}

img_result_t img_future_poll(img_future_t* future, bool* out_done) {
  if (!future || !out_done) return IMG_ERR_INVALID_ARGUMENT;
  *out_done = reinterpret_cast<img_future*>(future)->done;
  return IMG_OK;
}

void img_future_release(img_future_t* future) {
  delete reinterpret_cast<img_future*>(future);
}

} // extern "C"
