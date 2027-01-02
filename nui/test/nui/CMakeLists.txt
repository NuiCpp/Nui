include(GoogleTest)
include(../../src/nui/frontend/frontend_sources.cmake)

add_library(nui-frontend-mocked STATIC ${NUI_FRONTEND_SOURCES})

target_include_directories(nui-frontend-mocked PUBLIC emscripten_mock ${CMAKE_CURRENT_LIST_DIR}/../../include)

find_package(Boost CONFIG REQUIRED)

target_link_libraries(nui-frontend-mocked PUBLIC
    traits-library
    interval-tree
    Boost::boost
    nui-events
)
target_compile_definitions(nui-frontend-mocked PRIVATE __EMSCRIPTEN__)
target_compile_features(nui-frontend-mocked PUBLIC cxx_std_20)
set_target_properties(nui-frontend-mocked PROPERTIES CXX_STANDARD_REQUIRED ON)
set_target_properties(nui-frontend-mocked PROPERTIES CXX_EXTENSIONS ON)

add_executable(nui-tests
    tests.cpp
    test_reference_header.cpp
    engine/value.cpp
    engine/global_object.cpp
    engine/warn.cpp
    engine/browser.cpp
    engine/document.cpp
    engine/object.cpp
    engine/array.cpp
)
target_link_libraries(nui-tests PRIVATE
    nui-frontend-mocked
    gtest
    gmock
)

if (INT_TREE_DRAW_EXAMPLES)
    target_link_libraries(nui-tests PRIVATE cairo cairo-wrap)
endif()

gtest_discover_tests(nui-tests)

set_target_properties(nui-tests
    PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests"
)

# The parts of the backend's file dialogs that need no desktop.
add_executable(nui-file-dialog-tests
    file_dialog/default_path_tests.cpp
    file_dialog/file_dialog_tests.cpp
    ../../src/nui/backend/filesystem/file_dialog_options.cpp
    ../../src/nui/backend/filesystem/file_dialog_request.cpp
    ../../src/nui/backend/filesystem/special_paths.cpp
)
target_include_directories(nui-file-dialog-tests PRIVATE
    ../../include
    ../../src/nui/backend/filesystem
)
target_compile_features(nui-file-dialog-tests PRIVATE cxx_std_20)
target_link_libraries(nui-file-dialog-tests PRIVATE gtest gtest_main nlohmann_json::nlohmann_json)
if (CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(NUI_TEST_GIO REQUIRED IMPORTED_TARGET gio-2.0)
    target_sources(nui-file-dialog-tests PRIVATE
        file_dialog/portal_messages_tests.cpp
        ../../src/nui/backend/filesystem/linux/portal_messages.cpp
    )
    target_link_libraries(nui-file-dialog-tests PRIVATE PkgConfig::NUI_TEST_GIO)
endif()
gtest_discover_tests(nui-file-dialog-tests)
set_target_properties(nui-file-dialog-tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests")

# If msys2, copy dynamic libraries to executable directory, visual studio does this automatically.
# And there is no need on linux.
if (DEFINED ENV{MSYSTEM})
    add_custom_command(TARGET nui-tests POST_BUILD
        COMMAND bash -c "ldd $<TARGET_FILE:nui-tests>" | "grep" "clang" | awk "NF == 4 { system(\"${CMAKE_COMMAND} -E copy \" \$3 \" $<TARGET_FILE_DIR:nui-tests>\") }"
        VERBATIM
    )
endif()