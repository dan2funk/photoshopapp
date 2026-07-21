"""
imgcore-py -- Python binding for the imgcore headless engine.

The full specification (Section 2) calls for a pybind11 binding. Because
imgcore already exposes a clean, stable C ABI, the MVP binding is implemented
with the standard-library ``ctypes`` module: no build step, no extra
dependency, and it exercises the exact same ABI a pybind11 layer would wrap.

Example
-------
    import imgcore
    eng = imgcore.Engine()                       # img_init
    ctx = eng.context()
    doc = ctx.create_document(256, 256)
    bg  = doc.add_layer("bg")
    bg.image.fill(0.1, 0.1, 0.12, 1.0)
    fg  = doc.add_layer("fg")
    fg.image.fill(0.9, 0.3, 0.2, 1.0)
    fg.blend_mode = imgcore.BLEND_SCREEN
    fg.opacity = 0.7
    doc.save("out.png")
"""
from __future__ import annotations

import ctypes as C
import os
import sys
from ctypes import c_char_p, c_void_p, c_uint32, c_int32, c_float, c_size_t, c_bool, c_int, POINTER, byref

# --- result codes ------------------------------------------------------------
IMG_OK = 0

# --- blend modes (mirror img_blend_mode enum order) --------------------------
(BLEND_NORMAL, BLEND_MULTIPLY, BLEND_SCREEN, BLEND_OVERLAY,
 BLEND_DARKEN, BLEND_LIGHTEN, BLEND_COLOR_DODGE, BLEND_COLOR_BURN,
 BLEND_HARD_LIGHT, BLEND_SOFT_LIGHT, BLEND_DIFFERENCE, BLEND_EXCLUSION,
 BLEND_HUE, BLEND_SATURATION, BLEND_COLOR, BLEND_LUMINOSITY) = range(16)

# --- layer kinds -------------------------------------------------------------
LAYER_RASTER, LAYER_ADJUSTMENT = 0, 1

# --- adjustment types --------------------------------------------------------
(ADJ_CURVES, ADJ_LEVELS, ADJ_HUE_SATURATION, ADJ_COLOR_BALANCE,
 ADJ_EXPOSURE, ADJ_BLACK_WHITE, ADJ_CHANNEL_MIXER, ADJ_SELECTIVE_COLOR) = range(8)

CODEC_AUTO = 0


def _find_library() -> str:
    """Locate libimgcore built by CMake, or honour IMGCORE_LIB."""
    env = os.environ.get("IMGCORE_LIB")
    if env and os.path.exists(env):
        return env
    names = ["libimgcore.so", "libimgcore.dylib", "imgcore.dll"]
    here = os.path.dirname(os.path.abspath(__file__))
    roots = [
        os.path.join(here, "..", "build", "imgcore"),
        os.path.join(here, "..", "build"),
        os.path.join(here, "..", "..", "build", "imgcore"),
        os.getcwd(),
    ]
    for root in roots:
        for n in names:
            p = os.path.join(root, n)
            if os.path.exists(p):
                return p
    raise FileNotFoundError(
        "libimgcore not found. Build the project (cmake --build build) or set "
        "IMGCORE_LIB to the shared library path. Note: build imgcore as a shared "
        "library (BUILD_SHARED_LIBS=ON) for the Python binding.")


class _InitOptions(C.Structure):
    _fields_ = [
        ("struct_size", c_size_t),
        ("scratch_dir", c_char_p),
        ("memory_budget_bytes", c_size_t),
        ("enable_gpu", c_bool),
        ("worker_thread_count", c_int),
    ]


class _Rect(C.Structure):
    _fields_ = [("x", c_int32), ("y", c_int32), ("w", c_uint32), ("h", c_uint32)]


class _ExposureParams(C.Structure):
    _fields_ = [("struct_size", c_size_t), ("stops", c_float)]


class _BrightnessContrast(C.Structure):
    _fields_ = [("struct_size", c_size_t), ("brightness", c_float), ("contrast", c_float)]


class ImgError(RuntimeError):
    pass


class _Lib:
    """Thin ctypes declaration layer over the C ABI."""

    def __init__(self, path: str):
        self.lib = C.CDLL(path)
        L = self.lib

        def sig(name, restype, argtypes):
            fn = getattr(L, name)
            fn.restype = restype
            fn.argtypes = argtypes
            return fn

        self.img_init = sig("img_init", c_int, [POINTER(_InitOptions)])
        self.img_shutdown = sig("img_shutdown", None, [])
        self.img_abi_version = sig("img_abi_version", None, [POINTER(c_int), POINTER(c_int)])
        self.img_last_error = sig("img_last_error", c_int, [c_char_p, c_size_t, POINTER(c_size_t)])

        self.img_context_create = sig("img_context_create", c_int, [POINTER(c_void_p)])
        self.img_context_release = sig("img_context_release", None, [c_void_p])

        self.img_document_create = sig("img_document_create", c_int,
                                       [c_void_p, c_uint32, c_uint32, c_void_p, POINTER(c_void_p)])
        self.img_document_open = sig("img_document_open", c_int,
                                     [c_void_p, c_char_p, c_void_p, POINTER(c_void_p)])
        self.img_document_save = sig("img_document_save", c_int, [c_void_p, c_char_p, c_void_p])
        self.img_document_get_size = sig("img_document_get_size", c_int,
                                         [c_void_p, POINTER(c_uint32), POINTER(c_uint32)])
        self.img_document_flatten = sig("img_document_flatten", c_int, [c_void_p, POINTER(c_void_p)])
        self.img_document_layer_count = sig("img_document_layer_count", c_int,
                                            [c_void_p, POINTER(c_size_t)])
        self.img_document_get_layer = sig("img_document_get_layer", c_int,
                                          [c_void_p, c_size_t, POINTER(c_void_p)])

        self.img_layer_create = sig("img_layer_create", c_int,
                                    [c_void_p, c_int, c_char_p, POINTER(c_void_p)])
        self.img_layer_set_visible = sig("img_layer_set_visible", c_int, [c_void_p, c_bool])
        self.img_layer_set_opacity = sig("img_layer_set_opacity", c_int, [c_void_p, c_float])
        self.img_layer_set_blend_mode = sig("img_layer_set_blend_mode", c_int, [c_void_p, c_int])
        self.img_layer_get_image = sig("img_layer_get_image", c_int, [c_void_p, POINTER(c_void_p)])
        self.img_adjustment_layer_configure = sig("img_adjustment_layer_configure", c_int,
                                                  [c_void_p, c_int, c_void_p, c_size_t])

        self.img_image_create = sig("img_image_create", c_int,
                                    [c_uint32, c_uint32, c_int, c_void_p, POINTER(c_void_p)])
        self.img_image_release = sig("img_image_release", None, [c_void_p])
        self.img_image_get_size = sig("img_image_get_size", c_int,
                                      [c_void_p, POINTER(c_uint32), POINTER(c_uint32)])
        self.img_image_fill = sig("img_image_fill", c_int,
                                  [c_void_p, c_float, c_float, c_float, c_float])
        self.img_image_read_region = sig("img_image_read_region", c_int,
                                         [c_void_p, POINTER(_Rect), c_void_p, c_size_t, c_size_t])

        self.img_io_save_image = sig("img_io_save_image", c_int, [c_void_p, c_char_p, c_int])

    def check(self, code: int, where: str):
        if code != IMG_OK:
            buf = C.create_string_buffer(512)
            ln = c_size_t(0)
            self.img_last_error(buf, 512, byref(ln))
            raise ImgError(f"{where}: [{code}] {buf.value.decode('utf-8', 'replace')}")


class Image:
    def __init__(self, lib: _Lib, handle: c_void_p, owned: bool):
        self._lib = lib
        self._h = handle
        self._owned = owned

    def fill(self, r: float, g: float, b: float, a: float = 1.0):
        """Fill with a straight-alpha linear RGBA colour."""
        self._lib.check(self._lib.img_image_fill(self._h, r, g, b, a), "image_fill")

    @property
    def size(self):
        w, h = c_uint32(0), c_uint32(0)
        self._lib.check(self._lib.img_image_get_size(self._h, byref(w), byref(h)), "image_get_size")
        return (w.value, h.value)

    def pixel(self, x: int, y: int):
        """Return the premultiplied-linear RGBA tuple at (x, y)."""
        rect = _Rect(x, y, 1, 1)
        buf = (c_float * 4)()
        self._lib.check(self._lib.img_image_read_region(self._h, byref(rect), buf,
                                                        C.sizeof(buf), 0), "read_region")
        return (buf[0], buf[1], buf[2], buf[3])

    def save(self, path: str):
        self._lib.check(self._lib.img_io_save_image(self._h, path.encode(), CODEC_AUTO),
                        "io_save_image")

    def release(self):
        if self._owned and self._h:
            self._lib.img_image_release(self._h)
            self._h = None


class Layer:
    def __init__(self, lib: _Lib, handle: c_void_p):
        self._lib = lib
        self._h = handle

    @property
    def image(self) -> Image:
        img = c_void_p()
        self._lib.check(self._lib.img_layer_get_image(self._h, byref(img)), "layer_get_image")
        return Image(self._lib, img, owned=False)  # borrowed from the layer

    def set_visible(self, v: bool):
        self._lib.check(self._lib.img_layer_set_visible(self._h, v), "set_visible")

    @property
    def opacity(self):  # write-only in the MVP getter surface
        raise AttributeError("read opacity via the C ABI getter if needed")

    @opacity.setter
    def opacity(self, v: float):
        self._lib.check(self._lib.img_layer_set_opacity(self._h, v), "set_opacity")

    @property
    def blend_mode(self):
        raise AttributeError("write-only convenience property")

    @blend_mode.setter
    def blend_mode(self, mode: int):
        self._lib.check(self._lib.img_layer_set_blend_mode(self._h, mode), "set_blend_mode")

    def configure_exposure(self, stops: float):
        p = _ExposureParams(C.sizeof(_ExposureParams), stops)
        self._lib.check(self._lib.img_adjustment_layer_configure(
            self._h, ADJ_EXPOSURE, byref(p), C.sizeof(p)), "configure_exposure")

    def configure_brightness_contrast(self, brightness: float, contrast: float):
        p = _BrightnessContrast(C.sizeof(_BrightnessContrast), brightness, contrast)
        self._lib.check(self._lib.img_adjustment_layer_configure(
            self._h, ADJ_LEVELS, byref(p), C.sizeof(p)), "configure_brightness_contrast")


class Document:
    def __init__(self, lib: _Lib, handle: c_void_p):
        self._lib = lib
        self._h = handle

    @property
    def size(self):
        w, h = c_uint32(0), c_uint32(0)
        self._lib.check(self._lib.img_document_get_size(self._h, byref(w), byref(h)),
                        "document_get_size")
        return (w.value, h.value)

    @property
    def layer_count(self):
        n = c_size_t(0)
        self._lib.check(self._lib.img_document_layer_count(self._h, byref(n)), "layer_count")
        return n.value

    def add_layer(self, name: str = "Layer", kind: int = LAYER_RASTER) -> Layer:
        h = c_void_p()
        self._lib.check(self._lib.img_layer_create(self._h, kind, name.encode(), byref(h)),
                        "layer_create")
        return Layer(self._lib, h)

    def add_adjustment(self, name: str = "Adjustment") -> Layer:
        return self.add_layer(name, kind=LAYER_ADJUSTMENT)

    def flatten(self) -> Image:
        img = c_void_p()
        self._lib.check(self._lib.img_document_flatten(self._h, byref(img)), "flatten")
        return Image(self._lib, img, owned=True)

    def save(self, path: str):
        self._lib.check(self._lib.img_document_save(self._h, path.encode(), None), "document_save")


class Context:
    def __init__(self, lib: _Lib):
        self._lib = lib
        self._h = c_void_p()
        self._lib.check(self._lib.img_context_create(byref(self._h)), "context_create")

    def create_document(self, width: int, height: int) -> Document:
        h = c_void_p()
        self._lib.check(self._lib.img_document_create(self._h, width, height, None, byref(h)),
                        "document_create")
        return Document(self._lib, h)

    def open(self, path: str) -> Document:
        h = c_void_p()
        self._lib.check(self._lib.img_document_open(self._h, path.encode(), None, byref(h)),
                        "document_open")
        return Document(self._lib, h)

    def release(self):
        if self._h:
            self._lib.img_context_release(self._h)
            self._h = None


class Engine:
    """Owns global engine state (img_init / img_shutdown)."""

    def __init__(self, library_path: str | None = None):
        self._lib = _Lib(library_path or _find_library())
        opt = _InitOptions(C.sizeof(_InitOptions), None, 0, False, 0)
        self._lib.check(self._lib.img_init(byref(opt)), "img_init")

    @property
    def abi_version(self):
        maj, mn = c_int(0), c_int(0)
        self._lib.img_abi_version(byref(maj), byref(mn))
        return (maj.value, mn.value)

    def context(self) -> Context:
        return Context(self._lib)

    def shutdown(self):
        self._lib.img_shutdown()

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.shutdown()


if __name__ == "__main__":
    eng = Engine()
    print("imgcore ABI", eng.abi_version)
    ctx = eng.context()
    doc = ctx.create_document(32, 32)
    bg = doc.add_layer("bg"); bg.image.fill(0.6, 0.6, 0.6, 1.0)
    fg = doc.add_layer("fg"); fg.image.fill(0.5, 0.5, 0.5, 1.0); fg.blend_mode = BLEND_MULTIPLY
    flat = doc.flatten()
    print("center pixel (expect ~0.3):", round(flat.pixel(16, 16)[0], 3))
    out = sys.argv[1] if len(sys.argv) > 1 else "py_demo.png"
    doc.save(out)
    print("saved", out)
    flat.release(); ctx.release(); eng.shutdown()
