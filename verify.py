import pefile
import sys

allowed = {
    b"kernel32.dll": {b"ExitProcess", b"GetModuleHandleW", b"lstrcmpW"},
    b"user32.dll": {b"DialogBoxParamW", b"EndDialog", b"GetDlgItemTextW", b"MessageBoxW"},
}

target = r"out\ReminderProbe.exe"
if sys.argv[1:] == ["app"]:
    target = r"out\OneClickReminder.exe"
    allowed = {
        b"kernel32.dll": set(b"""CloseHandle CompareFileTime CreateDirectoryW CreateFileW CreateMutexW CreateProcessW OpenMutexW
            CreateThread ExitProcess FindClose FindFirstFileW FindNextFileW FlushFileBuffers
            GetCommandLineW GetFileInformationByHandle GetLastError GetLocalTime GetModuleFileNameW
            GetModuleHandleW GetTickCount GetTimeZoneInformation LocalFree MulDiv MultiByteToWideChar
            ReadFile SetFilePointerEx Sleep WideCharToMultiByte WriteFile lstrcatW lstrcmpW
            lstrcmpiW lstrcpyW lstrcpynW lstrlenW""".split()),
        b"user32.dll": set(b"""AppendMenuW CreateDialogParamW CreatePopupMenu DestroyMenu DispatchMessageW
            DrawTextW GetClientRect GetCursorPos GetDC GetDlgItem GetDlgItemTextW GetMessageW
            IsDialogMessageW KillTimer LoadIconW MessageBoxW PostQuitMessage RegisterWindowMessageW
            ReleaseDC SendMessageW SetDlgItemTextW SetFocus SetForegroundWindow SetTimer SetWindowTextW
            EnumWindows GetPropW SetPropW SendMessageTimeoutW SetWindowLongW
            ShowWindow TrackPopupMenu TranslateMessage wsprintfW""".split()),
        b"ole32.dll": {b"CoCreateGuid", b"StringFromGUID2"},
        b"gdi32.dll": {b"CreateFontW", b"DeleteObject", b"GetDeviceCaps", b"SelectObject"},
        b"shell32.dll": {b"CommandLineToArgvW", b"Shell_NotifyIconW"},
    }
elif sys.argv[1:] == ["installer"]:
    target = r"out\InstallCheck.exe"
    allowed = {
        b"kernel32.dll": set(b"ExitProcess GetFileAttributesW GetModuleFileNameW GetLastError GetLocalTime lstrcatW lstrcpyW".split()),
        b"user32.dll": {b"MessageBoxW", b"wsprintfW"},
        b"ole32.dll": {b"CoInitialize", b"CoCreateInstance", b"CoUninitialize"},
        b"secur32.dll": {b"GetUserNameExW"},
    }

with pefile.PE(target) as pe:
    header = pe.OPTIONAL_HEADER
    if pe.FILE_HEADER.Machine != 0x14C or header.Magic != 0x10B or header.Subsystem != 2:
        raise SystemExit("Expected x86 PE32 GUI executable")
    if (header.MajorOperatingSystemVersion, header.MinorOperatingSystemVersion) != (5, 1) or (
        header.MajorSubsystemVersion, header.MinorSubsystemVersion
    ) != (5, 1):
        raise SystemExit("Expected OS and subsystem version 5.1")
    if hasattr(pe, "DIRECTORY_ENTRY_DELAY_IMPORT"):
        raise SystemExit("Unexpected delayed imports")
    for dll in pe.DIRECTORY_ENTRY_IMPORT:
        for entry in dll.imports:
            if entry.name not in allowed.get(dll.dll.lower(), set()):
                raise SystemExit(f"Unexpected import: {dll.dll!r} {entry.name or entry.ordinal}")
    if sys.argv[1:] != ["installer"] and not any(resource.id == 5 and any(item.id == 1 for item in resource.directory.entries)
               for resource in pe.DIRECTORY_ENTRY_RESOURCE.entries):
        raise SystemExit("Missing dialog resource")
    print("PASS:", target, "x86 GUI, OS/subsystem 5.1, named XP imports only")
