@echo off
REM Compile the ArcaneConduit Papyrus sources to .pex
REM Mirrors the shared SFCoreFixes / PapyrusCompileRelease.cmd flags.

setlocal
set "PROJ=%~dp0"
set "GAMEROOT=%PROJ%..\.."
set "COMPILER=%GAMEROOT%\Tools\Papyrus Compiler\PapyrusCompiler.exe"
set "BASE=%GAMEROOT%\Data\Scripts\Source\Base"
set "USER=%GAMEROOT%\Data\Scripts\Source\User"
set "SRC=%PROJ%Source"
set "OUT=%PROJ%Scripts"
set "FLAGS=%BASE%\Starfield_Papyrus_Flags.flg"

if not exist "%COMPILER%" (
  echo ERROR: PapyrusCompiler.exe not found at "%COMPILER%"
  exit /b 1
)
if not exist "%OUT%" mkdir "%OUT%"

echo *************************************
echo  ArcaneConduit - Papyrus RELEASE
echo  -optimize -release -final
echo *************************************

set "SOURCE=%GAMEROOT%\Data\Scripts\Source"
"%COMPILER%" "%SRC%" -import="%SRC%;%USER%;%BASE%;%SOURCE%" -output="%OUT%" -flags="%FLAGS%" -all -release -final -optimize
set RC=%ERRORLEVEL%

if %RC% NEQ 0 (
  echo.
  echo COMPILE FAILED  ^(exit %RC%^)
  exit /b %RC%
)

echo.
echo Compiled to "%OUT%"

REM Deploy to the loose script folder the game reads at runtime.
set "DEPLOY=%GAMEROOT%\Data\Scripts"
if not exist "%DEPLOY%" mkdir "%DEPLOY%"
copy /y "%OUT%\arc_*.pex" "%DEPLOY%\" >nul
if errorlevel 1 (
  echo WARNING: could not deploy .pex to "%DEPLOY%"
) else (
  echo Deployed arc_*.pex to "%DEPLOY%"
)
exit /b 0
