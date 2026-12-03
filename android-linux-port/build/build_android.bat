@echo off
setlocal
rem ============================================================================
rem granny-fixes: Granny 2.9.12 static library for Android arm64-v8a.
rem
rem   build_android.bat <granny source folder> [output folder]
rem
rem Needs cmake and ninja in the PATH and NDKROOT set to the Android NDK
rem (for example the one Unreal Engine uses). Default output:
rem _build\android-arm64\lib
rem ============================================================================
if "%~1"=="" (
    echo Usage: %~nx0 ^<granny source folder^> [output folder]
    exit /b 1
)
set "HERE=%~dp0"
set "SRC=%~f1"
set "BUILD_DIR=%HERE%_build\android-arm64"
set "OUT=%BUILD_DIR%\lib"
if not "%~2"=="" set "OUT=%~f2"

where cmake >nul 2>nul || (echo ERROR: cmake not found in the PATH. & exit /b 1)
where ninja >nul 2>nul || (echo ERROR: ninja not found in the PATH. & exit /b 1)
if "%NDKROOT%"=="" (echo ERROR: NDKROOT is not set. & exit /b 1)
if not exist "%NDKROOT%\build\cmake\android.toolchain.cmake" (
    echo ERROR: NDK toolchain not found: "%NDKROOT%\build\cmake\android.toolchain.cmake"
    exit /b 1
)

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
echo Library: %OUT%\libgranny2_static_arm64.a
endlocal
exit /b 0

:configure
cmake -S "%HERE%." -B "%BUILD_DIR%" -G Ninja -DCMAKE_BUILD_TYPE=Release ^
    -DCMAKE_TOOLCHAIN_FILE="%NDKROOT%\build\cmake\android.toolchain.cmake" ^
    -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26 -DANDROID_STL=c++_shared ^
    -DGRANNY_SOURCE_DIR="%SRC%" -DGRANNY_OUTPUT_DIR="%OUT%"
exit /b %errorlevel%
