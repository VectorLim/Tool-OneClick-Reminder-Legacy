#include "reminder.h"

bool join(wchar_t *path, const wchar_t *directory, const wchar_t *name) {
    int n = lstrlenW(directory);
    if (!n || n + 2 + lstrlenW(name) > MAX_PATH)
        return false;
    lstrcpyW(path, directory);
    if (directory[n - 1] != L'\\')
        lstrcatW(path, L"\\");
    lstrcatW(path, name);
    return true;
}

// Only the two manual machine profiles are supported. Reject unknown settings
// rather than running a different workflow than the operator configured.
struct Parser {
    const wchar_t *p;
    Profile &cfg;

    void space() {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
            ++p;
    }

    bool take(wchar_t c) {
        space();
        if (*p != c)
            return false;
        ++p;
        return true;
    }

    template<int N> bool text(wchar_t (&out)[N]) {
        if (!take('"'))
            return false;
        int i = 0;
        bool nonblank = false;
        while (*p != '"') {
            if (*p < 32 || i >= N - 1)
                return false;
            wchar_t c = *p++;
            if (c == '\\') {
                c = *p++;
                if (c == 'u') {
                    unsigned code = 0;
                    for (int k = 0; k < 4; ++k) {
                        wchar_t digit = *p++;
                        if (digit >= 'A' && digit <= 'F')
                            digit += 32;
                        if (digit >= '0' && digit <= '9')
                            code = code * 16 + digit - '0';
                        else if (digit >= 'a' && digit <= 'f')
                            code = code * 16 + digit - 'a' + 10;
                        else
                            return false;
                    }
                    if (code < 32 || (code >= 0xd800 && code <= 0xdfff))
                        return false;
                    c = (wchar_t)code;
                } else if (c != '\\' && c != '/' && c != '"')
                    return false;
            }
            nonblank |= c != ' ';
            out[i++] = c;
        }
        out[i] = 0;
        ++p;
        return nonblank;
    }

    bool boolean(bool &value) {
        space();
        value = *p == 't';
        const wchar_t *word = value ? L"true" : L"false";
        while (*word)
            if (*p++ != *word++)
                return false;
        return true;
    }

    bool number(int &value, int low, int high) {
        space();
        if (*p == '0')
            return false;
        value = 0;
        while (*p >= '0' && *p <= '9') {
            value = value * 10 + *p++ - '0';
            if (value > high)
                return false;
        }
        return value >= low;
    }

    bool object(bool log) {
        if (!take('{'))
            return false;
        static const wchar_t *const root[] = {L"title", L"instruction", L"requireWwid",
            L"logFile", L"fontSize", L"wwidInstruction", nullptr};
        static const wchar_t *const source[] = {L"directory", L"filePattern", L"contains",
            L"encoding", L"fileRegex", L"pollIntervalMs", L"readExisting", L"selectLatestBy", nullptr};
        auto keys = log ? source : root;
        unsigned seen = 0;
        do {
            wchar_t key[32], value[96];
            if (!text(key) || !take(':'))
                return false;
            int i = 0;
            while (keys[i] && lstrcmpW(key, keys[i]))
                ++i;
            if (!keys[i] || (seen & (1u << i)))
                return false;
            seen |= 1u << i;
            bool ok = false, required;
            switch (log ? i + 6 : i) {
            case 0: ok = text(cfg.title); break;
            case 1: ok = text(cfg.instruction); break;
            case 2: ok = boolean(required) && required; break;
            case 3: ok = object(true); break;
            case 4: ok = number(cfg.fontSize, 8, 24); break;
            case 5: ok = text(cfg.prompt); break;
            case 6: ok = text(cfg.directory); break;
            case 7: ok = text(cfg.pattern); break;
            case 8: ok = text(cfg.contains); break;
            case 9: ok = text(value) && !lstrcmpiW(value, L"iso-8859-1"); break;
            case 10:
                ok = text(value) && !lstrcmpW(value, L"^SpecialMaterialManagerAUTOLOG_\\d{14}\\.LOG$");
                cfg.timestamped = ok;
                break;
            case 11: ok = number(cfg.interval, 100, 60000); break;
            case 12: ok = boolean(cfg.readExisting); break;
            case 13:
                if (text(value)) {
                    cfg.lastWrite = !lstrcmpiW(value, L"lastWrite");
                    ok = cfg.lastWrite || !lstrcmpiW(value, L"name");
                }
                break;
            }
            if (!ok)
                return false;
        } while (take(','));
        return (seen & 15) == 15 && take('}');
    }
};

const wchar_t *loadProfile(const wchar_t *base, Profile &cfg) {
    wchar_t path[MAX_PATH];
    WIN32_FIND_DATAW file;
    if (!join(path, base, L"*.json"))
        return L"Profile path too long.";
    HANDLE search = FindFirstFileW(path, &file);
    if (search == INVALID_HANDLE_VALUE)
        return L"Cannot find a machine JSON beside the EXE.";
    bool valid = join(path, base, file.cFileName) && !FindNextFileW(search, &file)
                 && GetLastError() == ERROR_NO_MORE_FILES;
    FindClose(search);
    if (!valid)
        return L"Keep exactly one machine JSON beside the EXE.";
    HANDLE handle = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return L"Cannot open machine JSON.";
    static char bytes[16384];
    static wchar_t json[16385];
    DWORD n;
    valid = ReadFile(handle, bytes, sizeof(bytes), &n, nullptr) && n && n < sizeof(bytes);
    CloseHandle(handle);
    if (!valid)
        return L"Cannot read JSON (must be under 16 KiB).";
    int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes, n, json, 16384);
    json[size] = 0;
    if (!size || lstrlenW(json) != size)
        return L"Expected UTF-8 JSON.";
    cfg.fontSize = 19;
    cfg.interval = 500;
    cfg.readExisting = cfg.lastWrite = cfg.timestamped = false;
    lstrcpyW(cfg.prompt, L"Please resolve and enter your 8-digit WWID before continuing.");
    Parser parser{json + (json[0] == 0xfeff), cfg};
    if (!parser.object(false))
        return L"Invalid or unsupported profile. Use the supplied feeder or printer JSON.";
    parser.space();
    if (*parser.p || lstrcmpiW(cfg.pattern, cfg.timestamped ?
        L"SpecialMaterialManagerAUTOLOG_*.LOG" : L"EVENT.DAT"))
        return L"Unexpected content or unsupported filename pattern and filter.";
    for (auto s = cfg.title; *s; ++s)
        if (*s == '"' || *s == '\\')
            return L"Title cannot contain quotes or backslashes.";
    for (auto s = cfg.contains; *s; ++s)
        if (*s > 127)
            return L"Use ASCII event text for the legacy log reader.";
    return nullptr;
}
