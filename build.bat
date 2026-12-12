@echo off
setlocal EnableExtensions

rem ============================================================
rem  Build VehicleSpawnerByVynnn.asi  (x86, MSVC, PluginSDK)
rem  Pemakaian:  build.bat            -> build biasa (cepat)
rem              build.bat rebuild    -> bangun ulang PluginSDK dari nol
rem ============================================================

set "SDK=C:\DevTools\ASI-Compiler\Tools\PluginSDK"
set "NAME=VehicleSpawnerByVynnn"
set "BUILD=build"
set "OBJ=%BUILD%\sdkobj"
set "SDKLIB=%BUILD%\plugin_sdk.lib"

call "C:\DevTools\ASI-Compiler\Tools\MSVC\devcmd.bat" -arch=x86 >nul

where cl.exe >nul 2>&1
if errorlevel 1 (
    echo [ERROR] cl.exe tidak ditemukan. Environment MSVC gagal dimuat.
    goto :fail
)
if not exist "%SDK%\shared\plugin.h" (
    echo [ERROR] PluginSDK tidak ditemukan di: %SDK%
    goto :fail
)

if /i "%~1"=="rebuild" if exist "%BUILD%" rmdir /s /q "%BUILD%"
if not exist "%OBJ%" mkdir "%OBJ%"

set INCS=/I"%SDK%\plugin_sa" /I"%SDK%\plugin_sa\game_sa" /I"%SDK%\plugin_sa\game_sa\enums" /I"%SDK%\plugin_sa\game_sa\rw" /I"%SDK%\shared" /I"%SDK%\shared\game" /I"%SDK%\hooking" /I"%SDK%\injector" /I"%SDK%\safetyhook"
set DEFS=/DGTASA /DPLUGIN_SGV_10US /DRW /D_CRT_SECURE_NO_WARNINGS /D_USING_V110_SDK71_

rem ---------- [1/2] PluginSDK -> static lib (hanya sekali) ----------
if exist "%SDKLIB%" goto :build_main

echo [1/2] Membangun PluginSDK (sekali saja, bisa beberapa menit)...

cl /nologo /c /MP /O2 /Gy /EHsc /std:c++latest /MT %INCS% %DEFS% /Fo%OBJ%\ "%SDK%\plugin_sa\game_sa\*.cpp" "%SDK%\shared\*.cpp" "%SDK%\shared\game\*.cpp" "%SDK%\hooking\*.cpp" "%SDK%\safetyhook\*.cpp"
if errorlevel 1 goto :fail

rem Zydis.c adalah file C, dikompilasi terpisah tanpa opsi C++
cl /nologo /c /O2 /Gy /MT /I"%SDK%\safetyhook" /D_CRT_SECURE_NO_WARNINGS /Fo%OBJ%\ "%SDK%\safetyhook\Zydis.c"
if errorlevel 1 goto :fail

(for %%f in ("%OBJ%\*.obj") do @echo "%%~ff") > "%BUILD%\objs.rsp"
lib /nologo /OUT:%SDKLIB% @%BUILD%\objs.rsp
if errorlevel 1 (
    del "%SDKLIB%" 2>nul
    goto :fail
)

rem ---------- [2/2] Mod -> .asi ----------
:build_main
echo [2/2] Compile %NAME%.asi ...

cl /nologo /O2 /Gy /EHsc /std:c++latest /MT /LD %INCS% %DEFS% Main.cpp /Fo%BUILD%\ /Fe:%NAME%.asi /link /MACHINE:X86 /IMPLIB:%BUILD%\%NAME%.lib /LIBPATH:"%SDK%\shared\bass" user32.lib gdi32.lib %SDKLIB%
if errorlevel 1 goto :fail

echo.
echo [OK] Berhasil: %NAME%.asi
goto :end

:fail
echo.
echo [GAGAL] Build berhenti karena error di atas.
echo         Jika error muncul dari PluginSDK, coba: build.bat rebuild

:end
echo.
pause
endlocal