#pragma once
#define WIN32_LEAN_AND_MEAN
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0501
#define UNICODE
#include <windows.h>

struct Profile {
    wchar_t title[64], instruction[160], prompt[128];
    wchar_t directory[MAX_PATH], pattern[96], contains[128];
    int fontSize, interval;
    bool timestamped, readExisting, lastWrite;
};

bool join(wchar_t *path, const wchar_t *directory, const wchar_t *name);
const wchar_t *loadProfile(const wchar_t *base, Profile &profile);

struct Reader {
    wchar_t current[MAX_PATH];
    BY_HANDLE_FILE_INFORMATION info;
    LARGE_INTEGER offset;
    char partial[65537];
    DWORD length, number;
    DWORD poll(const Profile &profile, DWORD &matches, DWORD &first);
};

struct Incident {
    wchar_t key[40];
    DWORD count, first, started;
    bool logged;
    bool receive(DWORD matches, DWORD line);
    bool show(const wchar_t *directory, const Profile &profile);
    bool finish(const wchar_t *directory, const Profile &profile, const wchar_t *id);
};

bool validId(const wchar_t *value);
bool audit(const wchar_t *directory, const wchar_t *message, bool warning = false);
HWND createReminder(const Profile &profile, const wchar_t *directory);
bool recordMatches(DWORD matches, DWORD first);
bool recordPoll(DWORD error);
DWORD monitorHealth(HWND target);
