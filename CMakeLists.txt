cmake_minimum_required(VERSION 3.20)

# Müssen vor project() stehen: ein Mac-Programm für Apple-Chips und Intel.
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")

project(copytyper VERSION 1.0.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
# C-Laufzeit einbetten, damit die .exe ohne Zusatzpakete läuft.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(MSVC)
  add_compile_options(/W4 /utf-8)
else()
  add_compile_options(-Wall -Wextra)
endif()

if(WIN32)
  add_executable(copytyper WIN32 main.c platform_win.c)
  target_link_libraries(copytyper PRIVATE user32 gdi32 comctl32)
elseif(APPLE)
  enable_language(OBJC)
  add_executable(copytyper MACOSX_BUNDLE main.c platform_mac.m)
  set_source_files_properties(platform_mac.m PROPERTIES COMPILE_OPTIONS
    "-fobjc-arc;-Wno-unused-parameter")
  target_link_libraries(copytyper PRIVATE "-framework Cocoa" "-framework Carbon")
  set_target_properties(copytyper PROPERTIES
    MACOSX_BUNDLE_BUNDLE_NAME copytyper
    MACOSX_BUNDLE_GUI_IDENTIFIER io.github.aqwaakh.copytyper
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION})
else()
  message(FATAL_ERROR "copytyper unterstützt nur Windows und macOS.")
endif()

enable_testing()
add_executable(test_core tests/test_core.c)
target_include_directories(test_core PRIVATE ${CMAKE_SOURCE_DIR})
add_test(NAME core COMMAND test_core)
