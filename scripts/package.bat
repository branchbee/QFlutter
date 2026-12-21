@echo off
rem Windows launcher for scripts/package.sh (runs it with Git Bash).
setlocal
set "SCRIPT=%~dp0package.sh"
set "BASH="

for %%B in (bash.exe) do if not defined BASH set "BASH=%%~$PATH:B"
if not defined BASH if exist "%ProgramFiles%\Git\bin\bash.exe" set "BASH=%ProgramFiles%\Git\bin\bash.exe"
if not defined BASH if exist "%ProgramFiles%\Git\usr\bin\bash.exe" set "BASH=%ProgramFiles%\Git\usr\bin\bash.exe"
if not defined BASH if exist "%LOCALAPPDATA%\Programs\Git\bin\bash.exe" set "BASH=%LOCALAPPDATA%\Programs\Git\bin\bash.exe"

if not defined BASH (
  echo [package] Git Bash not found. Run scripts/package.sh from Git Bash instead.
  exit /b 1
)

"%BASH%" "%SCRIPT%" %*
exit /b %errorlevel%
