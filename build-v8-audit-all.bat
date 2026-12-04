@echo off
setlocal EnableExtensions EnableDelayedExpansion
cd /d "%~dp0" || exit /b 1
rem Reuse tested build-v8-merge.bat; build ALL variants and keep going on errors.
rem Usage: build-v8-audit-all.bat
if not exist "build-v8-merge.bat" (
 echo ERROR: build-v8-merge.bat is required in the same directory.
 exit /b 1
)
if not exist "CMakeLists.txt" exit /b 1
if not exist "merge-v8\logs" mkdir "merge-v8\logs" || exit /b 1
set "variants="
for /f "usebackq delims=" %%L in (`python -c "import pathlib,re,sys; s=pathlib.Path('CMakeLists.txt').read_text(encoding='utf-8'); m=re.search(r'set\(VALID_COMPILE_VARIANTS\s+(.*?)\)',s,re.S); sys.exit('VALID_COMPILE_VARIANTS not found') if not m else print(' '.join(re.findall(r'(?m)^\s*([A-Z][A-Z0-9]*)\s*$',m.group(1))))"`) do set "variants=%%L"
if not defined variants (
 echo ERROR: cannot parse VALID_COMPILE_VARIANTS.
 exit /b 1
)
rem Include the separate RGB121 release build of M2P2VGA.
set "variants=%variants% M2P2VGA4"
set /a ok=0,failed=0
for %%V in (%variants%) do (
 echo ========== %%V ==========
 call "%~dp0build-v8-merge.bat" %%V >"merge-v8\logs\%%V.log" 2>&1
 if errorlevel 1 (
  echo FAILED %%V - see merge-v8\logs\%%V.log
  set /a failed+=1
 ) else (
  echo OK %%V
  set /a ok+=1
 )
)
echo.
echo Finished: !ok! succeeded, !failed! failed.
python "%~dp0audit_flash_offsets.py" "merge-v8\build" 16
if errorlevel 1 exit /b 1
if not "!failed!"=="0" exit /b 1
exit /b 0
