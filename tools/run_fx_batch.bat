@echo off
rem Overnight Arcane Conduit projectile / explosion / flipbook generation.
rem Resume-safe. Re-run this in the morning if anything failed.
set AAMT_SD_KEEP_SERVER=1
python "%~dp0run_fx_batch.py" run %*
echo.
echo Exit %ERRORLEVEL%. Status: python "%~dp0run_fx_batch.py" status
pause
