@echo off
setlocal enabledelayedexpansion

:: Record start time
set "start_time=%time%"
echo Build started at: %start_time%
echo.

set "extension=.uf2"
set "directory=../uf2/"
set "generator=NMake Makefiles"
set "artifact=PicoMite.uf2"
set "mapfile=PicoMite.elf.map"
set "hexfile=PicoMite.hex"
set "binfile=PicoMite.bin"
set "failed_target="
set "active_build_dir="
set "exit_code=0"

:: Take the version straight from Version.h so the .uf2 names can never drift
:: from the firmware they contain - bumping VERSION is the only edit needed.
call :read_version
if errorlevel 1 (
    endlocal
    exit /b 1
)

:: Recover from a previous interrupted run that left a stray "build" directory
:: (one of buildRP2040L / buildRP2350L was renamed to build but never renamed back)
call :recover_build_dir
if errorlevel 1 (
    endlocal
    exit /b 1
)

:: Target lists: space separated "COMPILE:outputfilename" entries
set "targets_rp2040=PICO:PicoMiteRP2040 PICOMIN:PicoMiteRP2040MIN PICOUSB:PicoMiteRP2040USB VGA:PicoMiteRP2040VGA M2P1VGA:PicoMiteM2P1VGA M1P1VGA:PicoMiteM1P1VGA M1P1HDMI:PicoMiteM1P1HDMI Z0P1HDMI:PicoMiteZ0P1HDMI VGAUSB:PicoMiteRP2040VGAUSB WEB:WebMiteRP2040"
set "targets_rp2350=WEBRP2350:WebMiteRP2350 VGARP2350:PicoMiteRP2350VGA VGAUSBRP2350:PicoMiteRP2350VGAUSB PICORP2350:PicoMiteRP2350 PICOUSBRP2350:PicoMiteRP2350USB PICOBTRP2350:PicoMiteRP2350BT PICOBTHRP2350:PicoMiteRP2350BTH HDMI:PicoMiteHDMI M2P2HDMI:PicoMiteM2P2HDMI M2P2HDMIUSB:PicoMiteM2P2HDMIUSB M2P2VGA:PicoMiteM2P2VGA M2P2VGA4:PicoMiteM2P2VGA4 M1P2VGA:PicoMiteM1P2VGA M1P2HDMI:PicoMiteM1P2HDMI Z0P2HDMI:PicoMiteZ0P2HDMI HDMIUSB:PicoMiteHDMIUSB HDMIWEB:PicoMiteHDMIWEB HDMIUSBWIFI:PicoMiteHDMIUSBWEB HDMIBTH:PicoMiteHDMIBTH PC3:PicoMitePC3 PICOCALC:PicoMitePicoCalc WEBUSBRP2350:WebMiteRP2350USB"

:: Parse the optional build target argument
::   (none)   -> build everything
::   rp2040   -> build every RP2040 variant
::   rp2350   -> build every RP2350 variant
::   <COMPILE>-> build a single named variant (e.g. PICO, HDMIWEB)
set "build_arg=%~1"

if /i "%build_arg%"=="rp2040" goto :do_rp2040
if /i "%build_arg%"=="rp2350" goto :do_rp2350
if "%build_arg%"=="" goto :do_all
goto :do_variant

:do_all
echo Building ALL targets
echo.
call :build_group "buildRP2040L" "targets_rp2040" ""
if errorlevel 1 goto :fail
call :build_group "buildRP2350L" "targets_rp2350" ""
if errorlevel 1 goto :fail
goto :summary

:do_rp2040
echo Building all RP2040 targets
echo.
call :build_group "buildRP2040L" "targets_rp2040" ""
if errorlevel 1 goto :fail
goto :summary

:do_rp2350
echo Building all RP2350 targets
echo.
call :build_group "buildRP2350L" "targets_rp2350" ""
if errorlevel 1 goto :fail
goto :summary

:do_variant
:: Validate the requested variant against both lists
set "valid=0"
for %%T in (%targets_rp2040% %targets_rp2350%) do (
    for /f "tokens=1 delims=:" %%A in ("%%T") do (
        if /i "%build_arg%"=="%%A" set "valid=1"
    )
)
if "%valid%"=="0" (
    echo Unknown build target: %build_arg%
    echo.
    echo Usage: buildpicomite.bat [ rp2040 ^| rp2350 ^| ^<variant^> ]
    echo   no argument  - build all targets
    echo   rp2040       - build all RP2040 variants
    echo   rp2350       - build all RP2350 variants
    echo.
    echo Valid variants:
    echo   RP2040: PICO PICOMIN PICOUSB VGA M2P1VGA M1P1VGA M1P1HDMI Z0P1HDMI VGAUSB WEB
    echo   RP2350: WEBRP2350 VGARP2350 VGAUSBRP2350 PICORP2350 PICOUSBRP2350 PICOBTRP2350 PICOBTHRP2350 HDMI M2P2HDMI M2P2HDMIUSB M2P2VGA M2P2VGA4 M1P2VGA M1P2HDMI Z0P2HDMI HDMIUSB HDMIWEB HDMIUSBWIFI HDMIBTH PC3 PICOCALC WEBUSBRP2350
    endlocal
    exit /b 1
)
echo Building variant %build_arg%
echo.
call :build_group "buildRP2040L" "targets_rp2040" "%build_arg%"
if errorlevel 1 goto :fail
call :build_group "buildRP2350L" "targets_rp2350" "%build_arg%"
if errorlevel 1 goto :fail
goto :summary

:fail
set "exit_code=1"
echo.
echo Build failed for target: %failed_target%
if defined active_build_dir if exist build call :deactivate_build_dir "%active_build_dir%" >nul 2>&1

:summary

:: Record end time and calculate elapsed time
set "end_time=%time%"
echo.
echo ========================================
echo Build completed at: %end_time%
echo Build started at:   %start_time%

:: Calculate elapsed time
call :elapsed_time "%start_time%" "%end_time%"

:: endlocal and exit must be ONE statement. As two lines, endlocal runs
:: first and discards exit_code, so the next line expands to a bare
:: "exit /b" and every failed build reported success to its caller.
endlocal & exit /b %exit_code%

:read_version
:: Read the firmware version out of Version.h, which holds a single line of the
:: form   #define VERSION "6.03.02b4"   and set fixed_string to V<version>, the
:: suffix every .uf2 file name carries. Version.h is located relative to this
:: script (%~dp0) rather than the current directory, because the build
:: subroutines chdir into the build directory.
:: The %%~V modifier strips the surrounding quotes from the "6.03.02b4" token.
set "fixed_string="
if not exist "%~dp0Version.h" (
    echo ERROR: "%~dp0Version.h" not found - cannot determine the firmware version.
    exit /b 1
)
for /f "tokens=3" %%V in ('findstr /b /c:"#define VERSION" "%~dp0Version.h"') do (
    if not defined fixed_string set "fixed_string=V%%~V"
)
if not defined fixed_string (
    echo ERROR: no #define VERSION line in "%~dp0Version.h".
    exit /b 1
)
echo Building version %fixed_string% ^(from Version.h^)
echo.
exit /b 0

:recover_build_dir
:: If a leftover "build" directory exists, rename it back to whichever of the
:: real build directories is currently missing.
if not exist "build\" exit /b 0
if not exist "buildRP2040L\" (
    echo Recovering leftover build directory -^> buildRP2040L
    ren build buildRP2040L || exit /b 1
    exit /b 0
)
if not exist "buildRP2350L\" (
    echo Recovering leftover build directory -^> buildRP2350L
    ren build buildRP2350L || exit /b 1
    exit /b 0
)
echo ERROR: a "build" directory exists but both buildRP2040L and buildRP2350L
echo        are also present - cannot determine which one to restore.
exit /b 1

:activate_build_dir
set "active_build_dir=%~1"
:: Reuse the persistent per-chip build dir if it exists (keeps its CMake
:: cache). On a fresh checkout it won't exist yet - the build dirs are
:: git-ignored - so configure into a new "build" instead of failing the
:: rename. deactivate_build_dir renames "build" back to %~1, creating it.
if exist "%~1\" (
    ren "%~1" build || exit /b 1
) else (
    mkdir build || exit /b 1
)
cd build || exit /b 1
exit /b 0

:deactivate_build_dir
cd .. || exit /b 1
:: Dropbox (or an indexer) may briefly hold a handle on files in "build",
:: making the rename fail with "Access is denied". Retry until it succeeds
:: instead of relying on a single fixed wait.
set "ren_attempts=0"
:deactivate_retry
ren build "%~1" 2>nul
if not exist "build\" (
    set "active_build_dir="
    exit /b 0
)
set /a "ren_attempts+=1"
if %ren_attempts% geq 40 (
    echo ERROR: could not rename "build" back to %~1 after %ren_attempts% attempts.
    echo        Something is holding files in the directory ^(try pausing Dropbox^).
    exit /b 1
)
echo Waiting for "build" directory to be released ^(attempt %ren_attempts%^)...
:: NOTE: do not use "timeout" here - it aborts immediately with "Input
:: redirection is not supported" whenever stdin is redirected (i.e. any
:: non-interactive invocation), turning the 40 spaced retries into 40
:: instant ones exactly when Dropbox is most likely still holding the
:: handle. "ping -n 4" waits ~3s regardless of how stdin is attached.
ping -n 4 127.0.0.1 >nul
goto :deactivate_retry

:build_group
:: %1 = build dir name, %2 = name of target-list variable, %3 = variant filter (empty = all)
set "grp_dir=%~1"
set "grp_list=!%~2!"
set "grp_filter=%~3"

:: Skip the whole group (and its rename/timeout) if nothing in it matches the filter
set "grp_match=0"
for %%T in (%grp_list%) do (
    for /f "tokens=1 delims=:" %%A in ("%%T") do (
        if "!grp_filter!"=="" set "grp_match=1"
        if /i "!grp_filter!"=="%%A" set "grp_match=1"
    )
)
if "%grp_match%"=="0" exit /b 0

call :activate_build_dir "%grp_dir%"
if errorlevel 1 exit /b 1

for %%T in (%grp_list%) do (
    for /f "tokens=1,2 delims=:" %%A in ("%%T") do (
        set "do_build=0"
        if "!grp_filter!"=="" set "do_build=1"
        if /i "!grp_filter!"=="%%A" set "do_build=1"
        if "!do_build!"=="1" (
            call :build_target "%%~A" "%%~B"
            if errorlevel 1 exit /b 1
        )
    )
)

call :deactivate_build_dir "%grp_dir%"
if errorlevel 1 exit /b 1
exit /b 0

:build_target
set "compile=%~1"
set "filename=%~2"
set "failed_target=%compile%"
set "cmake_compile=%compile%"
set "vga_bits="
if /i "%compile%"=="M2P2VGA" set "vga_bits=6"
if /i "%compile%"=="M2P2VGA4" (
    set "cmake_compile=M2P2VGA"
    set "vga_bits=4"
)

echo ========================================
echo Building %compile%
echo ========================================

rem CMAKE_BUILD_TYPE is pinned: the build dir is reused across variants and can
rem inherit a stale Debug configuration from a VSCode/CMake-Tools session, which
rem silently produces larger, less-optimised images. Release is the only thing
rem this script should ever build.
if defined vga_bits (
    cmake -G "%generator%" -DCOMPILE=%cmake_compile% -DM2P2_VGA_BITS=%vga_bits% -DCMAKE_BUILD_TYPE=Release .. || exit /b 1
) else (
    cmake -G "%generator%" -DCOMPILE=%cmake_compile% -DCMAKE_BUILD_TYPE=Release .. || exit /b 1
)
nmake || exit /b 1

rem The flash / RAM / heap / lfs-alignment checks run BEFORE the .uf2 is
rem published, so a variant that fails them leaves nothing in ..\uf2\ to be
rem flashed by mistake - and leaves the previous good image in place rather
rem than deleting it for a replacement that never arrives.
python ../tools/GetHighestHexAddress.py "%hexfile%" "%mapfile%" || exit /b 1

if not exist "..\uf2\" mkdir "..\uf2"
if exist "%directory%%filename%%fixed_string%%extension%" del "%directory%%filename%%fixed_string%%extension%"
copy "%artifact%" "%directory%%filename%%fixed_string%%extension%" >nul || exit /b 1
echo "%directory%%filename%%fixed_string%%extension%"
rem The raw image goes out beside the .uf2 under the same name. It is what a
rem debug probe needs: OpenOCD cannot read a .uf2, and programs this file at
rem 0x10000000. Both come from the same link, so they hold the same firmware.
if exist "%directory%%filename%%fixed_string%.bin" del "%directory%%filename%%fixed_string%.bin"
copy "%binfile%" "%directory%%filename%%fixed_string%.bin" >nul || exit /b 1
echo "%directory%%filename%%fixed_string%.bin"
echo.
exit /b 0

:elapsed_time
setlocal
:: NOTE: %time% zero-pads its fields, and "set /a" reads a leading zero as
:: an octal prefix - so 08 and 09 are invalid digits and abort the
:: expression with "Invalid number", leaving the variable unset and the
:: elapsed time nonsense (only for builds spanning an 08/09 field, which is
:: why this went unnoticed). Capture the fields as text, then force decimal
:: with 10<field> %% 100, which maps both "8" and "08" to 8 and also copes
:: with the single-digit hour some locales emit as " 9:05:03.12".
:: Parse start time
set "start=%~1"
for /f "tokens=1-4 delims=:., " %%a in ("%start%") do (
    set "sh=%%a"
    set "sm=%%b"
    set "ss=%%c"
    set "sx=%%d"
)
set /a "start_h=10%sh% %% 100"
set /a "start_m=10%sm% %% 100"
set /a "start_s=10%ss% %% 100"
set /a "start_ms=10%sx% %% 100"

:: Parse end time
set "end=%~2"
for /f "tokens=1-4 delims=:., " %%a in ("%end%") do (
    set "eh=%%a"
    set "em=%%b"
    set "es=%%c"
    set "ex=%%d"
)
set /a "end_h=10%eh% %% 100"
set /a "end_m=10%em% %% 100"
set /a "end_s=10%es% %% 100"
set /a "end_ms=10%ex% %% 100"

:: Convert to total centiseconds (1/100th of a second)
set /a "start_cs=(start_h*360000)+(start_m*6000)+(start_s*100)+start_ms"
set /a "end_cs=(end_h*360000)+(end_m*6000)+(end_s*100)+end_ms"

:: Handle midnight rollover
if %end_cs% lss %start_cs% set /a "end_cs+=8640000"

:: Calculate difference
set /a "diff_cs=end_cs-start_cs"

:: Convert back to hours, minutes, seconds
set /a "hours=diff_cs/360000"
set /a "remainder=diff_cs%%360000"
set /a "minutes=remainder/6000"
set /a "remainder=remainder%%6000"
set /a "seconds=remainder/100"
set /a "centisecs=remainder%%100"

:: Format with leading zeros
if %hours% lss 10 set "hours=0%hours%"
if %minutes% lss 10 set "minutes=0%minutes%"
if %seconds% lss 10 set "seconds=0%seconds%"
if %centisecs% lss 10 set "centisecs=0%centisecs%"

echo Elapsed time:       %hours%:%minutes%:%seconds%.%centisecs%
echo ========================================
endlocal
goto :eof
