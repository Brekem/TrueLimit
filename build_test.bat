@echo off
rem Builds and runs the Brekem Generation test with MSVC. Set VCVARS if Visual Studio is somewhere else.
cd /d "%~dp0"
if "%VCVARS%"=="" set "VCVARS=C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VCVARS%" set "VCVARS=F:\VisualStudio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
call "%VCVARS%" >nul 2>nul
if not exist build mkdir build
cl /nologo /std:c++17 /O2 /EHsc /W4 /I include tests\simulate.cpp /Fobuild\ /Febuild\simulate.exe || exit /b 1
build\simulate.exe
