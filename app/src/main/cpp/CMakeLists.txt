cmake_minimum_required(VERSION 3.22.1)
project(animadreams LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Biblioteca completa de pincéis AnimBrush (500 entradas + máscaras/texturas).
set(ANIMBRUSH_BUILD_DEMO OFF CACHE BOOL "Disable standalone AnimBrush demo in the app" FORCE)
add_subdirectory(animbrush)

# Núcleo portátil (sem Android): modelo, pincel, animação, perform, histórico, I/O, exportação.
file(GLOB CORE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/core/*.cpp)
add_library(pdcore STATIC ${CORE_SOURCES})
target_include_directories(pdcore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(pdcore PUBLIC animbrush)
target_compile_options(pdcore PRIVATE -Wall -Wextra -O2)

# Biblioteca nativa carregada pelo Kotlin (System.loadLibrary("animadreams")).
add_library(animadreams SHARED
  platform/jni_bridge.cpp
  platform/gl_renderer.cpp
  platform/media_export.cpp)
target_include_directories(animadreams PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/platform)
target_compile_options(animadreams PRIVATE -Wall -Wextra -O2)
target_link_libraries(animadreams PRIVATE pdcore android log EGL GLESv3 mediandk)
