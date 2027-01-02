add_library(nui-backend
    STATIC
        rpc_hub.cpp
        rpc_message.cpp
        mime_type.cpp
        load_file.cpp
        webkit_gtk_rendering.cpp
        filesystem/special_paths.cpp
        filesystem/file_dialog.cpp
        filesystem/file_dialog_options.cpp
        filesystem/file_dialog_request.cpp
        rpc_addons/fetch.cpp
        rpc_addons/file.cpp
        rpc_addons/throttle.cpp
        rpc_addons/timer.cpp
        rpc_addons/screen.cpp
        rpc_addons/environment_variables.cpp
        ../event_system/event_context.cpp
)
add_library(Nui::backend ALIAS nui-backend)
target_include_directories(
    nui-backend
    PUBLIC
        "${CMAKE_CURRENT_LIST_DIR}/../../../include"
        "${CMAKE_CURRENT_LIST_DIR}/../../../windows"
        "${CMAKE_BINARY_DIR}/include"
)
nui_set_project_warnings(nui-backend)

include("${CMAKE_CURRENT_LIST_DIR}/../../../../cmake/dependencies/boost.cmake")

target_link_libraries(
    nui-backend
    PRIVATE
        project-settings
    PUBLIC
        traits-library
        fmt::fmt
        portable_file_dialogs
        nlohmann_json::nlohmann_json
        roar::curl
        Boost::boost
)

if (NUI_BROWSER_ENGINE STREQUAL "cef")
    include("${CMAKE_CURRENT_LIST_DIR}/cef/CMakeLists.cmake")
else()
    target_sources(nui-backend PRIVATE window.cpp engine_native.cpp)
    target_link_libraries(nui-backend PUBLIC webview-iface)
    target_compile_definitions(nui-backend PUBLIC NUI_ENGINE_NATIVE)
endif()

if (APPLE)
    target_link_libraries(nui-backend PUBLIC
        "-framework CoreGraphics"
        "-framework IOKit"
        "-framework Foundation"
    )
endif()

if (WIN32)
    target_include_directories(nui-backend PUBLIC "${CMAKE_BINARY_DIR}/libs/webview2/build/native/include")
    target_link_libraries(nui-backend PUBLIC WebView2Loader.dll ole32 shell32 shlwapi user32 comctl32)
    target_sources(nui-backend
        PRIVATE
            screen_win.cpp
            environment_variables_win.cpp
    )
elseif(APPLE)
    target_sources(nui-backend
        PRIVATE
            $<$<STREQUAL:${NUI_BROWSER_ENGINE},native>:screen_mac.cpp>
            environment_variables_nix.cpp
    )
else()
    target_sources(nui-backend
        PRIVATE
            $<$<STREQUAL:${NUI_BROWSER_ENGINE},native>:screen_nix.cpp>
            environment_variables_nix.cpp
            filesystem/linux/file_dialog_linux.cpp
            filesystem/linux/portal_messages.cpp
            filesystem/linux/portal_request.cpp
    )
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(NUI_GIO REQUIRED IMPORTED_TARGET gio-2.0)
    target_link_libraries(nui-backend PRIVATE PkgConfig::NUI_GIO)
endif()
nui_set_target_output_directories(nui-backend)
target_compile_features(nui-backend PUBLIC cxx_std_20)
set_target_properties(nui-backend PROPERTIES CXX_STANDARD_REQUIRED OFF)
set_target_properties(nui-backend PROPERTIES CXX_EXTENSIONS OFF)

if (NUI_JSON_DIAGNOSTICS)
    target_compile_definitions(nui-backend PUBLIC JSON_DIAGNOSTICS=1)
endif()