# ============================================================================
# photoshopapp -- reference implementation of the imgcore / imgstudio software
# specification (see /docs). This build covers the MVP subset described in
# docs/MVP-STATUS.md. Spec repository layout: Section 2.
# ============================================================================
cmake_minimum_required(VERSION 3.16)
project(photoshopapp LANGUAGES CXX VERSION 1.0.0)

if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Build imgcore as a shared library by default so the ctypes Python binding
# (imgcore-py) can load it. Override with -DBUILD_SHARED_LIBS=OFF for a static build.
option(BUILD_SHARED_LIBS "Build libraries as shared" ON)

enable_testing()

add_subdirectory(imgcore)     # headless engine + C ABI
add_subdirectory(imgstudio)   # CLI reference application (Qt6 GUI substitute in MVP)
add_subdirectory(tests)       # unit / integration tests
