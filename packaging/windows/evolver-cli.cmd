@echo off
rem Surface Evolver command line from the installed package. The installed
rem samples and manual are put on EVOLVERPATH, so a sample opens by name
rem (evolver-cli cube.fe) and the help command finds the manual from any
rem directory. Arguments are passed to evolver.exe unchanged.
setlocal
set "EVOLVERPATH=%~dp0fe;%~dp0doc"
"%~dp0evolver.exe" %*
exit /b %ERRORLEVEL%
