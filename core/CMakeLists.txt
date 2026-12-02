# Schematic Resolve core: layout + CPU draw, plain C++17, no After Effects headers.

set(SR_LIBRARY_DATA ${CMAKE_CURRENT_SOURCE_DIR}/data/symbols.srl)
set(SR_LIBRARY_CPP ${CMAKE_CURRENT_BINARY_DIR}/symbols_data.cpp)
add_custom_command(
  OUTPUT ${SR_LIBRARY_CPP}
  COMMAND ${CMAKE_COMMAND} -DIN=${SR_LIBRARY_DATA} -DOUT=${SR_LIBRARY_CPP} -DVAR=kBuiltinSymbolLibrary
          -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedFile.cmake
  DEPENDS ${SR_LIBRARY_DATA} ${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedFile.cmake
  COMMENT "Embedding symbol library")

add_library(sr_core STATIC
  src/atlas.cpp
  src/image.cpp
  src/layout.cpp
  src/library.cpp
  src/params.cpp
  src/paramio.cpp
  src/raster.cpp
  src/render.cpp
  src/timing.cpp
  ${SR_LIBRARY_CPP})
target_include_directories(sr_core PUBLIC include)
set_target_properties(sr_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  target_compile_options(sr_core PRIVATE /W4 /fp:precise)
else()
  # No fast-math or FMA contraction: layout values must match the prototype's
  # IEEE double arithmetic exactly.
  target_compile_options(sr_core PRIVATE -Wall -Wextra -ffp-contract=off)
endif()

# Image file IO (stb) is kept out of sr_core so the plugin does not carry it.
add_library(sr_imageio STATIC src/imageio.cpp)
target_include_directories(sr_imageio PUBLIC include PRIVATE third_party/stb)
target_link_libraries(sr_imageio PUBLIC sr_core)
set_target_properties(sr_imageio PROPERTIES POSITION_INDEPENDENT_CODE ON)

find_package(Threads REQUIRED)

add_executable(sr_render tools/sr_render.cpp)
target_link_libraries(sr_render PRIVATE sr_imageio Threads::Threads)

add_executable(sr_compare tools/sr_compare.cpp)
target_link_libraries(sr_compare PRIVATE sr_imageio)

add_executable(sr_linear_sim tools/sr_linear_sim.cpp)
target_link_libraries(sr_linear_sim PRIVATE sr_imageio)

add_executable(sr_motion tools/sr_motion.cpp)
target_link_libraries(sr_motion PRIVATE sr_imageio)

# Generates prototype/pattern.png, the procedural test source.
add_executable(sr_testpattern tools/sr_testpattern.cpp)
target_include_directories(sr_testpattern PRIVATE third_party/stb)

add_subdirectory(tests)
