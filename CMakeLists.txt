cmake_minimum_required(VERSION 3.20)
project(CitronSpoofer CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_compile_definitions(UNICODE _UNICODE WIN32_LEAN_AND_MEAN NDEBUG)

# Releases only: auto update on by default, and the marker tools/publish.py requires (see version.h).
option(CITRON_OFFICIAL_BUILD "Build the citron.lol release" OFF)
if(CITRON_OFFICIAL_BUILD)
  add_compile_definitions(CITRON_OFFICIAL_BUILD)
endif()

set(IMGUI third_party/imgui)
set(IMGUI_SRC
  ${IMGUI}/imgui.cpp ${IMGUI}/imgui_draw.cpp ${IMGUI}/imgui_tables.cpp ${IMGUI}/imgui_widgets.cpp
  ${IMGUI}/backends/imgui_impl_win32.cpp ${IMGUI}/backends/imgui_impl_dx11.cpp)

set(APP_SRC
  src/main.cpp src/platform_win32_dx11.cpp src/theme.cpp src/widgets.cpp src/model.cpp
  src/logo.cpp src/app.cpp src/spoofer.cpp src/updater.cpp)

add_executable(CitronSpoofer WIN32 ${IMGUI_SRC} ${APP_SRC} citron.rc)
target_include_directories(CitronSpoofer PRIVATE ${IMGUI} ${IMGUI}/backends include)
target_link_libraries(CitronSpoofer PRIVATE
  d3d11 dxgi d3dcompiler dwmapi gdi32 user32 ole32 imm32 shell32 version advapi32 winhttp bcrypt)

add_custom_command(TARGET CitronSpoofer POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:CitronSpoofer>/assets/fonts
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets/fonts $<TARGET_FILE_DIR:CitronSpoofer>/assets/fonts)
