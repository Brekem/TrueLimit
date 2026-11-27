@echo off
call "F:\VisualStudio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if not exist build mkdir build
cl /nologo /std:c++17 /O2 /EHsc /W4 /I include tests\simulate.cpp /Fobuild\ /Febuild\simulate.exe || exit /b 1
build\simulate.exe
