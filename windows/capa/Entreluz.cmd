@echo off
rem Menu de la capa de paso. No toca el registro, el controlador ni el juego.
setlocal
cd /d "%~dp0"
rem configurar.cmd es opcional: LANZADOR (otro programa que abre el juego) y CONTROLADOR (.json de Vulkan).
set "LANZADOR="
set "CONTROLADOR="
if exist configurar.cmd call configurar.cmd
if not exist registros mkdir registros
:menu
set "MODO=no"
if exist modo.txt set /p MODO=<modo.txt
cls
echo ENTRELUZ - capa de paso (experimental, todavia no genera fotogramas)
echo.
echo   Estado: %MODO%        (no = apagada)
echo.
echo   1. Comprobar que funciona, sin abrir el juego (15 segundos)
echo   2. Activar para el juego (copia 10 s si, 10 s no)
echo   3. Apagar (el juego se abre como siempre)
echo   4. Copiar la linea de Steam CON Entreluz
echo   5. Copiar la linea de Steam NORMAL (para quitar Entreluz)
echo   6. Prueba A x64, sin juego (unos minutos)
echo   0. Salir
echo.
set "OP="
set /p OP=Elige: 
if "%OP%"=="1" goto comprobar
if "%OP%"=="2" goto activar
if "%OP%"=="3" goto apagar
if "%OP%"=="4" goto linea
if "%OP%"=="5" goto normal
if "%OP%"=="6" goto pruebaa
if "%OP%"=="0" exit /b 0
goto menu

:activar
>modo.txt echo alterna
goto menu
:apagar
>modo.txt echo no
goto menu

:comprobar
set "ENTRELUZ_TURNO_MS=500"
set "PREFIJO="
if defined LANZADOR set PREFIJO="%LANZADOR%" --sin-medir
for %%M in (paso alterna) do (
  echo.
  echo Probando el modo %%M. Se abre una ventana de color durante 5 segundos...
  if exist "registros\comprobar-%%M.txt" del "registros\comprobar-%%M.txt"
  start "" /wait "%~dp0entreluz.exe" --modo %%M %PREFIJO% "%~dp0prueba_capa.exe" real - "%~dp0registros\comprobar-%%M.txt"
  if exist "registros\comprobar-%%M.txt" (type "registros\comprobar-%%M.txt") else echo RESULTADO: HAY FALLOS, el programa no llego a abrirse
)
set "ENTRELUZ_TURNO_MS="
echo.
echo Sigue solo si las dos dicen RESULTADO: TODO BIEN
if not defined SIN_PAUSA pause
goto menu

:linea
if defined LANZADOR (set LINEA="%~dp0entreluz.exe" "%LANZADOR%" %%command%% -force-vulkan) else set LINEA="%~dp0entreluz.exe" %%command%% -force-vulkan
goto copiar
:normal
if defined LANZADOR (set LINEA="%LANZADOR%" %%command%% -force-vulkan) else set LINEA=-force-vulkan
:copiar
echo %LINEA%| clip
echo.
echo Copiada. Pegala en Steam ^> PEAK ^> Propiedades ^> Parametros de lanzamiento,
echo en lugar de la que haya:
echo.
echo %LINEA%
echo.
if not defined SIN_PAUSA pause
goto menu

:pruebaa
if not exist "%~d0\Entreluz-prueba-A\x64\prueba-a.cmd" goto sinpruebaa
if defined CONTROLADOR set "VK_DRIVER_FILES=%CONTROLADOR%"
pushd "%~d0\Entreluz-prueba-A\x64"
call prueba-a.cmd
popd
set "VK_DRIVER_FILES="
goto menu
:sinpruebaa
echo No esta la carpeta Entreluz-prueba-A\x64
if not defined SIN_PAUSA pause
goto menu
