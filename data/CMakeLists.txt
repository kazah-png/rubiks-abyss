# Vendored SQLite (public domain). Compiled as a separate target so its warnings
# never pollute our own builds.
add_library(abyss_sqlite STATIC ${PROJECT_SOURCE_DIR}/third_party/sqlite/sqlite3.c)
target_include_directories(abyss_sqlite SYSTEM PUBLIC ${PROJECT_SOURCE_DIR}/third_party/sqlite)
target_compile_definitions(abyss_sqlite PRIVATE
    SQLITE_OMIT_LOAD_EXTENSION=1
    SQLITE_THREADSAFE=1
    SQLITE_DQS=0
    SQLITE_DEFAULT_MEMSTATUS=0
)
if(MSVC)
    target_compile_options(abyss_sqlite PRIVATE /W0)
else()
    target_compile_options(abyss_sqlite PRIVATE -w)
endif()

# The schema lives in exactly one place; embed it into the binary.
file(READ ${CMAKE_CURRENT_SOURCE_DIR}/schema/schema.sql ABYSS_SCHEMA_SQL)
configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/schema/schema_sql.hpp.in
    ${CMAKE_CURRENT_BINARY_DIR}/include/abyss/data/schema_sql.hpp
    @ONLY
)

add_library(abyss_data STATIC
    src/records.cpp
    src/database.cpp
)
add_library(abyss::data ALIAS abyss_data)
target_include_directories(abyss_data PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_BINARY_DIR}/include
)
target_link_libraries(abyss_data PUBLIC abyss::core abyss::algorithms PRIVATE abyss_sqlite)
target_compile_definitions(abyss_data PUBLIC ABYSS_VERSION="${PROJECT_VERSION}")
target_compile_features(abyss_data PUBLIC cxx_std_23)
abyss_set_warnings(abyss_data)
