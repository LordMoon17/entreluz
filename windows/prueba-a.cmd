@echo off
rem Prueba A: mide los dos motores sin ningun juego. No instala ni cambia nada.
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
call :paso 8-fsr3-minimo tiempos --motor fsr3 --tam 256x256 --vueltas 1 || goto mal
call :paso 9-fsr3-720p tiempos --motor fsr3 --tam 1280x720 --vueltas 30 || goto mal
call :paso 10-fsr3-pruebas probar --motor fsr3 || goto mal
call :paso 11-fsr3-1080p tiempos --motor fsr3 --vueltas 300 || goto mal
call :paso 12-fsr3-ritmo60 tiempos --motor fsr3 --vueltas 300 --fps 60 || goto mal
call :paso 13-fsr3-calidad calidad --motor fsr3 --csv %S%\calidad-windows-fsr3.csv || goto mal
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
echo Los pasos 8 a 13 son de FSR 3; los anteriores, del motor propio.
echo Conserva la carpeta %S%.

:fin
if not defined SIN_PAUSA pause
endlocal
