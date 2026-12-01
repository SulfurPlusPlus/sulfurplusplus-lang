@echo off
rem Backwards-compatible alias for sfpp.cmd
setlocal
set "PATH=%~dp0build;C:\msys64\mingw64\bin;%PATH%"
"%~dp0build\sfpp.exe" %*
endlocal
