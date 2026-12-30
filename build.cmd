@echo off
setlocal
cd /d "%~dp0" || exit /b 1
set "zig=.tools\ziglang\zig.exe"
set "defs=.tools\ziglang\lib\libc\mingw\lib32"
if not exist out mkdir out || exit /b 1
for %%d in (kernel32 user32 ole32 gdi32 shell32 secur32) do (
    "%zig%" dlltool -m i386 -k -d "%defs%\%%d.def" -l out\%%d.lib || exit /b 1
)
"%zig%" rc /fo out\probe.res probe.rc || exit /b 1
"%zig%" c++ -target x86-windows-gnu -march=i586 -Os -fno-stack-protector -fno-exceptions -fno-rtti -Wall -Wextra -Werror -c probe.cpp -o out\probe.obj || exit /b 1
"%zig%" lld-link /machine:x86 /subsystem:windows,5.01 /osversion:5.01 /entry:start /nodefaultlib /out:out\ReminderProbe.exe out\probe.obj out\probe.res out\kernel32.lib out\user32.lib || exit /b 1
set "PYTHONPATH=%CD%\.tools"
python verify.py || exit /b 1
"%zig%" rc /fo out\reminder.res src\reminder.rc || exit /b 1
set "compile=c++ -target x86-windows-gnu -march=i586 -Os -ffreestanding -fno-stack-protector -fno-exceptions -fno-rtti -Wall -Wextra -Werror -c"
for %%s in (profile monitor audit main schedule) do (
    "%zig%" %compile% src\%%s.cpp -o out\%%s.obj || exit /b 1
)
set "linkflags=/machine:x86 /osversion:5.01 /nodefaultlib out\profile.obj out\monitor.obj out\audit.obj out\kernel32.lib out\user32.lib out\ole32.lib out\main.obj out\reminder.res out\gdi32.lib out\shell32.lib"
"%zig%" lld-link %linkflags% /entry:start /subsystem:windows,5.01 /out:out\OneClickReminder.exe || exit /b 1
"%zig%" lld-link /machine:x86 /osversion:5.01 /entry:start /subsystem:windows,5.01 /nodefaultlib /out:out\InstallCheck.exe out\schedule.obj out\kernel32.lib out\user32.lib out\ole32.lib out\secur32.lib || exit /b 1
python verify.py app || exit /b 1
python verify.py installer || exit /b 1
"%zig%" %compile% test.cpp -o out\test.obj || exit /b 1
"%zig%" lld-link %linkflags% /entry:teststart /subsystem:console,5.01 /out:out\test.exe out\test.obj || exit /b 1
python package.py
exit /b %errorlevel%
