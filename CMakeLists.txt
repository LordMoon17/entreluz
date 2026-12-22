cmake_minimum_required(VERSION 3.22)
project(intercuadro VERSION 0.1.0 LANGUAGES CXX)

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

add_library(nucleo STATIC src/nucleo/interpolador.cpp ${CABECERAS_SPIRV})
target_include_directories(nucleo PUBLIC src/nucleo PRIVATE ${GEN})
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

enable_testing()
add_test(NAME metricas COMMAND fgtool probar-metricas)
add_test(NAME calidad COMMAND fgtool probar)
set_tests_properties(calidad PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
