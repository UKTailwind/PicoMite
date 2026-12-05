@echo off
setlocal EnableExtensions EnableDelayedExpansion
cd /d "%~dp0" || exit /b 1

rem Build a single PicoMite V8 merge test variant.
rem Usage: build-v8-merge.bat [COMPILE] (default M2P2HDMIUSB).
rem Outputs: merge-v8\uf2\PicoMite-<COMPILE>.uf2
rem Uses Ninja from PATH or from the installed Pico SDK.

if not exist "CMakeLists.txt" (
    echo ERROR: Run this script from the pico-mm repository root.
    exit /b 1
)

set "version="
for /f "tokens=3" %%V in ('findstr /b /c:"#define VERSION " "Version.h"') do (
    if not defined version set "version=%%~V"
)
if not defined version (
    echo ERROR: VERSION not found in Version.h.
    exit /b 1
)

set "variants="
for /f "usebackq delims=" %%L in (`python -c "import pathlib,re,sys; s=pathlib.Path('CMakeLists.txt').read_text(encoding='utf-8'); m=re.search(r'set\(VALID_COMPILE_VARIANTS\s+(.*?)\)',s,re.S); sys.exit('VALID_COMPILE_VARIANTS not found') if not m else print(' '.join(re.findall(r'(?m)^\s*([A-Z][A-Z0-9]*)\s*$',m.group(1))))"`) do set "variants=%%L"
if not defined variants (
    echo ERROR: Cannot parse VALID_COMPILE_VARIANTS from CMakeLists.txt.
    exit /b 1
)
rem M2P2VGA4 is a release alias, not a separate CMake COMPILE value.
set "variants=%variants% M2P2VGA4"


set "target=%~1"
if not defined target set "target=M2P2HDMIUSB"
set "valid_target="
for %%V in (%variants%) do if /I "%%V"=="%target%" set "valid_target=1"
if not defined valid_target (
    echo ERROR: Unsupported COMPILE value "%target%".
    echo Valid variants: %variants%
    exit /b 1
)

rem Select an executable build tool; never trust a path without running it.
rem "for /r" can yield candidate paths even when ninja.exe is absent.
set "build_tool="
set "generator="
for /f "delims=" %%N in ('where ninja.exe 2^>nul') do (
    if not defined build_tool if exist "%%~fN" (
        "%%~fN" --version >nul 2>&1
        if not errorlevel 1 (
            set "build_tool=%%~fN"
            set "generator=Ninja"
        )
    )
)
if not defined build_tool if exist "%USERPROFILE%\.pico-sdk\" (
    for /r "%USERPROFILE%\.pico-sdk" %%N in (ninja.exe) do (
        if not defined build_tool if exist "%%~fN" (
            "%%~fN" --version >nul 2>&1
            if not errorlevel 1 (
                set "build_tool=%%~fN"
                set "generator=Ninja"
            )
        )
    )
)
rem Alternative for machines with MinGW Make installed but no Ninja.
if not defined build_tool (
    for /f "delims=" %%M in ('where mingw32-make.exe 2^>nul') do (
        if not defined build_tool if exist "%%~fM" (
            "%%~fM" --version >nul 2>&1
            if not errorlevel 1 (
                set "build_tool=%%~fM"
                set "generator=MinGW Makefiles"
            )
        )
    )
)
rem NMake is usable from the Visual Studio Developer Command Prompt.
if not defined build_tool (
    for /f "delims=" %%M in ('where nmake.exe 2^>nul') do (
        if not defined build_tool if exist "%%~fM" (
            "%%~fM" /? >nul 2>&1
            if not errorlevel 1 (
                set "build_tool=%%~fM"
                set "generator=NMake Makefiles"
            )
        )
    )
)
if not defined build_tool (
    echo ERROR: No working Ninja, MinGW Make, or NMake was found.
    echo Install Ninja or run from the Visual Studio Developer Command Prompt.
    exit /b 1
)
for %%N in ("%build_tool%") do set "PATH=%%~dpN;%PATH%"
echo Build tool: %build_tool% ^(%generator%^)
if not exist "merge-v8\uf2" mkdir "merge-v8\uf2" || exit /b 1
if not exist "merge-v8\build" mkdir "merge-v8\build" || exit /b 1

echo Firmware version: V%version%
echo Selected variant: %target%
echo Output: %CD%\merge-v8\uf2
echo.

call :build_one "%target%"
if errorlevel 1 (
    echo.
    echo FAILED: %target%
    exit /b 1
)

echo.
echo SUCCESS: %target% built in merge-v8\uf2
exit /b 0

:build_one
set "variant=%~1"
set "cmake_compile=%variant%"
set "cmake_options="
if /I "%variant%"=="M2P2VGA" set "cmake_options=-DM2P2_VGA_BITS=6"
if /I "%variant%"=="M2P2VGA4" (
    set "cmake_compile=M2P2VGA"
    set "cmake_options=-DM2P2_VGA_BITS=4"
)
set "builddir=%CD%\merge-v8\build\%variant%"
set "outfile=%CD%\merge-v8\uf2\PicoMite-%variant%.uf2"
echo.
echo ========== %variant% ==========

rem A previous run may have left a cache for a different generator.
if exist "%builddir%\CMakeCache.txt" (
    findstr /b /l /c:"CMAKE_GENERATOR:INTERNAL=%generator%" "%builddir%\CMakeCache.txt" >nul
    if errorlevel 1 (
        del /q "%builddir%\CMakeCache.txt" || exit /b 1
        if exist "%builddir%\CMakeFiles" rmdir /s /q "%builddir%\CMakeFiles" || exit /b 1
    )
)
cmake -S "%CD%" -B "%builddir%" -G "%generator%" -DCMAKE_MAKE_PROGRAM="%build_tool%" -DCOMPILE=%cmake_compile% %cmake_options% -DCMAKE_BUILD_TYPE=Release || exit /b 1
cmake --build "%builddir%" --config Release || exit /b 1

if not exist "%builddir%\PicoMite.uf2" (
    echo ERROR: Missing PicoMite.uf2 for %variant%.
    exit /b 1
)

rem Match the validation performed by the existing buildpicomite.bat.
pushd "%builddir%" || exit /b 1
python "%~dp0tools\GetHighestHexAddress.py" "PicoMite.hex" "PicoMite.elf.map"
if errorlevel 1 (
    popd
    exit /b 1
)
popd

copy /y "%builddir%\PicoMite.uf2" "%outfile%" >nul || exit /b 1
echo Created: "%outfile%"
exit /b 0
