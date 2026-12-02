# Schematic Resolve After Effects plugin.
#
# The parameter table and the mapping to the core are SDK-free and always
# built and tested. The effect itself needs the After Effects SDK:
#   cmake -S . -B build -DAE_SDK_DIR=/path/to/AfterEffectsSDK \
#         -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
# where AE_SDK_DIR is the folder that contains Examples/Headers/AE_Effect.h.

add_library(sr_plugin_params STATIC src/ParamTable.cpp src/ParamMapping.cpp)
target_include_directories(sr_plugin_params PUBLIC src)
target_link_libraries(sr_plugin_params PUBLIC sr_core)
set_target_properties(sr_plugin_params PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_executable(sr_plugin_tests tests/test_params.cpp ${PROJECT_SOURCE_DIR}/core/tests/test_main.cpp)
target_include_directories(sr_plugin_tests PRIVATE ${PROJECT_SOURCE_DIR}/core/tests)
target_link_libraries(sr_plugin_tests PRIVATE sr_plugin_params)
target_compile_definitions(sr_plugin_tests PRIVATE
  SR_GOLDEN_DIR="${PROJECT_SOURCE_DIR}/core/tests/golden" SR_TEST_OUT_DIR="${CMAKE_CURRENT_BINARY_DIR}")
add_test(NAME sr_plugin_tests COMMAND sr_plugin_tests)

set(AE_SDK_DIR "" CACHE PATH "After Effects SDK root (contains Examples/Headers/AE_Effect.h)")
if(NOT AE_SDK_DIR)
  message(STATUS "AE_SDK_DIR not set: the After Effects effect target is skipped (see plugin/README.md)")
  return()
endif()
if(NOT EXISTS "${AE_SDK_DIR}/Examples/Headers/AE_Effect.h")
  message(FATAL_ERROR "AE_SDK_DIR=${AE_SDK_DIR} does not contain Examples/Headers/AE_Effect.h")
endif()

set(AE_INCLUDES
  ${AE_SDK_DIR}/Examples/Headers
  ${AE_SDK_DIR}/Examples/Headers/SP
  ${AE_SDK_DIR}/Examples/Util
  ${AE_SDK_DIR}/Examples/Resources)

# PiPL: generated from EffectInfo.h by a host tool, then compiled to a resource.
add_executable(sr_gen_pipl pipl/gen_pipl.cpp)
target_include_directories(sr_gen_pipl PRIVATE src ${AE_INCLUDES})
set(SR_PIPL_R ${CMAKE_CURRENT_BINARY_DIR}/SchematicResolvePiPL.r)
add_custom_command(OUTPUT ${SR_PIPL_R}
  COMMAND sr_gen_pipl > ${SR_PIPL_R}
  DEPENDS sr_gen_pipl
  COMMENT "Generating PiPL source")

set(SR_EFFECT_SOURCES
  src/SchematicResolve.cpp
  ${AE_SDK_DIR}/Examples/Util/AEGP_SuiteHandler.cpp
  ${AE_SDK_DIR}/Examples/Util/MissingSuiteError.cpp)

if(APPLE)
  find_program(REZ Rez HINTS /usr/bin /Library/Developer/CommandLineTools/usr/bin REQUIRED)
  set(SR_RSRC ${CMAKE_CURRENT_BINARY_DIR}/SchematicResolve.rsrc)
  set(REZ_ARCHS)
  if(CMAKE_OSX_ARCHITECTURES)
    foreach(a ${CMAKE_OSX_ARCHITECTURES})
      list(APPEND REZ_ARCHS -arch ${a})
    endforeach()
  else()
    list(APPEND REZ_ARCHS -arch ${CMAKE_HOST_SYSTEM_PROCESSOR})
  endif()
  set(REZ_INCLUDES)
  foreach(d ${AE_INCLUDES})
    list(APPEND REZ_INCLUDES -i ${d})
  endforeach()
  add_custom_command(OUTPUT ${SR_RSRC}
    COMMAND ${REZ} -o ${SR_RSRC} -define __MACH__ ${REZ_ARCHS} ${REZ_INCLUDES} -useDF ${SR_PIPL_R}
    DEPENDS ${SR_PIPL_R}
    COMMENT "Compiling PiPL with Rez")
  set_source_files_properties(${SR_RSRC} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)

  add_library(SchematicResolve MODULE ${SR_EFFECT_SOURCES} ${SR_RSRC})
  set_target_properties(SchematicResolve PROPERTIES
    BUNDLE TRUE
    BUNDLE_EXTENSION plugin
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/resources/Info.plist.in
    MACOSX_BUNDLE_GUI_IDENTIFIER com.torus.SchematicResolve
    MACOSX_BUNDLE_BUNDLE_NAME "Schematic Resolve"
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    CXX_VISIBILITY_PRESET hidden)
  target_link_libraries(SchematicResolve PRIVATE "-framework CoreFoundation")
  add_custom_command(TARGET SchematicResolve POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_CURRENT_SOURCE_DIR}/resources/PkgInfo
            $<TARGET_BUNDLE_CONTENT_DIR:SchematicResolve>/PkgInfo)
elseif(WIN32)
  # PiPL on Windows: preprocess, PiPLtool, preprocess again (as the SDK samples do).
  find_program(PIPLTOOL PiPLtool HINTS ${AE_SDK_DIR}/Examples/Resources REQUIRED)
  set(SR_RC ${CMAKE_CURRENT_BINARY_DIR}/SchematicResolvePiPL.rc)
  set(CL_INCLUDES)
  foreach(d ${AE_INCLUDES})
    list(APPEND CL_INCLUDES /I ${d})
  endforeach()
  add_custom_command(OUTPUT ${SR_RC}
    COMMAND cl ${CL_INCLUDES} /EP ${SR_PIPL_R} > SchematicResolvePiPL.rr
    COMMAND ${PIPLTOOL} SchematicResolvePiPL.rr SchematicResolvePiPL.rrc
    COMMAND cl /D "MSWindows" /EP SchematicResolvePiPL.rrc > ${SR_RC}
    DEPENDS ${SR_PIPL_R}
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    COMMENT "Compiling PiPL with PiPLtool")
  add_library(SchematicResolve MODULE ${SR_EFFECT_SOURCES} ${SR_RC})
  set_target_properties(SchematicResolve PROPERTIES SUFFIX ".aex")
  target_compile_definitions(SchematicResolve PRIVATE MSWindows WIN32 _WINDOWS)
else()
  message(FATAL_ERROR "After Effects plugins build on macOS or Windows only")
endif()

target_include_directories(SchematicResolve PRIVATE src ${AE_INCLUDES})
target_link_libraries(SchematicResolve PRIVATE sr_plugin_params sr_core)
