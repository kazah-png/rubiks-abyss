# ABYSS-CLI: the command-line research interface.
add_executable(abyss_cli
    src/main.cpp
    src/cli.cpp
    src/commands_state.cpp
    src/commands_research.cpp
)
set_target_properties(abyss_cli PROPERTIES OUTPUT_NAME abyss)
target_include_directories(abyss_cli PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(abyss_cli PRIVATE abyss::core abyss::algorithms abyss::data abyss::discovery)
target_compile_features(abyss_cli PRIVATE cxx_std_23)
abyss_set_warnings(abyss_cli)
install(TARGETS abyss_cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
