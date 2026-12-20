@echo off
call "D:\tools\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set "F=ArcaneConduit\MadScience\plugins\FluidProbe\src"
cl /nologo /std:c++20 /EHsc /I"%F%" ArcaneConduit\assets\ArcaneConstructs\madscience_test.cpp "%F%\FluidTags.cpp" /FoBuild\FluxConstruct\ /FeBuild\FluxConstruct\madscience_test.exe || exit /b 1
Build\FluxConstruct\madscience_test.exe < Build\FluxConstruct\Seal\tags.txt
