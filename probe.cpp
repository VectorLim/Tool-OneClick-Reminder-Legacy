#define WIN32_LEAN_AND_MEAN
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0501
#include <windows.h>

static INT_PTR CALLBACK dialog(HWND window, UINT message, WPARAM command, LPARAM) {
    if (message == WM_INITDIALOG)
        return TRUE;
    if (message != WM_COMMAND)
        return FALSE;

    switch (LOWORD(command)) {
    case IDCANCEL:
        return EndDialog(window, IDCANCEL);
    case IDOK: {
        wchar_t input[10];
        if (GetDlgItemTextW(window, 100, input, 10) != 8 ||
            lstrcmpW(input, L"12345678") != 0) {
            MessageBoxW(window, L"Enter the test code 12345678.", L"Try again", MB_ICONWARNING);
            return TRUE;
        }
        MessageBoxW(window, L"Dialog and input test passed.", L"OneClick Reminder", MB_ICONINFORMATION);
        return EndDialog(window, IDOK);
    }
    default:
        return FALSE;
    }
}

extern "C" void start() {
    INT_PTR result = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1),
                                     nullptr, dialog, 0);
    if (result != IDOK && result != IDCANCEL) {
        MessageBoxW(nullptr, L"Could not open test dialog.", L"OneClick Reminder", MB_ICONERROR);
        ExitProcess(1);
    }
    ExitProcess(result == IDOK ? 0 : 2);
}
