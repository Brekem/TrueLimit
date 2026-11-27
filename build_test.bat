@echo off
rem Builds and runs the TrueLimit tests with MSVC (and clang if Visual Studio has it). Set VCVARS if Visual Studio
rem is somewhere else.
cd /d "%~dp0"
if "%VCVARS%"=="" set "VCVARS=C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VCVARS%" set "VCVARS=F:\VisualStudio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
call "%VCVARS%" >nul 2>nul
if not exist build mkdir build

echo === C++ test (MSVC) ===
cl /nologo /std:c++17 /O2 /EHsc /W4 /WX /I include tests\simulate.cpp /Fobuild\ /Febuild\simulate.exe || exit /b 1
build\simulate.exe || exit /b 1

echo.
echo === C API: truelimit.dll + a plain C program (MSVC) ===
cl /nologo /LD /std:c++17 /O2 /EHsc /W4 /WX /DTRUELIMIT_BUILD_DLL /I include src\truelimit_c.cpp /Fobuild\ /Febuild\truelimit.dll || exit /b 1
cl /nologo /std:c11 /O2 /W4 /WX /DTRUELIMIT_DLL /I include tests\c_api.c /Fobuild\ /Febuild\c_api.exe build\truelimit.lib || exit /b 1
build\c_api.exe || exit /b 1

fc /b include\truelimit.h unreal\TrueLimit\Source\TrueLimit\ThirdParty\truelimit.h >nul || (echo The Unreal plugin's copy of truelimit.h is out of date. & exit /b 1)

where clang++ >nul 2>nul
if errorlevel 1 (
    echo.
    echo clang++ not found: skipped the clang build.
    exit /b 0
)
echo.
echo === C++ test (clang) ===
clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Iinclude tests\simulate.cpp -o build\simulate_clang.exe || exit /b 1
build\simulate_clang.exe || exit /b 1
