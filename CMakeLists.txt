cmake_minimum_required(VERSION 3.23)
project(Core VERSION 0.1.0 LANGUAGES CXX)

include(CTest)
include(GenerateExportHeader)
option(CORE_BUILD_EXAMPLES "Build the native demonstration" ON)

add_library(Core
    src/Core/ProtectionManager.cpp
    src/Core/PolicyEngine.cpp
    src/Core/EventDispatcher.cpp
    src/Core/CapabilityManager.cpp
    src/Modules/ScreenCapture.cpp
    src/Modules/Input.cpp
)
add_library(Core::Core ALIAS Core)
target_compile_features(Core PUBLIC cxx_std_20)
set_target_properties(Core PROPERTIES
    CXX_EXTENSIONS OFF
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN YES
)
generate_export_header(Core
    EXPORT_FILE_NAME "${PROJECT_BINARY_DIR}/generated/Core/Export.hpp"
)
target_include_directories(Core PUBLIC
    "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>"
    "$<BUILD_INTERFACE:${PROJECT_BINARY_DIR}/generated>"
)
if(NOT BUILD_SHARED_LIBS)
    target_compile_definitions(Core PUBLIC CORE_STATIC_DEFINE)
endif()
if(MSVC)
    target_compile_options(Core PRIVATE /W4 /permissive-)
else()
    target_compile_options(Core PRIVATE -Wall -Wextra -Wpedantic)
endif()
if(WIN32)
    if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR "The Core Windows backend requires a 64-bit target.")
    endif()
    enable_language(RC)
    target_sources(Core PRIVATE src/Platform/Windows/WindowsBackend.cpp)
    target_link_libraries(Core PRIVATE user32 dwmapi)
    target_compile_definitions(Core PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
    if(MINGW AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        execute_process(COMMAND "${CMAKE_CXX_COMPILER}" -dumpspecs
            OUTPUT_VARIABLE core_gcc_specs)
    endif()
else()
    target_sources(Core PRIVATE src/Platform/UnsupportedBackend.cpp)
endif()

function(core_embed_manifest target resource manifest)
    get_filename_component(resource_dir "${resource}" DIRECTORY)
    if(core_gcc_specs MATCHES "if-exists\\(default-manifest\\.o%s\\)")
        set(object_dir "${CMAKE_CURRENT_BINARY_DIR}/manifest/${target}")
        set(object "${object_dir}/default-manifest.o")
        add_custom_command(OUTPUT "${object}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${object_dir}"
            COMMAND "${CMAKE_RC_COMPILER}" -I "${resource_dir}" -O coff
                    -i "${resource}" -o "${object}"
            DEPENDS "${resource}" "${manifest}"
            VERBATIM
        )
        add_custom_target(${target}Manifest DEPENDS "${object}")
        add_dependencies(${target} ${target}Manifest)
        set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${object}")
        target_link_options(${target} PRIVATE "-B${object_dir}/")
    else()
        target_sources(${target} PRIVATE "${resource}")
        set_source_files_properties("${resource}" PROPERTIES OBJECT_DEPENDS "${manifest}")
        target_include_directories(${target} PRIVATE "${resource_dir}")
        if(MSVC)
            target_link_options(${target} PRIVATE /MANIFEST:NO)
        endif()
    endif()
endfunction()

set(core_demo_resources "${PROJECT_SOURCE_DIR}/examples/WindowsDemo")
if(CORE_BUILD_EXAMPLES AND WIN32)
    add_executable(CoreWindowsDemo WIN32 examples/WindowsDemo/main.cpp)
    target_link_libraries(CoreWindowsDemo PRIVATE Core::Core user32)
    core_embed_manifest(CoreWindowsDemo "${core_demo_resources}/compatibility.rc"
        "${core_demo_resources}/compatibility.manifest")
endif()

if(BUILD_TESTING)
    find_package(Threads REQUIRED)
    add_executable(CoreCoreTests tests/CoreTests.cpp)
    target_link_libraries(CoreCoreTests PRIVATE Core::Core Threads::Threads)
    add_test(NAME Core.Core COMMAND CoreCoreTests)
    if(WIN32)
        add_executable(CoreWindowsTests tests/WindowsTests.cpp)
        target_link_libraries(CoreWindowsTests PRIVATE Core::Core user32 dwmapi gdi32)
        core_embed_manifest(CoreWindowsTests "${core_demo_resources}/compatibility.rc"
            "${core_demo_resources}/compatibility.manifest")
        add_test(NAME Core.Windows COMMAND CoreWindowsTests)

        add_executable(CoreWindowsFallbackTests tests/WindowsTests.cpp)
        target_link_libraries(CoreWindowsFallbackTests PRIVATE Core::Core user32 dwmapi gdi32)
        core_embed_manifest(CoreWindowsFallbackTests "${PROJECT_SOURCE_DIR}/tests/legacy.rc"
            "${PROJECT_SOURCE_DIR}/tests/legacy.manifest")
        add_test(NAME Core.WindowsFallback COMMAND CoreWindowsFallbackTests --expect-monitor)
        add_test(NAME Core.DesktopCapture COMMAND CoreWindowsTests --desktop-capture)
        add_test(NAME Core.DesktopCaptureFallback COMMAND CoreWindowsFallbackTests --desktop-capture)
        add_executable(CoreInputTests tests/InputTests.cpp)
        target_link_libraries(CoreInputTests PRIVATE Core::Core user32)
        core_embed_manifest(CoreInputTests "${core_demo_resources}/compatibility.rc"
            "${core_demo_resources}/compatibility.manifest")
        add_test(NAME Core.Input COMMAND CoreInputTests)
        set_tests_properties(Core.Windows Core.WindowsFallback Core.DesktopCapture
            Core.DesktopCaptureFallback Core.Input PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 30
            RESOURCE_LOCK core_desktop)
    endif()
    set_tests_properties(Core.Core PROPERTIES TIMEOUT 30)
endif()
