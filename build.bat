@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 (
    echo [ERROR] Failed to initialize VS2022 x64 environment.
    exit /b 1
)

if not exist "%~dp0bin" mkdir "%~dp0bin"
if not exist "%~dp0obj" mkdir "%~dp0obj"

set IMGUI_DIR=%~dp0third_party\imgui
set MH_DIR=%~dp0third_party\minhook

echo [1/3] Compiling MinHook + ImGui...
cl /nologo /c /O2 /MT /DNDEBUG /utf-8 /EHsc ^
    /I"%MH_DIR%\include" /I"%MH_DIR%\src" /I"%IMGUI_DIR%" /I"%IMGUI_DIR%\backends" ^
    /Fo"%~dp0obj\\" ^
    "%MH_DIR%\src\buffer.c" ^
    "%MH_DIR%\src\hook.c" ^
    "%MH_DIR%\src\trampoline.c" ^
    "%MH_DIR%\src\hde\hde64.c" ^
    "%IMGUI_DIR%\imgui.cpp" ^
    "%IMGUI_DIR%\imgui_draw.cpp" ^
    "%IMGUI_DIR%\imgui_tables.cpp" ^
    "%IMGUI_DIR%\imgui_widgets.cpp" ^
    "%IMGUI_DIR%\backends\imgui_impl_win32.cpp" ^
    "%IMGUI_DIR%\backends\imgui_impl_dx11.cpp"
if errorlevel 1 exit /b 1

echo [2/3] Compiling CameraSetterPro DLL...
ml64 /nologo /c /Fo"%~dp0obj\hook_thunks.obj" "%~dp0src\hook_thunks.asm"
if errorlevel 1 exit /b 1

cl /nologo /LD /O2 /std:c++17 /MT /DNDEBUG /utf-8 /EHsc /W3 ^
    /DWIN32_LEAN_AND_MEAN /DNOMINMAX ^
    /I"%~dp0src" /I"%MH_DIR%\include" /I"%IMGUI_DIR%" /I"%IMGUI_DIR%\backends" ^
    /Fo"%~dp0obj\\" /Fe"%~dp0bin\CameraSetterPro.dll" ^
    "%~dp0src\game_addresses.cpp" ^
    "%~dp0src\camera_math.cpp" ^
    "%~dp0src\dsc_controller.cpp" ^
    "%~dp0src\config_presets.cpp" ^
    "%~dp0src\hooks.cpp" ^
    "%~dp0src\imgui_overlay.cpp" ^
    "%~dp0src\main.cpp" ^
    "%~dp0obj\hook_thunks.obj" ^
    "%~dp0obj\buffer.obj" ^
    "%~dp0obj\hook.obj" ^
    "%~dp0obj\trampoline.obj" ^
    "%~dp0obj\hde64.obj" ^
    "%~dp0obj\imgui.obj" ^
    "%~dp0obj\imgui_draw.obj" ^
    "%~dp0obj\imgui_tables.obj" ^
    "%~dp0obj\imgui_widgets.obj" ^
    "%~dp0obj\imgui_impl_win32.obj" ^
    "%~dp0obj\imgui_impl_dx11.obj" ^
    user32.lib gdi32.lib d3d11.lib dxgi.lib
if errorlevel 1 exit /b 1

echo [3/3] Compiling UnitTests.exe...
cl /nologo /O2 /std:c++17 /MT /DNDEBUG /utf-8 /EHsc /W3 ^
    /DWIN32_LEAN_AND_MEAN /DNOMINMAX ^
    /I"%~dp0src" ^
    /Fo"%~dp0obj\\" /Fe"%~dp0bin\UnitTests.exe" ^
    "%~dp0src\camera_math.cpp" ^
    "%~dp0src\config_presets.cpp" ^
    "%~dp0tests\unit_tests.cpp"
if errorlevel 1 exit /b 1

echo [OK] Build succeeded: "%~dp0bin\CameraSetterPro.dll"
exit /b 0
