# imgstudio -- CLI reference application (Qt6 GUI substitute for the MVP).
# Spec Section 2 component: /imgstudio.

add_executable(imgstudio main.cpp)
target_link_libraries(imgstudio PRIVATE imgcore)
target_compile_features(imgstudio PRIVATE cxx_std_17)

install(TARGETS imgstudio RUNTIME DESTINATION bin)
