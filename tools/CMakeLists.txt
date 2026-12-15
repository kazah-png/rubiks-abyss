# Developer tools. Built only when explicitly requested.
add_executable(abyss_generate_lean_tables generate_lean_tables.cpp)
target_link_libraries(abyss_generate_lean_tables PRIVATE abyss::core)
abyss_set_warnings(abyss_generate_lean_tables)
