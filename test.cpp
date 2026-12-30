#include "src/reminder.h"

static Reader reader;
static Profile cfg;

#define CHECK(expr) do { if (!(expr)) ExitProcess(__LINE__); } while (0)

static void write(const wchar_t *name, const char *line, bool replace = false) {
    HANDLE f = CreateFileW(name, FILE_APPEND_DATA, 7, nullptr, replace ? CREATE_ALWAYS : OPEN_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    CHECK(f != INVALID_HANDLE_VALUE);
    DWORD n, size = lstrlenA(line);
    CHECK(WriteFile(f, line, size, &n, nullptr) && n == size);
    CHECK(CloseHandle(f));
}

extern "C" void teststart() {
    const wchar_t *error = loadProfile(L".", cfg);
    if (error)
        ExitProcess(1000);
    // Never poll the configured machine share from a build test.
    lstrcpyW(cfg.directory, L".");
    HWND dialog = createReminder(cfg, L"records");
    wchar_t title[64];
    CHECK(GetDlgItemTextW(dialog, 101, title, 64) && !lstrcmpW(title, cfg.title));
    CHECK(GetDlgItem(dialog, 104) && GetDlgItem(dialog, IDOK));
    RECT before, after;
    CHECK(GetWindowRect(dialog, &before));
    CHECK(SetWindowPos(dialog, nullptr, before.left + 100, before.top + 100, 0, 0,
                       SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE));
    CHECK(GetWindowRect(dialog, &after) && before.left == after.left && before.top == after.top);
    CHECK(monitorHealth(dialog) == 3);
    CHECK(recordPoll(ERROR_BAD_NETPATH) && monitorHealth(dialog) == 2);
    CHECK(recordPoll(ERROR_SUCCESS) && monitorHealth(dialog) == 1);
    const wchar_t *name = cfg.timestamped ? L"SpecialMaterialManagerAUTOLOG_20261223000001.LOG" : L"EVENT.DAT";
    const char *event = cfg.timestamped ? "set EVENT 'Feeder Loaded (1011)'\r\n" : "SCREEN UNLOADED\n";
    if (cfg.timestamped)
        write(L"SpecialMaterialManagerAUTOLOG_9999999999999X.LOG", event);
    DWORD count, first;
    CHECK(reader.poll(cfg, count, first) != 0);
    write(name, event);
    CHECK(!reader.poll(cfg, count, first) && count == (cfg.readExisting ? 1u : 0u));
    write(name, cfg.timestamped ? "\xF1 Set event 'Feeder " : "abc Screen un");
    CHECK(!reader.poll(cfg, count, first) && !count);
    write(name, cfg.timestamped ? "Loaded (1011)'\n" : "loaded\n");
    write(name, event);
    CHECK(!reader.poll(cfg, count, first) && count == 2);
    CHECK(recordMatches(count, first));
    CHECK(!reader.poll(cfg, count, first) && !count);
    CHECK(MoveFileW(name, L"paused"));
    CHECK(reader.poll(cfg, count, first) != 0);
    write(L"paused", event);
    CHECK(MoveFileW(L"paused", name));
    CHECK(!reader.poll(cfg, count, first) && count == 1);
    CHECK(!recordMatches(count, first));
    const wchar_t *invalid[] = {L"1234567a", L"123456789", L"1234567"};
    for (const wchar_t *bad : invalid) {
        CHECK(SetDlgItemTextW(dialog, 104, bad));
        SendMessageW(dialog, WM_COMMAND, IDOK, 0);
        CHECK(GetDlgItemTextW(dialog, 105, title, 64) && !lstrcmpW(title, L"Enter exactly eight digits."));
    }
    CHECK(SetDlgItemTextW(dialog, 104, L"00123456"));
    SendMessageW(dialog, WM_COMMAND, IDOK, 0);
    CHECK(GetDlgItemTextW(dialog, 104, title, 64) && !lstrcmpW(title, L"00123456"));
    CHECK(CreateDirectoryW(L"records", nullptr));
    SendMessageW(dialog, WM_COMMAND, IDOK, 0);
    CHECK(!GetDlgItemTextW(dialog, 104, title, 64));
    CHECK(DestroyWindow(dialog));
    write(name, event, true);
    CHECK(!reader.poll(cfg, count, first) && count == 1);
    CHECK(MoveFileW(name, L"old"));
    if (cfg.timestamped)
        name = L"SpecialMaterialManagerAUTOLOG_20261223000002.LOG";
    write(name, event);
    CHECK(!reader.poll(cfg, count, first) && count == 1);
    CHECK(!reader.poll(cfg, count, first) && !count);
    ExitProcess(0);
}
