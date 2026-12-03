cmake_minimum_required(VERSION 3.16)
project(ColonyPlanner CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

# OpenGL 2.1 runs on almost any GPU from the last ~15 years (and old Intel chips).
set(COLONY_GL_VERSION "2.1" CACHE STRING "OpenGL version for raylib (2.1 or 3.3)")
set(OPENGL_VERSION ${COLONY_GL_VERSION} CACHE STRING "" FORCE)

# raylib 5.5 is downloaded and built automatically the first time you configure.
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
include(FetchContent)
FetchContent_Declare(raylib
  GIT_REPOSITORY https://github.com/raysan5/raylib.git
  GIT_TAG 5.5
  GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(raylib)
# raylib's bundled third-party code prints harmless warnings; hide them.
if(NOT MSVC)
  target_compile_options(raylib PRIVATE -w)
endif()

add_executable(colony src/main.cpp src/map.cpp src/sim.cpp src/sprites.cpp)
target_link_libraries(colony PRIVATE raylib)
if(MSVC)
  target_compile_options(colony PRIVATE /O2 /W3)
  set_target_properties(colony PROPERTIES LINK_FLAGS_RELEASE "/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup")
else()
  target_compile_options(colony PRIVATE -O2 -Wall)
endif()
# Fonts and other assets are copied next to the executable after each build.
add_custom_command(TARGET colony POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:colony>/assets)
if(APPLE)
  target_link_libraries(colony PRIVATE "-framework IOKit" "-framework Cocoa" "-framework OpenGL")
endif()
