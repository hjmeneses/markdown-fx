cmake_minimum_required(VERSION 3.28...3.30)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)

project(${_name} VERSION ${_version})

option(ENABLE_FRONTEND_API "Use obs-frontend-api for UI functionality" ON)
option(ENABLE_QT "Use Qt functionality" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(compilerconfig)
include(defaults)
include(helpers)
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/thirdparty.cmake")

add_library(${CMAKE_PROJECT_NAME} MODULE)

find_package(libobs REQUIRED)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::libobs)

find_package(nlohmann_json REQUIRED)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE nlohmann_json::nlohmann_json)

target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE md4c-html litehtml)
target_include_directories(${CMAKE_PROJECT_NAME} SYSTEM PRIVATE ${MDFX_THIRDPARTY_INCLUDE_DIRS})

# HTML rasterizer backend: d2d = Direct2D/DirectWrite (Windows only), qt = QPainter (any OS, needs ENABLE_QT)
if(OS_WINDOWS)
  set(_mdfx_default_renderer d2d)
else()
  set(_mdfx_default_renderer qt)
endif()
set(MDFX_RENDERER "${_mdfx_default_renderer}" CACHE STRING "HTML rasterizer backend: d2d (Windows) or qt")
set_property(CACHE MDFX_RENDERER PROPERTY STRINGS d2d qt)
if(MDFX_RENDERER STREQUAL "d2d" AND NOT OS_WINDOWS)
  message(FATAL_ERROR "MDFX_RENDERER=d2d is only available on Windows")
endif()
if(MDFX_RENDERER STREQUAL "qt" AND NOT ENABLE_QT)
  message(FATAL_ERROR "MDFX_RENDERER=qt needs ENABLE_QT")
endif()
message(STATUS "markdown-fx renderer: ${MDFX_RENDERER}")

if(MDFX_RENDERER STREQUAL "d2d")
  target_sources(${CMAKE_PROJECT_NAME} PRIVATE src/render/d2d-container.cpp)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE d2d1 dwrite windowscodecs ole32)
else()
  target_sources(${CMAKE_PROJECT_NAME} PRIVATE src/render/qt-container.cpp)
endif()

# Google Fonts downloads: WinHTTP on Windows, libcurl elsewhere
if(OS_WINDOWS)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE winhttp)
else()
  find_package(CURL REQUIRED)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE CURL::libcurl)
endif()

if(ENABLE_FRONTEND_API)
  find_package(obs-frontend-api REQUIRED)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::obs-frontend-api)
endif()

if(ENABLE_QT)
  find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Svg)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Svg)
  target_compile_options(
    ${CMAKE_PROJECT_NAME}
    PRIVATE $<$<C_COMPILER_ID:Clang,AppleClang>:-Wno-quoted-include-in-framework-header -Wno-comma>
  )
  set_target_properties(
    ${CMAKE_PROJECT_NAME}
    PROPERTIES AUTOMOC ON AUTOUIC ON AUTORCC ON
  )
  if(APPLE)
    # moc asks the compiler for its predefined macros; on macOS runners that call can fail with
    # "conflicting deployment targets", and the dock does not need them
    set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES AUTOMOC_COMPILER_PREDEFINES OFF)
  endif()
endif()

target_sources(
  ${CMAKE_PROJECT_NAME}
  PRIVATE
    src/plugin-main.cpp
    src/source/mdfx-source.hpp
    src/source/mdfx-source.cpp
    src/source/mdfx-transition.cpp
    src/dock/launcher-bar.hpp
    src/dock/launcher-bar.cpp
    src/dock/mdfx-dock.hpp
    src/dock/mdfx-dock.cpp
    src/dock/undo-commands.hpp
    src/dock/undo-commands.cpp
    src/dock/obs-preview.hpp
    src/dock/obs-preview.cpp
    src/dock/canvas-view.hpp
    src/dock/canvas-view.cpp
    src/dock/markdown-editor.hpp
    src/dock/markdown-editor.cpp
    src/dock/panels/effects-panel.hpp
    src/dock/panels/effects-panel.cpp
    src/dock/panels/anim-panel.hpp
    src/dock/panels/anim-panel.cpp
    src/dock/panels/text-panel.hpp
    src/dock/panels/text-panel.cpp
    src/dock/resources/mdfx.qrc
    src/dock/widgets/card-button.hpp
    src/dock/widgets/card-button.cpp
    src/dock/widgets/context-toolbar.hpp
    src/dock/widgets/context-toolbar.cpp
    src/dock/widgets/font-picker.hpp
    src/dock/widgets/font-picker.cpp
    src/dock/widgets/fx-preview.hpp
    src/dock/widgets/fx-preview.cpp
    src/dock/widgets/position-popover.hpp
    src/dock/widgets/position-popover.cpp
    src/fonts/font-catalog.hpp
    src/fonts/font-catalog.cpp
    src/fonts/font-registry.hpp
    src/fonts/font-registry.cpp
    src/fonts/font-manager.hpp
    src/fonts/font-manager.cpp
    src/fonts/http-get.hpp
    src/fonts/http-get.cpp
    src/model/fx-config.hpp
    src/model/fx-config.cpp
    src/model/composition.hpp
    src/model/composition.cpp
    src/model/layer-anim.hpp
    src/model/layer-anim.cpp
    src/model/templates.hpp
    src/model/templates.cpp
    src/render/layer-style.hpp
    src/render/markdown-html.hpp
    src/render/markdown-html.cpp
    src/render/html-rasterizer.hpp
    src/render/contours.h
    src/render/contours.c
    src/render/layered-render.hpp
    src/render/layered-render.cpp
    src/render/render-worker.hpp
    src/render/render-worker.cpp
    src/render/split-text.hpp
    src/render/split-text.cpp
)

set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${_name})

configure_file(cmake/manifest.json.in manifest.json @ONLY)
target_add_resource(${CMAKE_PROJECT_NAME} "${CMAKE_CURRENT_BINARY_DIR}/manifest.json")
