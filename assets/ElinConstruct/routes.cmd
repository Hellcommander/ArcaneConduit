@echo off
call "D:\tools\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
cl /nologo /std:c++20 /EHsc ArcaneConduit\assets\ElinSummons\route_test.cpp /FoBuild\ElinConstruct\routes.obj /FeBuild\ElinConstruct\routes.exe || exit /b 1
Build\ElinConstruct\routes.exe
