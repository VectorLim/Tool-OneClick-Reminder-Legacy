#include "reminder.h"

static bool timestamped(const wchar_t *name) {
    constexpr int prefix = sizeof("SpecialMaterialManagerAUTOLOG_") - 1;
    if (lstrlenW(name) != prefix + 18 || lstrcmpiW(name + prefix + 14, L".LOG"))
        return false;
    for (int i = prefix; i < prefix + 14; ++i)
        if (name[i] < '0' || name[i] > '9')
            return false;
    return true;
}

static DWORD latest(const Profile &cfg, wchar_t *path) {
    if (!join(path, cfg.directory, cfg.pattern))
        return ERROR_FILENAME_EXCED_RANGE;
    if (!cfg.timestamped)
        return ERROR_SUCCESS;
    WIN32_FIND_DATAW data;
    HANDLE search = FindFirstFileW(path, &data);
    if (search == INVALID_HANDLE_VALUE)
        return GetLastError();
    wchar_t best[96];
    best[0] = 0;
    FILETIME last{};
    do {
        if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !timestamped(data.cFileName))
            continue;
        LONG cmp = cfg.lastWrite ? CompareFileTime(&data.ftLastWriteTime, &last) : 0;
        if (!best[0] || cmp > 0 || (!cmp && lstrcmpiW(data.cFileName, best) > 0)) {
            lstrcpyW(best, data.cFileName);
            last = data.ftLastWriteTime;
        }
    } while (FindNextFileW(search, &data));
    DWORD error = GetLastError();
    FindClose(search);
    if (error != ERROR_NO_MORE_FILES)
        return error;
    if (!best[0])
        return ERROR_FILE_NOT_FOUND;
    return join(path, cfg.directory, best) ? ERROR_SUCCESS : ERROR_FILENAME_EXCED_RANGE;
}

static int lower(int c) {
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

static bool contains(const char *line, DWORD length, const wchar_t *needle) {
    for (DWORD i = 0; i < length; ++i) {
        DWORD j = 0;
        while (needle[j] && i + j < length && lower(line[i + j]) == lower(needle[j]))
            ++j;
        if (!needle[j])
            return true;
    }
    return false;
}

DWORD Reader::poll(const Profile &cfg, DWORD &matches, DWORD &first) {
    matches = first = 0;
    wchar_t path[MAX_PATH];
    DWORD error = latest(cfg, path);
    if (error)
        return error;
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return GetLastError();
    BY_HANDLE_FILE_INFORMATION next;
    if (!GetFileInformationByHandle(file, &next)) {
        error = GetLastError();
        CloseHandle(file);
        return error;
    }
    LARGE_INTEGER size;
    size.LowPart = next.nFileSizeLow;
    size.HighPart = next.nFileSizeHigh;
    if (lstrcmpiW(path, current) || size.QuadPart < offset.QuadPart ||
        info.dwVolumeSerialNumber != next.dwVolumeSerialNumber ||
        info.nFileIndexLow != next.nFileIndexLow || info.nFileIndexHigh != next.nFileIndexHigh ||
        CompareFileTime(&info.ftCreationTime, &next.ftCreationTime)) {
        offset.QuadPart = !current[0] && !cfg.readExisting ? size.QuadPart : 0;
        lstrcpyW(current, path);
        info = next;
        length = number = 0;
    }
    if (!SetFilePointerEx(file, offset, nullptr, FILE_BEGIN))
        error = GetLastError();
    static char block[4096];
    for (int chunk = 0; !error && chunk < 256; ++chunk) {
        DWORD n;
        if (!ReadFile(file, block, sizeof(block), &n, nullptr)) {
            error = GetLastError();
            break;
        }
        if (!n)
            break;
        for (DWORD i = 0; i < n; ++i) {
            if (block[i] == '\n') {
                ++number;
                if (contains(partial, length, cfg.contains)) {
                    if (!matches)
                        first = number;
                    ++matches;
                }
                length = 0;
            } else if (length < 65536) {
                partial[length++] = block[i];
            } else {
                error = ERROR_BUFFER_OVERFLOW;
                break;
            }
            ++offset.QuadPart;
        }
    }
    CloseHandle(file);
    return error;
}
