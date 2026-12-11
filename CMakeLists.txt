cmake_minimum_required(VERSION 3.21)
project(NppIphoneSync LANGUAGES CXX RC)

if(NOT WIN32)
    message(FATAL_ERROR "Notepad++ plugins are Windows-only")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# static CRT so the dll has no redist dependency
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_library(NppIphoneSync SHARED
    src/NppIphoneSync.cpp
    src/PluginDefinition.cpp
    src/SyncPanel.cpp
    src/resources.rc
    src/version.rc
    src/sync/LocalFileStore.cpp
    src/sync/Settings.cpp
    src/sync/SyncEngine.cpp
    src/sync/SyncWorker.cpp
)

target_include_directories(NppIphoneSync PRIVATE src)

target_compile_definitions(NppIphoneSync PRIVATE
    UNICODE _UNICODE WIN32 _WINDOWS _USRDLL NOMINMAX
    _CRT_NONSTDC_NO_DEPRECATE _CRT_SECURE_NO_WARNINGS
    _CRT_NON_CONFORMING_SWPRINTFS=1
    $<$<CONFIG:Debug>:_DEBUG>
    $<$<NOT:$<CONFIG:Debug>>:NDEBUG>
)

set_target_properties(NppIphoneSync PROPERTIES
    PREFIX ""
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin64"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/bin64/Debug"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/bin64/Release"
)
