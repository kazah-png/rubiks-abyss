# ABYSS-Discovery: hypothesis catalogue, candidate generation, falsification.
add_library(abyss_discovery STATIC src/discovery.cpp)
add_library(abyss::discovery ALIAS abyss_discovery)
target_include_directories(abyss_discovery PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(abyss_discovery PUBLIC abyss::core abyss::algorithms PRIVATE abyss::data)
target_compile_features(abyss_discovery PUBLIC cxx_std_23)
abyss_set_warnings(abyss_discovery)
