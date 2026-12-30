#include "reminder.h"
#include <shellapi.h>

static const Profile *cfg;
static Reader reader;
static Incident incident;
static const wchar_t *output;
static wchar_t status[128];
static bool preview, demo;
static HWND window;
static NOTIFYICONDATAW icon;
static UINT restart;
static constexpr UINT MATCH = WM_APP + 1, STATUS = WM_APP + 2, TRAY = WM_APP + 3;
static constexpr UINT HEALTH = WM_APP + 4;
static constexpr auto production = L"Local\\OneClickReminder";
static constexpr auto marker = L"OneClickReminder.Legacy.Monitor";
static DWORD lastPoll, pollError = ERROR_NOT_READY;
static bool polled;

static void fail(const wchar_t *why) {
    MessageBoxW(nullptr, why, L"OneClick Reminder", MB_ICONERROR | MB_TOPMOST);
    ExitProcess(1);
}

static DWORD WINAPI monitor(void *) {
    for (;;) {
        DWORD matches, first;
        DWORD error = reader.poll(*cfg, matches, first);
        SendMessageW(window, STATUS, error, 0);
        if (matches)
            SendMessageW(window, MATCH, matches, first);
        Sleep(cfg->interval);
    }
}

static void updateTray(bool add) {
    icon.cbSize = NOTIFYICONDATAW_V1_SIZE;
    icon.hWnd = window;
    icon.uID = 1;
    icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    icon.uCallbackMessage = TRAY;
    icon.hIcon = LoadIconW(nullptr, IDI_INFORMATION);
    lstrcpynW(icon.szTip, status, 64);
    if (!Shell_NotifyIconW(add ? NIM_ADD : NIM_MODIFY, &icon)) {
        if (!SetTimer(window, 1, 3000, nullptr))
            fail(L"Cannot create tray icon or retry timer.");
    } else {
        KillTimer(window, 1);
    }
}

static void raisePopup() {
    ShowWindow(window, SW_RESTORE);
    SetForegroundWindow(window);
    SetFocus(GetDlgItem(window, 104));
}

bool recordMatches(DWORD matches, DWORD first) {
    bool opening = !incident.count;
    if (!incident.receive(matches, first))
        fail(L"Cannot create an incident ID.");
    if (opening) {
        SetDlgItemTextW(window, 104, L"");
        SetDlgItemTextW(window, 105, L"");
    }
    wchar_t caption[128];
    wsprintfW(caption, L"OneClick Reminder%s - %u occurrence(s)",
              preview ? L" [PREVIEW]" : demo ? L" [DEMO]" : L"", incident.count);
    SetWindowTextW(window, caption);
    if (!incident.show(output, *cfg))
        SetDlgItemTextW(window, 105, L"Cannot write popup log. Check folder access and retry Confirm.");
    return opening;
}

static void confirm() {
    if (!incident.count)
        return;
    wchar_t id[10];
    GetDlgItemTextW(window, 104, id, 10);
    if (!validId(id)) {
        SetDlgItemTextW(window, 105, L"Enter exactly eight digits.");
        SetFocus(GetDlgItem(window, 104));
    } else if (!incident.finish(output, *cfg, id)) {
        SetDlgItemTextW(window, 105, L"Cannot save acknowledgement. Check folder access and retry Confirm.");
    } else {
        SetDlgItemTextW(window, 104, L"");
        ShowWindow(window, SW_HIDE);
        if (preview)
            PostQuitMessage(0);
    }
}

static void menu() {
    HMENU popup = CreatePopupMenu();
    if (!popup || !AppendMenuW(popup, MF_STRING, 1, L"Monitoring status") ||
        !AppendMenuW(popup, MF_STRING | (incident.count && !preview && !demo ? MF_GRAYED : 0),
                     2, L"Exit"))
        fail(L"Cannot open the tray menu.");
    POINT point;
    GetCursorPos(&point);
    SetForegroundWindow(window);
    int choice = TrackPopupMenu(popup, TPM_RETURNCMD | TPM_RIGHTBUTTON, point.x, point.y, 0, window, nullptr);
    DestroyMenu(popup);
    if (choice == 1)
        MessageBoxW(window, status, cfg->title, MB_ICONINFORMATION);
    if (choice == 2 && (!incident.count || preview || demo))
        PostQuitMessage(0);
}

bool recordPoll(DWORD error) {
    lastPoll = GetTickCount();
    bool changed = !polled || pollError != error;
    polled = true;
    pollError = error;
    return changed;
}

static INT_PTR CALLBACK dialog(HWND hwnd, UINT message, WPARAM w, LPARAM l) {
    if (restart && message == restart) {
        updateTray(true);
        return TRUE;
    }
    switch (message) {
    case WM_SYSCOMMAND:
        return (w & 0xfff0) == SC_MOVE;
    case WM_NCLBUTTONDOWN:
        return w == HTCAPTION;
    case WM_WINDOWPOSCHANGING:
        if (hwnd == window)
            reinterpret_cast<WINDOWPOS *>(l)->flags |= SWP_NOMOVE;
        return FALSE;
    case HEALTH:
        SetWindowLongW(hwnd, DWLP_MSGRESULT,
            !polled || GetTickCount() - lastPoll > 120000 ? 3 : pollError ? 2 : 1);
        return TRUE;
    case WM_CLOSE:
        if (preview || demo)
            PostQuitMessage(0);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(w) == IDOK)
            confirm();
        return TRUE;
    case MATCH:
        if (recordMatches(w, l))
            raisePopup();
        return TRUE;
    case STATUS: {
        if (!recordPoll(w))
            return TRUE;
        const wchar_t *mode = demo ? L"Demo" : L"OneClick Reminder";
        if (w)
            wsprintfW(status, L"%s: Retrying (Windows error %u)", mode, w);
        else
            wsprintfW(status, L"%s: Listening", mode);
        updateTray(false);
        if (!audit(output, status, w != 0))
            MessageBoxW(window, L"Cannot write monitoring status to the audit log.", cfg->title, MB_ICONERROR);
        return TRUE;
    }
    case TRAY:
        if (l == WM_RBUTTONUP)
            menu();
        else if (l == WM_LBUTTONDBLCLK) {
            if (incident.count)
                raisePopup();
            else
                MessageBoxW(window, status, cfg->title, MB_ICONINFORMATION);
        }
        return TRUE;
    case WM_TIMER:
        if (w == 1)
            updateTray(true);
        return TRUE;
    }
    return FALSE;
}

static void label(int control, const wchar_t *text, int points, bool bold) {
    HWND item = GetDlgItem(window, control);
    HDC dc = GetDC(item);
    if (!dc)
        fail(L"Display unavailable.");
    RECT bounds;
    GetClientRect(item, &bounds);
    HFONT font = nullptr;
    for (; points >= 8; --points) {
        font = CreateFontW(-MulDiv(points, GetDeviceCaps(dc, LOGPIXELSY), 72), 0, 0, 0,
            bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH, L"Tahoma");
        if (!font)
            fail(L"Cannot create dialog font.");
        HGDIOBJ old = SelectObject(dc, font);
        RECT measured = bounds;
        DrawTextW(dc, text, -1, &measured, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
        SelectObject(dc, old);
        if (measured.bottom <= bounds.bottom && measured.right <= bounds.right)
            break;
        DeleteObject(font);
        font = nullptr;
    }
    ReleaseDC(item, dc);
    if (!font || !SetWindowTextW(item, text))
        fail(L"Cannot display profile text. Check font and instruction length.");
    SendMessageW(item, WM_SETFONT, (WPARAM)font, TRUE);
}

HWND createReminder(const Profile &profile, const wchar_t *directory) {
    cfg = &profile;
    output = directory;
    window = CreateDialogParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), nullptr, dialog, 0);
    if (!window)
        fail(L"Cannot create the reminder dialog.");
    wchar_t plain[160];
    int n = 0;
    bool bold = false, inside = false;
    for (auto p = profile.instruction; *p;) {
        if (*p != '<')
            plain[n++] = *p++;
        else if (!inside && p[1] == 'b' && p[2] == '>') {
            bold = inside = true;
            p += 3;
        } else if (inside && p[1] == '/' && p[2] == 'b' && p[3] == '>') {
            inside = false;
            p += 4;
        } else
            fail(L"Only paired <b> emphasis tags are supported.");
    }
    if (!n || inside)
        fail(L"Empty instruction or missing closing tag.");
    plain[n] = 0;
    label(101, profile.title, 26, true);
    label(102, plain, profile.fontSize, bold);
    label(103, profile.prompt, 13, false);
    label(104, L"00000000", 15, true);
    SetDlgItemTextW(window, 104, L"");
    return window;
}

static BOOL CALLBACK findMonitor(HWND hwnd, LPARAM data) {
    if (!GetPropW(hwnd, marker))
        return TRUE;
    *reinterpret_cast<HWND *>(data) = hwnd;
    return FALSE;
}

DWORD monitorHealth(HWND target) {
    DWORD_PTR result = 0;
    if (!SendMessageTimeoutW(target, HEALTH, 0, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 5000, &result))
        return 0;
    return result;
}

static DWORD check(const wchar_t *exe, const wchar_t *base) {
    HANDLE instance = OpenMutexW(SYNCHRONIZE, FALSE, production);
    bool launch = !instance && GetLastError() == ERROR_FILE_NOT_FOUND;
    if (instance)
        CloseHandle(instance);
    else if (!launch) {
        audit(base, L"Check: cannot inspect existing reminder", true);
        return 4;
    }
    if (launch) {
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION process;
        wchar_t command[MAX_PATH + 16];
        wsprintfW(command, L"\"%s\" --auto", exe);
        if (!CreateProcessW(exe, command, nullptr, nullptr, FALSE, 0, nullptr, base, &startup, &process)) {
            audit(base, L"Check: could not start reminder", true);
            return 4;
        }
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
    // The scheduled action must finish even when the reminder stays open.
    DWORD health = 0;
    for (int attempt = 0; attempt < 20; ++attempt) {
        HWND target = nullptr;
        EnumWindows(findMonitor, reinterpret_cast<LPARAM>(&target));
        if (target) {
            health = monitorHealth(target);
            if (health != 3)
                break;
        }
        Sleep(500);
    }
    const wchar_t *message = health == 1 ? (launch ? L"Check: restarted and listening" : L"Check: listening") :
                             health == 2 ? L"Check: running but retrying log access" :
                                           L"Check: no responsive monitor or recent poll";
    if (!audit(base, message, health != 1))
        return 5;
    return health == 1 ? 0 : health == 2 ? 2 : 3;
}

extern "C" void start() {
    static Profile profile;
    static wchar_t base[MAX_PATH], directory[MAX_PATH];
    int argc;
    auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv)
        fail(L"Cannot read startup arguments.");
    preview = argc == 2 && !lstrcmpW(argv[1], L"--preview");
    demo = argc == 2 && !lstrcmpW(argv[1], L"--demo");
    bool checking = argc == 2 && !lstrcmpW(argv[1], L"--check");
    bool automatic = argc == 2 && !lstrcmpW(argv[1], L"--auto");
    if (argc != 1 && !preview && !demo && !checking && !automatic)
        fail(L"Use no arguments, --demo, --preview or --check.");
    LocalFree(argv);
    DWORD n = GetModuleFileNameW(nullptr, base, MAX_PATH);
    if (!n || n >= MAX_PATH)
        fail(L"Install in a shorter local path.");
    wchar_t exe[MAX_PATH];
    lstrcpyW(exe, base);
    while (n && base[n - 1] != '\\')
        --n;
    base[n] = 0;
    if (checking)
        ExitProcess(check(exe, base));
    HANDLE mutex = CreateMutexW(nullptr, FALSE, preview ? L"Local\\OneClickReminder.Preview" :
                               demo ? L"Local\\OneClickReminder.Demo" : production);
    if (!mutex)
        fail(L"Cannot claim the reminder session.");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (automatic)
            ExitProcess(0);
        fail(L"Reminder already running in this session. Check the tray.");
    }
    if (auto error = loadProfile(base, profile))
        fail(error);
    if (demo || preview) {
        if (!join(directory, base, preview ? L"preview" : L"demo") ||
            (!CreateDirectoryW(directory, nullptr) && GetLastError() != ERROR_ALREADY_EXISTS))
            fail(L"Cannot create the test log folder.");
    } else
        lstrcpyW(directory, base);
    if (!audit(directory, preview ? L"Started (preview)" : demo ? L"Started (demo)" : L"Started (legacy)"))
        fail(L"Cannot create the daily audit log. Use a writable local folder.");
    createReminder(profile, directory);
    if (!demo && !preview && !SetPropW(window, marker, window))
        fail(L"Cannot register the reminder for scheduled checks.");
    restart = RegisterWindowMessageW(L"TaskbarCreated");
    lstrcpyW(status, preview ? L"OneClick Reminder: Preview" : L"OneClick Reminder: Starting");
    updateTray(true);
    if (preview) {
        recordMatches(1, 1);
        raisePopup();
    } else {
        HANDLE thread = CreateThread(nullptr, 0, monitor, nullptr, 0, nullptr);
        if (!thread)
            fail(L"Cannot start monitoring.");
        CloseHandle(thread);
    }
    MSG message;
    int result;
    while ((result = GetMessageW(&message, nullptr, 0, 0)) > 0) {
        if (!IsDialogMessageW(window, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    Shell_NotifyIconW(NIM_DELETE, &icon);
    if (result < 0 || !audit(output, L"Exited"))
        fail(L"Reminder shutdown failed.");
    ExitProcess(0);
}
