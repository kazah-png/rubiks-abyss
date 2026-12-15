# ABYSS-Visual: software-rendered research environment.
# The renderer is portable C++; the window shell is Win32 (see app/application.cpp).
add_library(abyss_visual STATIC
    src/renderer.cpp
    src/scene.cpp
    src/session.cpp
)
add_library(abyss::visual ALIAS abyss_visual)
target_include_directories(abyss_visual PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(abyss_visual PUBLIC abyss::core abyss::algorithms)
target_compile_features(abyss_visual PUBLIC cxx_std_23)
abyss_set_warnings(abyss_visual)

add_executable(abyss_visual_app
    src/main.cpp
    src/application.cpp
)
set_target_properties(abyss_visual_app PROPERTIES OUTPUT_NAME abyss-visual)
target_link_libraries(abyss_visual_app PRIVATE abyss::visual)
abyss_set_warnings(abyss_visual_app)
if(WIN32)
    target_link_libraries(abyss_visual_app PRIVATE gdi32 user32)
endif()
