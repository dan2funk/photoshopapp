# imgcore -- headless image-editing engine (C++ core, C ABI).
# Spec Section 2 component: /imgcore.

find_package(PNG REQUIRED)   # libpng (+ zlib) for the MVP codec, spec Section 7

add_library(imgcore
  src/core.cpp
  src/color.cpp
  src/image.cpp
  src/document.cpp
  src/layer.cpp
  src/compositor.cpp
  src/io_png.cpp
)

target_include_directories(imgcore
  PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}/include
  PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_definitions(imgcore PRIVATE IMGCORE_BUILD)
target_compile_features(imgcore PUBLIC cxx_std_17)
set_target_properties(imgcore PROPERTIES
  CXX_VISIBILITY_PRESET hidden
  VISIBILITY_INLINES_HIDDEN ON
  VERSION 1.0
  SOVERSION 1
)
target_link_libraries(imgcore PRIVATE PNG::PNG)

if (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(imgcore PRIVATE -Wall -Wextra)
endif()

install(TARGETS imgcore
        LIBRARY DESTINATION lib
        ARCHIVE DESTINATION lib)
install(DIRECTORY include/ DESTINATION include)
