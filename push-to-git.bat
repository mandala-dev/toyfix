@echo off
setlocal
pushd "%~dp0" || exit /b 1
if exist "%ProgramFiles%\Git\bin\bash.exe" (
    "%ProgramFiles%\Git\bin\bash.exe" ./push-to-git.sh
) else (
    bash ./push-to-git.sh
)
set "result=%errorlevel%"
popd
exit /b %result%
