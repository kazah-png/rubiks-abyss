# ABYSS-Core: the mathematical engine. No dependency on algorithms, IO or UI.
add_library(abyss_core STATIC
    src/types.cpp
    src/geometry.cpp
    src/cubie.cpp
    src/facelet.cpp
    src/validation.cpp
    src/invariants.cpp
    src/rng.cpp
    src/scramble.cpp
    src/serialization.cpp
    src/json.cpp
)
add_library(abyss::core ALIAS abyss_core)
target_include_directories(abyss_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(abyss_core PUBLIC cxx_std_23)
abyss_set_warnings(abyss_core)
