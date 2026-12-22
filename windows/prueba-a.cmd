@echo off
rem Prueba A: mide el interpolador sin ningun juego. No instala ni cambia nada.
rem Va de menos a mas trabajo de GPU y se para en el primer fallo.
setlocal
cd /d "%~dp0"
if not exist fgtool.exe (
  echo Falta fgtool.exe en esta carpeta.
  goto fin
)
set S=resultados-a
if not exist %S% mkdir %S%
if not defined AURORA_MESA_DEBUG set AURORA_MESA_DEBUG=nosoft
del /q %S%\estado.txt 2>nul

call :paso 1-arranque probar-metricas || goto mal
call :paso 2-minimo tiempos --tam 256x256 --vueltas 1 || goto mal
call :paso 3-720p tiempos --tam 1280x720 --vueltas 30 || goto mal
call :paso 4-pruebas probar || goto mal
call :paso 5-1080p tiempos --vueltas 300 || goto mal
call :paso 6-1080p-ritmo60 tiempos --vueltas 300 --fps 60 || goto mal
call :paso 7-calidad calidad --csv %S%\calidad-windows.csv || goto mal
>>%S%\estado.txt echo TERMINADA
echo.
echo Prueba completa. Conserva la carpeta %S%.
goto fin

:paso
echo Paso %1...
>>%S%\estado.txt echo %1 empezado
set NOMBRE=%1
set ORDEN=%2
shift
shift
set RESTO=
:mas
if "%~1"=="" goto lanzar
set RESTO=%RESTO% %1
shift
goto mas
:lanzar
fgtool.exe %ORDEN%%RESTO% >%S%\%NOMBRE%.txt 2>&1
set C=%errorlevel%
>>%S%\estado.txt echo %NOMBRE% codigo %C%
exit /b %C%

:mal
>>%S%\estado.txt echo PARADA
echo.
echo Se ha parado en el paso %NOMBRE%. No sigas con las pruebas B y C.
echo Conserva la carpeta %S%.

:fin
if not defined SIN_PAUSA pause
endlocal
