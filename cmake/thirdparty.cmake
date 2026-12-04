# Third-party dependencies for Markdown FX (MD4C + litehtml)

include_guard(GLOBAL)

include(FetchContent)

set(_mdfx_saved_werror "${CMAKE_COMPILE_WARNING_AS_ERROR}")
set(CMAKE_COMPILE_WARNING_AS_ERROR OFF)

set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
# Static libraries linked into the plugin's shared module need position-independent code (Linux)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(BUILD_MD2HTML_EXECUTABLE OFF CACHE BOOL "" FORCE)
set(LITEHTML_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(EXTERNAL_GUMBO OFF CACHE BOOL "" FORCE)
set(USE_ICU OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
  md4c
  GIT_REPOSITORY https://github.com/mity/md4c.git
  GIT_TAG release-0.5.2
  GIT_SHALLOW TRUE
  EXCLUDE_FROM_ALL
)

FetchContent_Declare(
  litehtml
  GIT_REPOSITORY https://github.com/litehtml/litehtml.git
  GIT_TAG v0.9
  GIT_SHALLOW TRUE
  EXCLUDE_FROM_ALL
)

FetchContent_MakeAvailable(md4c litehtml)

foreach(_tp_target IN ITEMS md4c md4c-html gumbo litehtml)
  if(TARGET ${_tp_target})
    set_target_properties(${_tp_target} PROPERTIES COMPILE_WARNING_AS_ERROR OFF)
    if(MSVC)
      target_compile_options(${_tp_target} PRIVATE /w)
    else()
      target_compile_options(${_tp_target} PRIVATE -w)
    endif()
  endif()
endforeach()

set(MDFX_THIRDPARTY_INCLUDE_DIRS "${md4c_SOURCE_DIR}/src" "${litehtml_SOURCE_DIR}/include")

set(CMAKE_COMPILE_WARNING_AS_ERROR "${_mdfx_saved_werror}")
unset(_mdfx_saved_werror)
