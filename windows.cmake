# Compilacion cruzada con llvm-mingw:
#   cmake -B build-win -DCMAKE_TOOLCHAIN_FILE=windows.cmake -DDESTINO=x86_64
# DESTINO: x86_64, aarch64 o arm64ec. La herramienta debe estar en el PATH.
set(CMAKE_SYSTEM_NAME Windows)
if(NOT DESTINO)
  set(DESTINO x86_64)
endif()
set(CMAKE_SYSTEM_PROCESSOR ${DESTINO})
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES DESTINO)
set(CMAKE_CXX_COMPILER ${DESTINO}-w64-mingw32-clang++)
set(CMAKE_RC_COMPILER ${DESTINO}-w64-mingw32-windres)
