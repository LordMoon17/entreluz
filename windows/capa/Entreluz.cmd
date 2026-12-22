@echo off
rem Menu de Entreluz. No toca el registro, el controlador ni el juego.
setlocal
cd /d "%~dp0"
rem configurar.cmd es opcional: LANZADOR (otro programa que abre el juego).
set "LANZADOR="
if exist configurar.cmd call configurar.cmd
if not exist registros mkdir registros
:menu
set "MODO=no"
if exist modo.txt set /p MODO=<modo.txt
cls
echo ENTRELUZ - generacion de fotogramas (experimental)
echo.
echo   Estado: %MODO%        (no = apagada)
echo.
echo   1. Comprobar que funciona, sin abrir el juego (15 segundos)
echo   2. Apagar: el juego se abre como siempre
echo   3. Prueba: 10 s generando y 10 s sin generar (cuadro verde = generando)
echo   4. Automatico: genera solo cuando el juego va lento
echo   5. Copiar la linea de Steam CON Entreluz
echo   6. Copiar la linea de Steam NORMAL (para quitar Entreluz)
echo   0. Salir
echo.
set "OP="
set /p OP=Elige: 
if "%OP%"=="1" goto comprobar
if "%OP%"=="2" goto apagar
if "%OP%"=="3" goto prueba
if "%OP%"=="4" goto auto
if "%OP%"=="5" goto linea
if "%OP%"=="6" goto normal
if "%OP%"=="0" exit /b 0
goto menu

:apagar
>modo.txt echo no
goto menu
:prueba
>modo.txt echo prueba
goto menu
:auto
>modo.txt echo auto
goto menu

:comprobar
set "PREFIJO="
if defined LANZADOR set PREFIJO="%LANZADOR%" --sin-medir
rem Sin trabajo entre fotogramas: mide los Hz reales y prueba el freno.
set PRUEBA_TRABAJO_MS=0
for %%M in (paso genera) do (
  echo.
  echo Probando el modo %%M. Se abre una ventana durante 5 segundos...
  if exist "registros\comprobar-%%M.txt" del "registros\comprobar-%%M.txt"
  start "" /wait "%~dp0entreluz.exe" --modo %%M %PREFIJO% "%~dp0prueba_capa.exe" real - "%~dp0registros\comprobar-%%M.txt"
  if exist "registros\comprobar-%%M.txt" (type "registros\comprobar-%%M.txt") else echo RESULTADO: HAY FALLOS, el programa no llego a abrirse
)
set PRUEBA_TRABAJO_MS=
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
