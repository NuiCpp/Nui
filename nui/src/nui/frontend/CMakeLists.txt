include(./frontend_sources.cmake)
# The tests have a version of browser.cpp of their own.
add_library(nui-frontend STATIC ${NUI_FRONTEND_SOURCES} dom/browser.cpp)
add_library(Nui::frontend ALIAS nui-frontend)
target_include_directories(
    nui-frontend
    PUBLIC
        "${CMAKE_CURRENT_LIST_DIR}/../../../include"
)
target_link_libraries(
    nui-frontend
    PUBLIC
        nui-events
        boost_preprocessor
        traits-library
        fmt::fmt
        interval-tree
        boost_describe
        boost_mp11
)
nui_set_project_warnings(nui-frontend)
nui_set_target_output_directories(nui-frontend)
target_compile_features(nui-frontend PUBLIC cxx_std_20)
set_target_properties(nui-frontend PROPERTIES CXX_STANDARD_REQUIRED OFF)
set_target_properties(nui-frontend PROPERTIES CXX_EXTENSIONS OFF)

if (NUI_JSON_DIAGNOSTICS)
    target_compile_definitions(nui-frontend PUBLIC JSON_DIAGNOSTICS=1)
endif()
