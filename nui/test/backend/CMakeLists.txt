include(GoogleTest)

find_package(Boost CONFIG REQUIRED)

set(NUI_BACKEND_SOURCE_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/../../src/nui/backend")

# The sources are compiled in instead of linking nui-backend, because fake_window.cpp takes the place of the real window.
add_executable(nui-backend-tests
    tests.cpp
    fake_window.cpp
    "${NUI_BACKEND_SOURCE_DIRECTORY}/rpc_addons/throttle.cpp"
    "${NUI_BACKEND_SOURCE_DIRECTORY}/rpc_addons/timer.cpp"
)
target_include_directories(nui-backend-tests
    PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/../../include"
        "${NUI_BACKEND_SOURCE_DIRECTORY}"
)
target_link_libraries(nui-backend-tests
    PRIVATE
        traits-library
        fmt::fmt
        nlohmann_json::nlohmann_json
        roar::curl
        Boost::boost
        gtest
        gmock
)
if (WIN32)
    # for boost asio
    target_link_libraries(nui-backend-tests PRIVATE ws2_32)
endif()
target_compile_features(nui-backend-tests PRIVATE cxx_std_20)

gtest_discover_tests(nui-backend-tests)

set_target_properties(nui-backend-tests
    PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests"
)

# If msys2, copy dynamic libraries to executable directory, visual studio does this automatically.
# And there is no need on linux.
if (DEFINED ENV{MSYSTEM})
    add_custom_command(TARGET nui-backend-tests POST_BUILD
        COMMAND bash -c "ldd $<TARGET_FILE:nui-backend-tests>" | "grep" "clang" | awk "NF == 4 { system(\"${CMAKE_COMMAND} -E copy \" \$3 \" $<TARGET_FILE_DIR:nui-backend-tests>\") }"
        VERBATIM
    )
endif()
