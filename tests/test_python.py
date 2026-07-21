#!/usr/bin/env python3
"""
Python-binding tests for imgcore-py. Uses only the standard library so it can
run without pytest:  python3 tests/test_python.py

Requires the shared library to be built first (cmake --build build).
"""
import math
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "imgcore-py"))
import imgcore  # noqa: E402

_checks = 0
_failures = 0


def check(cond, msg):
    global _checks, _failures
    _checks += 1
    if not cond:
        _failures += 1
        print("  FAIL:", msg)


def approx(a, b, eps=2e-2):
    return abs(a - b) < eps


def main():
    eng = imgcore.Engine()
    check(eng.abi_version == (1, 0), "abi version is 1.0")

    ctx = eng.context()
    doc = ctx.create_document(8, 8)
    check(doc.size == (8, 8), "document size")

    bg = doc.add_layer("bg")
    bg.image.fill(0.6, 0.6, 0.6, 1.0)
    fg = doc.add_layer("fg")
    fg.image.fill(0.5, 0.5, 0.5, 1.0)
    fg.blend_mode = imgcore.BLEND_MULTIPLY
    check(doc.layer_count == 2, "two layers")

    flat = doc.flatten()
    r, g, b, a = flat.pixel(4, 4)
    check(approx(r, 0.3), f"multiply gives 0.3, got {r:.3f}")
    check(approx(a, 1.0), "opaque result")
    flat.release()

    # exposure adjustment: +1 stop on a 0.2 base -> 0.4
    doc2 = ctx.create_document(4, 4)
    base = doc2.add_layer("base")
    base.image.fill(0.2, 0.2, 0.2, 1.0)
    adj = doc2.add_adjustment("expose")
    adj.configure_exposure(1.0)
    flat2 = doc2.flatten()
    check(approx(flat2.pixel(2, 2)[0], 0.4), "exposure +1 stop -> 0.4")
    flat2.release()

    # PNG round-trip
    path = "py_roundtrip.png"
    doc2.save(path)
    check(os.path.exists(path), "png written")
    reopened = ctx.open(path)
    check(reopened.size == (4, 4), "reopened size")
    os.remove(path)

    ctx.release()
    eng.shutdown()

    print(f"\n{_checks} checks, {_failures} failure(s)")
    return 1 if _failures else 0


if __name__ == "__main__":
    sys.exit(main())
