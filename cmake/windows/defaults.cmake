# CMake Windows defaults module

include_guard(GLOBAL)

# Enable find_package targets to become globally available targets
set(CMAKE_FIND_PACKAGE_TARGETS_GLOBAL TRUE)

option(USE_LOCAL_OBS_DEPS "Use pre-existing local OBS/Qt6 deps via CMAKE_PREFIX_PATH" OFF)
if(NOT USE_LOCAL_OBS_DEPS)
  include(buildspec)
endif()

if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
  file(TO_CMAKE_PATH "$ENV{ALLUSERSPROFILE}/obs-studio/plugins" _obs_default_install_prefix)
  set(
    CMAKE_INSTALL_PREFIX
    "${_obs_default_install_prefix}"
    CACHE PATH
    "Default plugin installation directory"
    FORCE
  )
  unset(_obs_default_install_prefix)
endif()
