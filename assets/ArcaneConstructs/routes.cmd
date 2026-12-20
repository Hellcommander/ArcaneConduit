@echo off
call "D:\tools\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
cl /nologo /std:c++20 /EHsc ArcaneConduit\assets\ArcaneSummons\route_test.cpp /FoBuild\FluxConstruct\routes.obj /FeBuild\FluxConstruct\routes.exe || exit /b 1
Build\FluxConstruct\routes.exe
