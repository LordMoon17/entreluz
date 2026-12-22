cmake_minimum_required(VERSION 3.22)
project(entreluz VERSION 0.1.0 LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Solo hacen falta las cabeceras: el cargador de Vulkan se abre al ejecutar.
find_path(VULKAN_CABECERAS vulkan/vulkan.h HINTS $ENV{VULKAN_SDK}/include REQUIRED)
find_program(GLSLANG NAMES glslangValidator glslang REQUIRED)
find_package(Threads REQUIRED)

set(SHADERS luma reducir flujo mediana corte sintesis)
set(GEN ${CMAKE_CURRENT_BINARY_DIR}/shaders)
file(MAKE_DIRECTORY ${GEN})
foreach(s ${SHADERS})
  add_custom_command(
    OUTPUT ${GEN}/${s}.comp.h
    COMMAND ${GLSLANG} -V --target-env vulkan1.1 --quiet -I${CMAKE_SOURCE_DIR}/shaders
            --vn ${s}_comp -o ${GEN}/${s}.comp.h ${CMAKE_SOURCE_DIR}/shaders/${s}.comp
    DEPENDS shaders/${s}.comp shaders/comun.glsl
    VERBATIM)
  list(APPEND CABECERAS_SPIRV ${GEN}/${s}.comp.h)
endforeach()

# Shaders de AMD FSR 3.1.4 sin modificar, con el codigo de CPU reescrito en src/fsr3.
set(FFX ${CMAKE_SOURCE_DIR}/terceros/fidelityfx)
file(GLOB PASADAS_FFX CONFIGURE_DEPENDS ${FFX}/pasadas/*.glsl)
file(GLOB_RECURSE CABECERAS_FFX CONFIGURE_DEPENDS ${FFX}/gpu/*.h)
set(LISTA_INC "")
set(LISTA_ENUM "")
set(LISTA_TABLA "")
foreach(f ${PASADAS_FFX} ${CMAKE_SOURCE_DIR}/shaders/movimiento.comp)
  get_filename_component(n ${f} NAME_WE)
  string(REGEX REPLACE "^ffx_" "" n ${n})
  add_custom_command(
    OUTPUT ${GEN}/${n}.h
    COMMAND ${GLSLANG} -V --target-env vulkan1.1 --quiet -S comp -DFFX_GPU=1 -DFFX_GLSL=1 -DFFX_HALF=0
            -DFFX_FRAMEINTERPOLATION_OPTION_LOW_RES_MOTION_VECTORS=1 -DFFX_FRAMEINTERPOLATION_OPTION_JITTER_MOTION_VECTORS=0
            -DFFX_FRAMEINTERPOLATION_OPTION_INVERTED_DEPTH=0 -DFFX_OPTICALFLOW_OPTION_HDR_COLOR_INPUT=0
            -I${CMAKE_SOURCE_DIR}/shaders -I${FFX}/gpu -I${FFX}/gpu/opticalflow -I${FFX}/gpu/frameinterpolation
            --vn spv_${n} -o ${GEN}/${n}.h ${f}
    DEPENDS ${f} ${CABECERAS_FFX} shaders/comun.glsl
    VERBATIM)
  list(APPEND CABECERAS_FSR3 ${GEN}/${n}.h)
  string(APPEND LISTA_INC "#include \"${n}.h\"\n")
  string(APPEND LISTA_ENUM "    S_${n},\n")
  string(APPEND LISTA_TABLA "    {\"${n}\", spv_${n}, sizeof spv_${n}},\n")
endforeach()
file(CONFIGURE OUTPUT ${GEN}/fsr3_spirv.h @ONLY CONTENT "// Generado por CMake.
#pragma once
#include <cstddef>
#include <cstdint>
@LISTA_INC@
enum { 
@LISTA_ENUM@    NumSpirv };
static const struct { const char* nombre; const uint32_t* palabras; size_t bytes; } kSpirv[] = {
@LISTA_TABLA@};
")

add_library(nucleo STATIC src/nucleo/interpolador.cpp src/fsr3/fsr3.cpp ${CABECERAS_SPIRV} ${CABECERAS_FSR3})
target_include_directories(nucleo PUBLIC src/nucleo src/fsr3 PRIVATE ${GEN})
target_include_directories(nucleo SYSTEM PUBLIC ${VULKAN_CABECERAS})
set_target_properties(nucleo PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_executable(fgtool src/herramienta/principal.cpp src/herramienta/gpu.cpp
                      src/herramienta/escenas.cpp src/herramienta/metricas.cpp)
target_link_libraries(fgtool PRIVATE nucleo Threads::Threads ${CMAKE_DL_LIBS})
if(MSVC)
  target_compile_options(nucleo PRIVATE /W4)
  target_compile_options(fgtool PRIVATE /W4)
else()
  target_compile_options(nucleo PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
  target_compile_options(fgtool PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
endif()
if(MINGW)
  # Un solo .exe, sin DLL del compilador que copiar.
  target_link_options(fgtool PRIVATE -static)
endif()

# Capa de Vulkan: mide, copia o genera fotogramas dentro del juego.
add_library(capa MODULE src/capa/capa.cpp src/capa/generador.cpp)
target_include_directories(capa SYSTEM PRIVATE ${VULKAN_CABECERAS})
target_link_libraries(capa PRIVATE nucleo Threads::Threads)
set_target_properties(capa PROPERTIES OUTPUT_NAME entreluz_capa PREFIX "" SUFFIX ${CMAKE_SHARED_LIBRARY_SUFFIX}
                      CXX_VISIBILITY_PRESET hidden)
if(WIN32)
  set(CAPA_RUTA ".\\\\entreluz_capa.dll")
else()
  set(CAPA_RUTA "./entreluz_capa${CMAKE_SHARED_LIBRARY_SUFFIX}")
endif()
configure_file(src/capa/VkLayer_entreluz.json.in ${CMAKE_CURRENT_BINARY_DIR}/VkLayer_entreluz.json @ONLY)
add_executable(prueba_capa src/capa/prueba_capa.cpp)
target_include_directories(prueba_capa SYSTEM PRIVATE ${VULKAN_CABECERAS})
target_link_libraries(prueba_capa PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
if(NOT MSVC)
  target_compile_options(capa PRIVATE -Wall -Wextra -Wno-dll-attribute-on-redeclaration -Wno-missing-field-initializers -Wno-cast-function-type)
  target_compile_options(prueba_capa PRIVATE -Wall -Wextra -Wno-missing-field-initializers -Wno-cast-function-type)
endif()
if(MINGW)
  target_link_options(capa PRIVATE -static)
  target_link_options(prueba_capa PRIVATE -static)
  add_executable(entreluz WIN32 src/lanzador/entreluz.cpp)
  target_compile_definitions(entreluz PRIVATE UNICODE _UNICODE)
  target_compile_options(entreluz PRIVATE -Wall -Wextra -Wno-missing-field-initializers -municode)
  target_link_options(entreluz PRIVATE -static -municode)
endif()

enable_testing()
add_test(NAME capa-simulada COMMAND prueba_capa simulada $<TARGET_FILE:capa>)
set_tests_properties(capa-simulada PROPERTIES TIMEOUT 120)
foreach(m paso copia alterna auto genera prueba)
  add_test(NAME capa-real-${m} COMMAND prueba_capa real ${CMAKE_CURRENT_BINARY_DIR}/capa-${m}.tsv)
  set_tests_properties(capa-real-${m} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120 ENVIRONMENT
    "VK_ADD_LAYER_PATH=${CMAKE_CURRENT_BINARY_DIR};VK_INSTANCE_LAYERS=VK_LAYER_ENTRELUZ_fotogramas;ENTRELUZ_MODO=${m};ENTRELUZ_TURNO_MS=$<IF:$<STREQUAL:${m},prueba>,1000,500>;ENTRELUZ_HZ=120;ENTRELUZ_REGISTRO=${CMAKE_CURRENT_BINARY_DIR}/capa-${m}.tsv")
endforeach()
add_test(NAME metricas COMMAND fgtool probar-metricas)
add_test(NAME calidad COMMAND fgtool probar)
add_test(NAME fsr3 COMMAND fgtool probar --motor fsr3)
set_tests_properties(calidad fsr3 PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
