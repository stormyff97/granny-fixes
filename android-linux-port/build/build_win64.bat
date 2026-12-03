@echo off
setlocal
rem ============================================================================
rem granny-fixes: Granny 2.9.12 static library for Win64 (MSVC x64).
rem
rem   build_win64.bat <granny source folder> [output folder]
rem
rem Run it from an "x64 Native Tools Command Prompt" of Visual Studio, with
rem cmake and ninja in the PATH. Default output: _build\win64\lib
rem ============================================================================
if "%~1"=="" (
    echo Usage: %~nx0 ^<granny source folder^> [output folder]
    exit /b 1
)
set "HERE=%~dp0"
set "SRC=%~f1"
set "BUILD_DIR=%HERE%_build\win64"
set "OUT=%BUILD_DIR%\lib"
if not "%~2"=="" set "OUT=%~f2"

where cmake >nul 2>nul || (echo ERROR: cmake not found in the PATH. & exit /b 1)
where ninja >nul 2>nul || (echo ERROR: ninja not found in the PATH. & exit /b 1)
where cl >nul 2>nul || (echo ERROR: cl.exe not found. Open the "x64 Native Tools" prompt of Visual Studio. & exit /b 1)

rem If the build folder was configured for another source location, the
rem configuration fails: delete it and try once more from scratch.
call :configure
if errorlevel 1 (
    if not exist "%BUILD_DIR%" exit /b 1
    echo.
    echo Configuration failed: deleting "%BUILD_DIR%" and retrying from scratch.
    rmdir /s /q "%BUILD_DIR%"
    call :configure
)
if errorlevel 1 exit /b 1

cmake --build "%BUILD_DIR%" || exit /b 1
echo.
echo Library: %OUT%\granny2_static_x64.lib
endlocal
exit /b 0

:configure
cmake -S "%HERE%." -B "%BUILD_DIR%" -G Ninja -DCMAKE_BUILD_TYPE=Release ^
    -DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl ^
    -DGRANNY_SOURCE_DIR="%SRC%" -DGRANNY_OUTPUT_DIR="%OUT%"
exit /b %errorlevel%
