@echo off
setlocal
cd /d "%~dp0"
cargo test --offline --locked || exit /b 1
cargo build --offline --locked --release || exit /b 1
if not exist build mkdir build
rc /nologo /i native /c65001 /fo build\desk.res native\windows.rc || exit /b 1
cl /nologo /std:c11 /utf-8 /O2 /MD /D_CRT_SECURE_NO_WARNINGS native\windows.c /Fobuild\desk.obj /Febuild\Daydesk.exe ^
  /link /SUBSYSTEM:WINDOWS build\desk.res target\release\daydesk.lib ^
  user32.lib gdi32.lib shell32.lib ole32.lib uuid.lib advapi32.lib kernel32.lib ^
  ws2_32.lib bcrypt.lib userenv.lib ntdll.lib dbghelp.lib synchronization.lib
exit /b %errorlevel%
