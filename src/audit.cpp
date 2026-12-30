#include "reminder.h"
#include <objbase.h>

bool validId(const wchar_t *value) {
    if (lstrlenW(value) != 8)
        return false;
    for (int i = 0; i < 8; ++i)
        if (value[i] < '0' || value[i] > '9')
            return false;
    return true;
}

bool audit(const wchar_t *directory, const wchar_t *message, bool warning) {
    SYSTEMTIME now;
    GetLocalTime(&now);
    wchar_t name[64], path[MAX_PATH];
    wsprintfW(name, L"oneclick-reminder-%04u-%02u-%02u.log", now.wYear, now.wMonth, now.wDay);
    if (!join(path, directory, name))
        return false;
    // Audit records are serialized on the dialog thread.
    static wchar_t line[1024];
    static char bytes[4096];
    if (lstrlenW(message) > 900)
        return false;
    TIME_ZONE_INFORMATION zone;
    DWORD kind = GetTimeZoneInformation(&zone);
    if (kind == TIME_ZONE_ID_INVALID)
        return false;
    LONG minutes = -zone.Bias - (kind == TIME_ZONE_ID_DAYLIGHT ? zone.DaylightBias :
                                kind == TIME_ZONE_ID_STANDARD ? zone.StandardBias : 0);
    wchar_t sign = minutes < 0 ? '-' : '+';
    if (minutes < 0)
        minutes = -minutes;
    int count = wsprintfW(line, L"[%04u-%02u-%02u %02u:%02u:%02u.%03u %c%02u:%02u] [%s] [OneClickReminder] %s\r\n",
        now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond,
        now.wMilliseconds, sign, minutes / 60, minutes % 60, warning ? L"WARN" : L"INFO", message);
    int size = WideCharToMultiByte(CP_UTF8, 0, line, count, bytes, sizeof(bytes), nullptr, nullptr);
    if (!size)
        return false;
    HANDLE file = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    DWORD written;
    bool ok = WriteFile(file, bytes, size, &written, nullptr) && written == (DWORD)size &&
              FlushFileBuffers(file);
    return CloseHandle(file) && ok;
}

bool Incident::receive(DWORD matches, DWORD line) {
    if (!count) {
        GUID guid;
        if (FAILED(CoCreateGuid(&guid)) || StringFromGUID2(guid, key, 40) != 39)
            return false;
        key[37] = 0; // Skip the surrounding braces when writing the incident ID.
        first = line;
        started = GetTickCount();
        logged = false;
    }
    count += matches;
    return true;
}

bool Incident::show(const wchar_t *directory, const Profile &cfg) {
    if (!logged) {
        wchar_t message[256];
        wsprintfW(message, L"POPUP | Error=\"%s\" | Incident=%s | State=ON", cfg.title, key + 1);
        logged = audit(directory, message);
    }
    return logged;
}

bool Incident::finish(const wchar_t *directory, const Profile &cfg, const wchar_t *id) {
    if (!count || !validId(id) || !show(directory, cfg))
        return false;
    bool debug = !lstrcmpW(id, L"19570831");
    DWORD elapsed = GetTickCount() - started;
    DWORD sec = elapsed / 1000;
    wchar_t message[640];
    wsprintfW(message, L"%s | WWID=%s | Duration=%02u:%02u:%02u (%u.%us) | Error=\"%s\" | Incident=%s"
        L" | Details={\"Provider\":\"Logfile\",\"RecordId\":%u,\"Occurrences\":%u,"
        L"\"Tasks\":{\"1\":\"manual\"},\"Chain\":\"%s\",\"Step\":\"start\"} | State=OFF",
        debug ? L"DISMISSED" : L"RESOLVED", debug ? L"DEBUG" : id,
        sec / 3600, sec / 60 % 60, sec % 60, sec, elapsed / 100 % 10, cfg.title,
        key + 1, first, count, key + 1);
    if (!audit(directory, message, debug))
        return false;
    count = 0;
    return true;
}
