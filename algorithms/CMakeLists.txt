# ABYSS-Algorithms: search, heuristics and the two-phase solver.
# Depends on the core engine only; never on IO, IO backends or the GUI.
add_library(abyss_algorithms STATIC
    src/search.cpp
    src/bfs.cpp
    src/astar.cpp
    src/heuristics.cpp
    src/ida_star.cpp
    src/uninformed.cpp
    src/kociemba/coordinates.cpp
    src/kociemba/tables.cpp
    src/kociemba/solver.cpp
)
add_library(abyss::algorithms ALIAS abyss_algorithms)
target_include_directories(abyss_algorithms PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(abyss_algorithms PUBLIC abyss::core)
target_compile_features(abyss_algorithms PUBLIC cxx_std_23)
abyss_set_warnings(abyss_algorithms)

if(ABYSS_TABLE_TIMINGS)
    target_compile_definitions(abyss_algorithms PRIVATE ABYSS_TABLE_TIMINGS)
endif()
