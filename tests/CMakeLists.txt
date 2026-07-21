# tests -- imgcore unit / integration tests (spec Section 10, MVP subset).

add_executable(test_imgcore test_imgcore.cpp)
target_link_libraries(test_imgcore PRIVATE imgcore)
target_compile_features(test_imgcore PRIVATE cxx_std_17)

add_test(NAME imgcore_unit COMMAND test_imgcore)

# Python-binding test (only when a Python 3 interpreter and a shared library
# are available -- the ctypes binding needs libimgcore.so).
find_package(Python3 COMPONENTS Interpreter)
if (Python3_FOUND AND BUILD_SHARED_LIBS)
  add_test(NAME imgcore_python
           COMMAND ${Python3_EXECUTABLE}
                   ${CMAKE_SOURCE_DIR}/tests/test_python.py)
  set_tests_properties(imgcore_python PROPERTIES
    ENVIRONMENT "IMGCORE_LIB=$<TARGET_FILE:imgcore>")
endif()
