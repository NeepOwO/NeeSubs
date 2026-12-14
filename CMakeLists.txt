cmake_minimum_required(VERSION 3.28...3.30)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)

project(${_name} VERSION ${_version})

option(ENABLE_FRONTEND_API "Use obs-frontend-api for UI functionality" ON)
option(ENABLE_QT "Use Qt functionality" ON)

include(compilerconfig)
include(defaults)
include(helpers)

add_library(${CMAKE_PROJECT_NAME} MODULE)

find_package(libobs REQUIRED)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::libobs)

if(ENABLE_FRONTEND_API)
  find_package(obs-frontend-api REQUIRED)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::obs-frontend-api)
endif()

if(ENABLE_QT)
  find_package(Qt6 REQUIRED COMPONENTS Widgets Core Network)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE Qt6::Core Qt6::Widgets Qt6::Network)
  target_compile_options(
    ${CMAKE_PROJECT_NAME}
    PRIVATE $<$<C_COMPILER_ID:Clang,AppleClang>:-Wno-quoted-include-in-framework-header -Wno-comma>
  )
  set_target_properties(
    ${CMAKE_PROJECT_NAME}
    PROPERTIES AUTOMOC ON AUTOUIC ON AUTORCC ON
  )
endif()

target_sources(
  ${CMAKE_PROJECT_NAME}
  PRIVATE
    src/plugin-main.cpp
    src/constants.hpp
    src/dock.cpp
    src/dock.hpp
    src/source-router.cpp
    src/source-router.hpp
    src/output.cpp
    src/output.hpp
    src/mixer.hpp
    src/caption-source.hpp
    src/caption-source.cpp
    src/jimaku.qrc
)

target_compile_features(${CMAKE_PROJECT_NAME} PRIVATE cxx_std_17)

set(ma_dir "${CMAKE_BINARY_DIR}/miniaudio")
file(MAKE_DIRECTORY "${ma_dir}")
file(DOWNLOAD "https://raw.githubusercontent.com/mackron/miniaudio/0.11.26/miniaudio.h"
  "${ma_dir}/miniaudio.h" EXPECTED_HASH SHA256=6b376c7fbb1352ba1e0e432ab66069b335ea9405e45cb6c30b97ef0f3c9c3e0e)
target_include_directories(${CMAKE_PROJECT_NAME} SYSTEM PRIVATE "${ma_dir}")
if(APPLE)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE "-framework CoreAudio" "-framework AudioToolbox" "-framework CoreFoundation")
elseif(UNIX)
  find_package(Threads REQUIRED)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE Threads::Threads ${CMAKE_DL_LIBS} m)
endif()

set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${_name})
if(MSVC)
  set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES PDB_NAME "${_name}-${PROJECT_VERSION}")
  target_link_options(${CMAKE_PROJECT_NAME} PRIVATE "/PDBALTPATH:%_PDB%")
endif()
