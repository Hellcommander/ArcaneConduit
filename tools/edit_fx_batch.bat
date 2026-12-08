@echo off
rem AAMT img2img edit of overnight Arcane Conduit FX.
rem Parks the original still as *_v1.png, then remeshes / re-slices.
set AAMT_SD_KEEP_SERVER=1
python "%~dp0edit_fx_batch.py" run %*
echo.
echo Exit %ERRORLEVEL%. Status: python "%~dp0edit_fx_batch.py" status
pause
