cmake_minimum_required(VERSION 3.20)
project(JAAJClicker VERSION 1.0.0 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(IMGUI_DIR ${CMAKE_SOURCE_DIR}/external/imgui)
add_library(imgui STATIC
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/imgui_demo.cpp
    ${IMGUI_DIR}/backends/imgui_impl_win32.cpp
    ${IMGUI_DIR}/backends/imgui_impl_dx11.cpp
)
target_include_directories(imgui PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends)
target_compile_definitions(imgui PUBLIC UNICODE _UNICODE)
target_compile_options(imgui PRIVATE /utf-8 /guard:cf)

set(PAYLOAD_DIR ${CMAKE_BINARY_DIR}/payload/$<CONFIG>)
add_library(JAAJPayload SHARED src/payload/Payload.cpp)
target_include_directories(JAAJPayload PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_SOURCE_DIR}/external)
target_compile_definitions(JAAJPayload PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
target_compile_options(JAAJPayload PRIVATE /utf-8 /W4 /permissive- /guard:cf)
target_link_options(JAAJPayload PRIVATE /guard:cf /CETCOMPAT)
set_target_properties(JAAJPayload PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${PAYLOAD_DIR})

add_executable(JAAJClicker WIN32
    src/main.cpp
    src/core/State.cpp
    src/core/Target.cpp
    src/core/Input.cpp
    src/core/Jitter.cpp
    src/core/Clicker.cpp
    src/core/GameLink.cpp
    src/core/Profiles.cpp
    src/core/Rhythm.cpp
    src/core/Simulation.cpp
    src/core/FightTracker.cpp
    src/core/ProfileCode.cpp
    src/config/Config.cpp
    src/ui/Theme.cpp
    src/ui/Strings.cpp
    src/ui/Gui.cpp
    resources/app.rc
)
target_include_directories(JAAJClicker PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/external
    ${CMAKE_SOURCE_DIR}/resources
    ${CMAKE_SOURCE_DIR}/assets
    ${PAYLOAD_DIR}
)
add_dependencies(JAAJClicker JAAJPayload)
target_compile_definitions(JAAJClicker PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(JAAJClicker PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/utf-8 /W4 /permissive- /guard:cf>)
target_link_options(JAAJClicker PRIVATE /guard:cf /CETCOMPAT)
target_link_libraries(JAAJClicker PRIVATE imgui d3d11 dxgi winmm dwmapi)
set_target_properties(JAAJClicker PROPERTIES OUTPUT_NAME "JAAJ Clicker")
