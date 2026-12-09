/* The servers themselves: their folders and settings, starting and stopping their two programs (the MariaDB
   database and the GDLEnhanced game server), the watchdog, the game log, and the slow work done on worker threads
   (making a server, saves, accounts, the firewall, the router and the public address). */
#include "tool.h"
#include <objbase.h>
#include <oleauto.h>
#include <natupnp.h>
#include <tlhelp32.h>
#include <iphlpapi.h>
#include <ws2tcpip.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <shlobj.h>
#include <stdarg.h>

Host g;

static const CLSID clsid_upnp_nat = { 0xAE1E00AA, 0x3FD5, 0x403C, { 0x8A, 0x27, 0x2B, 0xBD, 0xC3, 0x0C, 0xD0, 0xE1 } };
static const IID iid_upnp_nat = { 0xB171C812, 0xCC76, 0x485A, { 0x94, 0xD8, 0xB6, 0xB3, 0xA2, 0x79, 0x4E, 0x99 } };

#define WORLD_DB L"ac1999_world_release"
#define SHARD_DB L"ac1999_shard_release"
#define GAME_USER "ac1host"

/* Ports other AC1Mod worlds on this PC use: the LAN world, the online world and the test world. */
static const int reserved_game[] = { 9110, 9160, 19110, 19180 };
static const int reserved_db[] = { 33910, 33911, 33920, 33923 };

static ULONGLONG now_ms(void) { return GetTickCount64(); }
static BOOL alive(HANDLE h) { return h != NULL && WaitForSingleObject(h, 0) == WAIT_TIMEOUT; }
static void drop(HANDLE *h)
{
    if (*h) {
        CloseHandle(*h);
        *h = NULL;
    }
}

static BOOL pj(wchar_t *out, const wchar_t *a, const wchar_t *b)
{
    return SUCCEEDED(StringCchPrintfW(out, PATH_CAP, L"%ls\\%ls", a, b));
}

void server_path(const Server *s, const wchar_t *leaf, wchar_t *out)
{
    pj(out, s->folder, leaf);
}

static BOOL is_dir(const wchar_t *path)
{
    DWORD a = GetFileAttributesW(path);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

static BOOL write_bytes(const wchar_t *path, const void *data, DWORD size)
{
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return FALSE;
    DWORD wrote = 0;
    BOOL ok = WriteFile(f, data, size, &wrote, NULL) && wrote == size;
    CloseHandle(f);
    return ok;
}

/* Settings files are UTF-16, so names in any language survive: Windows writes them so once the file has a BOM. */
static void unicode_ini(const wchar_t *path)
{
    static const BYTE bom[2] = { 0xFF, 0xFE };
    if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES)
        write_bytes(path, bom, sizeof(bom));
}

static void ini_int(const wchar_t *ini, const wchar_t *section, const wchar_t *key, int value)
{
    wchar_t text[24];
    StringCchPrintfW(text, ARRAYSIZE(text), L"%d", value);
    WritePrivateProfileStringW(section, key, text, ini);
}

static BOOL random_hex(char *out, size_t chars)
{
    BYTE raw[32];
    size_t n = chars / 2;
    if (n > sizeof(raw) || !BCRYPT_SUCCESS(BCryptGenRandom(NULL, raw, (ULONG)n, BCRYPT_USE_SYSTEM_PREFERRED_RNG)))
        return FALSE;
    static const char hex[] = "0123456789abcdef";
    for (size_t i = 0; i < n; ++i) {
        out[2 * i] = hex[raw[i] >> 4];
        out[2 * i + 1] = hex[raw[i] & 15];
    }
    out[2 * n] = '\0';
    return TRUE;
}

/* The game reads plain text: anything that is not printable ASCII becomes '?'. */
static void ascii_line(const wchar_t *in, char *out, size_t cap)
{
    size_t n = 0;
    for (; *in && n + 1 < cap; ++in)
        out[n++] = (*in >= 0x20 && *in < 0x7F) ? (char)*in : '?';
    out[n] = '\0';
}

/* ---------------------------------------------------------------- activity log */

void activity(const Server *s, const wchar_t *format, ...)
{
    wchar_t text[700], line[800];
    va_list args;
    va_start(args, format);
    StringCchVPrintfW(text, ARRAYSIZE(text), format, args);
    va_end(args);
    SYSTEMTIME t;
    GetLocalTime(&t);
    StringCchPrintfW(line, ARRAYSIZE(line), L"%04u-%02u-%02u %02u:%02u  %ls%ls%ls%ls", t.wYear, t.wMonth, t.wDay,
                     t.wHour, t.wMinute, s ? L"[" : L"", s ? s->name : L"", s ? L"]  " : L"", text);
    char utf8[2600];
    int n = WideCharToMultiByte(CP_UTF8, 0, line, -1, utf8, (int)sizeof(utf8) - 2, NULL, NULL);
    if (n > 0) {
        utf8[n - 1] = '\r';
        utf8[n] = '\n';
        EnterCriticalSection(&g.lock);
        HANDLE f = CreateFileW(g.activity_file, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                               OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (f != INVALID_HANDLE_VALUE) {
            DWORD wrote;
            WriteFile(f, utf8, (DWORD)n + 1, &wrote, NULL);
            CloseHandle(f);
        }
        LeaveCriticalSection(&g.lock);
    }
    if (g.window) {
        wchar_t *copy = _wcsdup(line);
        if (copy && !PostMessageW(g.window, WM_APP_ACTIVITY, 0, (LPARAM)copy))
            free(copy);
    }
}

static void post_note(Server *s, const wchar_t *format, ...)
{
    wchar_t text[NOTE_CAP];
    va_list args;
    va_start(args, format);
    StringCchVPrintfW(text, ARRAYSIZE(text), format, args);
    va_end(args);
    wchar_t *copy = _wcsdup(text);
    if (copy && !PostMessageW(g.window, WM_APP_NOTE, (WPARAM)s, (LPARAM)copy))
        free(copy);
}

static void set_note(Server *s, const wchar_t *format, ...)
{
    va_list args;
    va_start(args, format);
    StringCchVPrintfW(s->note, ARRAYSIZE(s->note), format, args);
    va_end(args);
    ui_changed(s);
}

/* "2026-12-08 14:52:09,759 | INFO | default | text" becomes "14:52:09  text" (the level is kept when it is not INFO). */
void format_log_line(const char *line, wchar_t *out, size_t cap)
{
    const char *text = line, *level = NULL;
    size_t level_len = 0;
    char clock[9] = "";
    if (strlen(line) > 26 && line[4] == '-' && line[10] == ' ' && line[13] == ':') {
        memcpy(clock, line + 11, 8);
        clock[8] = '\0';
        const char *bar = strstr(line, " | ");
        if (bar) {
            level = bar + 3;
            const char *next = strstr(level, " | ");
            if (next) {
                level_len = (size_t)(next - level);
                const char *third = strstr(next + 3, " | ");
                text = third ? third + 3 : next + 3;
            }
        }
    }
    wchar_t body[1200];
    int n = MultiByteToWideChar(CP_UTF8, 0, text, -1, body, ARRAYSIZE(body) - 1);
    body[n > 0 ? n - 1 : 0] = L'\0';
    wchar_t lvl[16] = L"";
    if (level && level_len && level_len < 15 && strncmp(level, "INFO", 4)) {
        for (size_t i = 0; i < level_len; ++i)
            lvl[i] = (wchar_t)level[i];
        lvl[level_len] = L'\0';
    }
    if (*clock)
        StringCchPrintfW(out, cap, L"%hs  %ls%ls%ls", clock, lvl, *lvl ? L"  " : L"", body);
    else
        StringCchCopyW(out, cap, body);
}

/* The end of a text file, as display text with CRLF line ends. */
void read_tail(const wchar_t *file, DWORD max_bytes, BOOL game_log, wchar_t **text)
{
    *text = NULL;
    HANDLE f = CreateFileW(file, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return;
    LARGE_INTEGER size;
    GetFileSizeEx(f, &size);
    LONGLONG start = size.QuadPart > max_bytes ? size.QuadPart - max_bytes : 0;
    LARGE_INTEGER at = { .QuadPart = start };
    SetFilePointerEx(f, at, NULL, FILE_BEGIN);
    DWORD want = (DWORD)(size.QuadPart - start), got = 0;
    char *raw = malloc((size_t)want + 1);
    if (!raw || !ReadFile(f, raw, want, &got, NULL)) {
        free(raw);
        CloseHandle(f);
        return;
    }
    CloseHandle(f);
    raw[got] = '\0';
    char *begin = raw;
    if (start) {  /* skip the partial first line */
        char *nl = strchr(begin, '\n');
        begin = nl ? nl + 1 : begin;
    }
    size_t cap = (size_t)got * 2 + 64;
    wchar_t *out = malloc(cap * sizeof(wchar_t));
    if (!out) {
        free(raw);
        return;
    }
    size_t used = 0;
    out[0] = L'\0';
    for (char *line = begin; *line;) {
        char *end = strchr(line, '\n');
        if (end)
            *end = '\0';
        size_t len = strlen(line);
        if (len && line[len - 1] == '\r')
            line[len - 1] = '\0';
        wchar_t formatted[1400];
        if (game_log)
            format_log_line(line, formatted, ARRAYSIZE(formatted));
        else {
            int n = MultiByteToWideChar(CP_UTF8, 0, line, -1, formatted, ARRAYSIZE(formatted) - 1);
            formatted[n > 0 ? n - 1 : 0] = L'\0';
        }
        size_t flen = wcslen(formatted);
        if (*line && used + flen + 3 < cap) {
            memcpy(out + used, formatted, flen * sizeof(wchar_t));
            used += flen;
            out[used++] = L'\r';
            out[used++] = L'\n';
            out[used] = L'\0';
        }
        if (!end)
            break;
        line = end + 1;
    }
    free(raw);
    *text = out;
}

/* ---------------------------------------------------------------- start-up and settings */

static void find_package(void)
{
    wchar_t candidates[3][PATH_CAP], test[PATH_CAP];
    int n = 0;
    DWORD got = GetEnvironmentVariableW(L"AC1TOOL_PACKAGE", candidates[n], PATH_CAP);
    if (got && got < PATH_CAP)
        ++n;
    pj(candidates[n++], g.exe_dir, L"server-package");
    pj(candidates[n++], g.exe_dir, L"local-server");
    StringCchCopyW(g.package, PATH_CAP, candidates[n - 1]);
    for (int i = 0; i < n; ++i) {
        pj(test, candidates[i], L"Server\\Bin\\GDLEnhanced.exe");
        if (file_exists(test)) {
            StringCchCopyW(g.package, PATH_CAP, candidates[i]);
            break;
        }
    }
    pj(g.bin, g.package, L"mariadb\\bin");
    pj(g.seed, g.package, L"world-content.sql");
    static const wchar_t *const needed[] = { L"Server\\Bin\\GDLEnhanced.exe", L"Server\\Bin\\libmariadb.dll",
        L"Server\\Database\\AC1999-Shard\\1-Base\\ShardBase.sql", L"mariadb\\bin\\mariadbd.exe",
        L"mariadb\\bin\\mariadb.exe", L"mariadb\\bin\\mariadb-admin.exe", L"mariadb\\bin\\mariadb-dump.exe",
        L"mariadb\\bin\\mariadb-install-db.exe" };
    g.package_ok = TRUE;
    for (size_t i = 0; i < ARRAYSIZE(needed); ++i) {
        pj(test, g.package, needed[i]);
        if (!file_exists(test)) {
            g.package_ok = FALSE;
            StringCchPrintfW(g.package_problem, NOTE_CAP,
                             L"The server program is missing (%ls). Keep AC1ModServerTool.exe in the AC1Mod folder, "
                             L"beside its local-server folder.", needed[i]);
            break;
        }
    }
}

/* The October 1999 game's own portal.dat and cell.dat: the server needs them and they are not ours to hand out, so
   they come from the host's own copy of the game. These sizes are those of the release the server is built for. */
static BOOL game_files_in(const wchar_t *folder)
{
    static const struct { const wchar_t *name; LONGLONG size; } files[] = {
        { L"portal.dat", 99614720 }, { L"cell.dat", 45088768 } };
    for (size_t i = 0; i < ARRAYSIZE(files); ++i) {
        wchar_t path[PATH_CAP];
        WIN32_FILE_ATTRIBUTE_DATA info;
        if (!pj(path, folder, files[i].name) || !GetFileAttributesExW(path, GetFileExInfoStandard, &info) ||
            (((LONGLONG)info.nFileSizeHigh << 32) | info.nFileSizeLow) != files[i].size)
            return FALSE;
    }
    return TRUE;
}

BOOL set_game_folder(const wchar_t *folder)
{
    if (!game_files_in(folder))
        return FALSE;
    StringCchCopyW(g.game_dir, PATH_CAP, folder);
    g.game_ok = TRUE;
    WritePrivateProfileStringW(L"Host", L"GameFolder", folder, g.settings);
    return TRUE;
}

static void find_game_files(void)
{
    wchar_t candidates[8][PATH_CAP], ini[PATH_CAP], client[PATH_CAP];
    int n = 0;
    pj(candidates[n], g.package, L"Server\\Bin\\ServerModes\\Release\\Data");
    if (game_files_in(candidates[n])) {
        StringCchCopyW(g.game_dir, PATH_CAP, candidates[n]);
        g.game_ok = g.game_in_package = TRUE;
        return;
    }
    GetPrivateProfileStringW(L"Host", L"GameFolder", L"", candidates[n], PATH_CAP, g.settings);
    n += *candidates[n] != L'\0';
    pj(ini, g.exe_dir, L"AC1Mod.ini");  /* AC1Mod's own setting, when this tool sits beside it */
    GetPrivateProfileStringW(L"AC1Mod", L"Client", L"", client, PATH_CAP, ini);
    wchar_t *slash = wcsrchr(client, L'\\');
    if (slash) {
        *slash = L'\0';
        StringCchCopyW(candidates[n++], PATH_CAP, client);
    }
    pj(candidates[n++], g.exe_dir, L"compat-client");
    StringCchCopyW(candidates[n++], PATH_CAP, L"C:\\Asheron's Call 1");
    StringCchCopyW(candidates[n++], PATH_CAP, L"C:\\Asheron's Call");
    ExpandEnvironmentStringsW(L"%ProgramFiles(x86)%\\Microsoft Games\\Asheron's Call", candidates[n++], PATH_CAP);
    ExpandEnvironmentStringsW(L"%ProgramFiles%\\Microsoft Games\\Asheron's Call", candidates[n++], PATH_CAP);
    for (int i = 0; i < n; ++i)
        if (game_files_in(candidates[i])) {
            StringCchCopyW(g.game_dir, PATH_CAP, candidates[i]);
            g.game_ok = TRUE;
            return;
        }
}

BOOL host_init(const wchar_t *home_override)
{
    InitializeCriticalSection(&g.lock);
    DWORD n = GetModuleFileNameW(NULL, g.exe_dir, PATH_CAP);
    if (!n || n >= PATH_CAP)
        return FALSE;
    wchar_t *slash = wcsrchr(g.exe_dir, L'\\');
    if (slash)
        *slash = L'\0';
    wchar_t env[PATH_CAP];
    DWORD got = GetEnvironmentVariableW(L"AC1TOOL_HOME", env, PATH_CAP);
    if (home_override && *home_override)
        StringCchCopyW(g.home, PATH_CAP, home_override);
    else if (got && got < PATH_CAP)
        StringCchCopyW(g.home, PATH_CAP, env);
    else {
        PWSTR local = NULL;
        if (FAILED(SHGetKnownFolderPath(&FOLDERID_LocalAppData, 0, NULL, &local)))
            return FALSE;
        pj(g.home, local, L"AC1ModServerTool");
        CoTaskMemFree(local);
    }
    if (SHCreateDirectoryExW(NULL, g.home, NULL) != ERROR_SUCCESS && !is_dir(g.home))
        return FALSE;
    pj(g.servers_dir, g.home, L"servers");
    CreateDirectoryW(g.servers_dir, NULL);
    pj(g.settings, g.home, L"host.ini");
    pj(g.activity_file, g.home, L"activity.log");
    unicode_ini(g.settings);

    /* the activity log keeps its last megabyte */
    WIN32_FILE_ATTRIBUTE_DATA info;
    if (GetFileAttributesExW(g.activity_file, GetFileExInfoStandard, &info) && info.nFileSizeLow > 2u << 20) {
        wchar_t *tail = NULL;
        read_tail(g.activity_file, 1u << 20, FALSE, &tail);
        if (tail) {
            int bytes = WideCharToMultiByte(CP_UTF8, 0, tail, -1, NULL, 0, NULL, NULL);
            char *utf8 = bytes > 0 ? malloc((size_t)bytes) : NULL;
            if (utf8 && WideCharToMultiByte(CP_UTF8, 0, tail, -1, utf8, bytes, NULL, NULL))
                write_bytes(g.activity_file, utf8, (DWORD)strlen(utf8));
            free(utf8);
            free(tail);
        }
    }
    find_package();
    find_game_files();
    g.keep_awake = GetPrivateProfileIntW(L"Host", L"KeepAwake", 1, g.settings) != 0;
    g.close_to_tray = GetPrivateProfileIntW(L"Host", L"CloseToTray", 1, g.settings) != 0;
    g.daily_backup = GetPrivateProfileIntW(L"Host", L"DailySave", 1, g.settings) != 0;
    g.daily_restart = GetPrivateProfileIntW(L"Host", L"DailyRestart", 0, g.settings) != 0;
    g.backup_hour = (int)GetPrivateProfileIntW(L"Host", L"SaveHour", 4, g.settings) % 24;
    g.keep_saves = (int)GetPrivateProfileIntW(L"Host", L"KeepSaves", 7, g.settings);
    if (g.keep_saves < 1 || g.keep_saves > 365)
        g.keep_saves = 7;
    g.start_with_windows = run_at_signin();
    primary_lan_ip(g.lan_ip, ARRAYSIZE(g.lan_ip));
    return TRUE;
}

void save_settings(void)
{
    ini_int(g.settings, L"Host", L"KeepAwake", g.keep_awake);
    ini_int(g.settings, L"Host", L"CloseToTray", g.close_to_tray);
    ini_int(g.settings, L"Host", L"DailySave", g.daily_backup);
    ini_int(g.settings, L"Host", L"DailyRestart", g.daily_restart);
    ini_int(g.settings, L"Host", L"SaveHour", g.backup_hour);
    ini_int(g.settings, L"Host", L"KeepSaves", g.keep_saves);
}

static const wchar_t run_key[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";

BOOL run_at_signin(void)
{
    wchar_t value[PATH_CAP + 32];
    DWORD size = sizeof(value);
    return RegGetValueW(HKEY_CURRENT_USER, run_key, L"AC1ModServerTool", RRF_RT_REG_SZ, NULL, value, &size) ==
           ERROR_SUCCESS;
}

BOOL set_run_at_signin(BOOL on)
{
    if (!on) {
        LSTATUS status = RegDeleteKeyValueW(HKEY_CURRENT_USER, run_key, L"AC1ModServerTool");
        return status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND;
    }
    wchar_t exe[PATH_CAP], command[PATH_CAP + 32];
    DWORD n = GetModuleFileNameW(NULL, exe, PATH_CAP);
    if (!n || n >= PATH_CAP || FAILED(StringCchPrintfW(command, ARRAYSIZE(command), L"\"%ls\" --away", exe)))
        return FALSE;
    return RegSetKeyValueW(HKEY_CURRENT_USER, run_key, L"AC1ModServerTool", REG_SZ, command,
                           (DWORD)((wcslen(command) + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
}

static int compare_servers(const void *a, const void *b)
{
    return _wcsicmp((*(Server *const *)a)->name, (*(Server *const *)b)->name);
}

static void sort_servers(void)
{
    qsort(g.servers, (size_t)g.count, sizeof(g.servers[0]), compare_servers);
}

static Server *read_server(const wchar_t *folder_name)
{
    Server *s = calloc(1, sizeof(*s));
    if (!s)
        return NULL;
    StringCchCopyW(s->name, NAME_CAP, folder_name);
    pj(s->folder, g.servers_dir, folder_name);
    wchar_t ini[PATH_CAP], secret[SECRET_CAP];
    server_path(s, L"host.ini", ini);
    GetPrivateProfileStringW(L"Server", L"WorldName", folder_name, s->world_name, WORLD_CAP, ini);
    GetPrivateProfileStringW(L"Server", L"Welcome", L"", s->welcome, TEXT_CAP, ini);
    s->game_port = (int)GetPrivateProfileIntW(L"Server", L"GamePort", 9500, ini);
    s->db_port = (int)GetPrivateProfileIntW(L"Server", L"DatabasePort", 33930, ini);
    s->reach = (int)GetPrivateProfileIntW(L"Server", L"Reach", REACH_LAN, ini) % 3;
    s->per_ip = (int)GetPrivateProfileIntW(L"Server", L"PlayersPerAddress", 4, ini);
    s->warn_seconds = (int)GetPrivateProfileIntW(L"Server", L"StopWarning", 15, ini);
    s->auto_accounts = GetPrivateProfileIntW(L"Server", L"AutoAccounts", 1, ini) != 0;
    s->watchdog = GetPrivateProfileIntW(L"Server", L"Watchdog", 1, ini) != 0;
    s->autostart = GetPrivateProfileIntW(L"Server", L"Autostart", 1, ini) != 0;
    s->ready = GetPrivateProfileIntW(L"Server", L"Ready", 0, ini) != 0;
    s->last_daily = GetPrivateProfileIntW(L"Server", L"LastDailySave", 0, ini);
    GetPrivateProfileStringW(L"Secrets", L"GamePassword", L"", secret, SECRET_CAP, ini);
    ascii_line(secret, s->game_password, SECRET_CAP);
    s->state = s->ready ? ST_STOPPED : ST_BROKEN;
    StringCchCopyW(s->note, NOTE_CAP, s->ready ? L"Stopped." : L"Making this server did not finish. Remove it and make it again.");
    return s;
}

void save_server(const Server *s)
{
    wchar_t ini[PATH_CAP], secret[SECRET_CAP];
    server_path(s, L"host.ini", ini);
    unicode_ini(ini);
    WritePrivateProfileStringW(L"Server", L"WorldName", s->world_name, ini);
    WritePrivateProfileStringW(L"Server", L"Welcome", s->welcome, ini);
    ini_int(ini, L"Server", L"GamePort", s->game_port);
    ini_int(ini, L"Server", L"DatabasePort", s->db_port);
    ini_int(ini, L"Server", L"Reach", s->reach);
    ini_int(ini, L"Server", L"PlayersPerAddress", s->per_ip);
    ini_int(ini, L"Server", L"StopWarning", s->warn_seconds);
    ini_int(ini, L"Server", L"AutoAccounts", s->auto_accounts);
    ini_int(ini, L"Server", L"Watchdog", s->watchdog);
    ini_int(ini, L"Server", L"Autostart", s->autostart);
    ini_int(ini, L"Server", L"Ready", s->ready);
    ini_int(ini, L"Server", L"LastDailySave", (int)s->last_daily);
    StringCchPrintfW(secret, SECRET_CAP, L"%hs", s->game_password);
    WritePrivateProfileStringW(L"Secrets", L"GamePassword", secret, ini);
}

void load_servers(void)
{
    wchar_t pattern[PATH_CAP], ini[PATH_CAP];
    pj(pattern, g.servers_dir, L"*");
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW(pattern, &f);
    if (h == INVALID_HANDLE_VALUE)
        return;
    do {
        if (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || f.cFileName[0] == L'.' || g.count >= MAX_SERVERS ||
            wcslen(f.cFileName) >= NAME_CAP)
            continue;
        wchar_t folder[PATH_CAP];
        pj(folder, g.servers_dir, f.cFileName);
        pj(ini, folder, L"host.ini");
        if (!file_exists(ini))
            continue;
        Server *s = read_server(f.cFileName);
        if (s)
            g.servers[g.count++] = s;
    } while (FindNextFileW(h, &f));
    FindClose(h);
    sort_servers();
}

/* ---------------------------------------------------------------- names and ports */

BOOL valid_server_name(const wchar_t *name, wchar_t *why, size_t cap)
{
    size_t len = wcslen(name);
    if (!len || len >= NAME_CAP) {
        StringCchPrintfW(why, cap, L"Give the server a name of 1 to %d letters.", NAME_CAP - 1);
        return FALSE;
    }
    if (name[0] == L' ' || name[len - 1] == L' ') {
        StringCchCopyW(why, cap, L"The name cannot start or end with a space.");
        return FALSE;
    }
    for (size_t i = 0; i < len; ++i) {
        wchar_t c = name[i];
        if (!(iswalnum(c) || c == L' ' || c == L'-' || c == L'_')) {
            StringCchCopyW(why, cap, L"Use letters, numbers, spaces, - and _ in the name.");
            return FALSE;
        }
    }
    static const wchar_t *const reserved[] = { L"CON", L"PRN", L"AUX", L"NUL", L"COM1", L"COM2", L"COM3", L"COM4",
        L"COM5", L"COM6", L"COM7", L"COM8", L"COM9", L"LPT1", L"LPT2", L"LPT3", L"LPT4", L"LPT5", L"LPT6", L"LPT7",
        L"LPT8", L"LPT9" };
    for (size_t i = 0; i < ARRAYSIZE(reserved); ++i)
        if (!_wcsicmp(name, reserved[i])) {
            StringCchCopyW(why, cap, L"Windows keeps that name for itself. Choose another.");
            return FALSE;
        }
    wchar_t folder[PATH_CAP];
    pj(folder, g.servers_dir, name);
    for (int i = 0; i < g.count; ++i)
        if (!_wcsicmp(g.servers[i]->name, name)) {
            StringCchCopyW(why, cap, L"You already have a server with that name.");
            return FALSE;
        }
    if (GetFileAttributesW(folder) != INVALID_FILE_ATTRIBUTES) {
        StringCchCopyW(why, cap, L"A folder with that name is already in the servers folder.");
        return FALSE;
    }
    return TRUE;
}

static BOOL udp_used(int port)
{
    BOOL loopback;
    return udp_listener((USHORT)port, 0, &loopback) != 0;
}

/* Is this game port (or the one after it, which the server also opens) used by another of your servers or kept
   for the other AC1Mod worlds? */
BOOL port_taken(int port, const Server *except)
{
    for (size_t i = 0; i < ARRAYSIZE(reserved_game); ++i)
        if (abs(port - reserved_game[i]) <= 1)
            return TRUE;
    for (int i = 0; i < g.count; ++i)
        if (g.servers[i] != except && abs(g.servers[i]->game_port - port) <= 1)
            return TRUE;
    return FALSE;
}

void suggest_ports(int *game, int *db, const Server *except)
{
    *game = 9500;
    for (int port = 9500; port < 9990; port += 10)
        if (!port_taken(port, except) && !udp_used(port) && !udp_used(port + 1)) {
            *game = port;
            break;
        }
    *db = 33930;
    for (int port = 33930; port < 34000; ++port) {
        BOOL taken = local_tcp_listener((USHORT)port) != 0;
        for (size_t i = 0; i < ARRAYSIZE(reserved_db); ++i)
            taken |= port == reserved_db[i];
        for (int i = 0; i < g.count; ++i)
            taken |= g.servers[i] != except && g.servers[i]->db_port == port;
        if (!taken) {
            *db = port;
            break;
        }
    }
}

Server *add_server(const wchar_t *name, const wchar_t *world, int game_port, int reach)
{
    if (g.count >= MAX_SERVERS)
        return NULL;
    Server *s = calloc(1, sizeof(*s));
    if (!s)
        return NULL;
    StringCchCopyW(s->name, NAME_CAP, name);
    pj(s->folder, g.servers_dir, name);
    if (!CreateDirectoryW(s->folder, NULL)) {
        free(s);
        return NULL;
    }
    StringCchCopyW(s->world_name, WORLD_CAP, world);
    StringCchPrintfW(s->welcome, TEXT_CAP, L"Welcome to %ls!", world);
    int unused_game;
    suggest_ports(&unused_game, &s->db_port, NULL);
    s->game_port = game_port;
    s->reach = reach;
    s->per_ip = 4;
    s->warn_seconds = 15;
    s->auto_accounts = s->watchdog = s->autostart = TRUE;
    random_hex(s->game_password, 40);
    s->state = ST_CREATING;
    StringCchCopyW(s->note, NOTE_CAP, L"Getting ready…");
    save_server(s);
    g.servers[g.count++] = s;
    sort_servers();
    return s;
}

void forget_server(Server *s, BOOL delete_files)
{
    if (delete_files) {
        /* to the Recycle Bin, so a mistake can be undone */
        size_t len = wcslen(s->folder);
        wchar_t *from = calloc(len + 2, sizeof(wchar_t));
        if (from) {
            memcpy(from, s->folder, len * sizeof(wchar_t));
            SHFILEOPSTRUCTW op = { .hwnd = g.window, .wFunc = FO_DELETE, .pFrom = from,
                                   .fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI };
            SHFileOperationW(&op);
            free(from);
        }
    }
    for (int i = 0; i < g.count; ++i)
        if (g.servers[i] == s) {
            memmove(&g.servers[i], &g.servers[i + 1], (size_t)(g.count - i - 1) * sizeof(g.servers[0]));
            --g.count;
            break;
        }
    drop(&s->db);
    drop(&s->game);
    drop(&s->helper);
    free(s);
}

/* ---------------------------------------------------------------- processes */

static HANDLE inheritable_file(const wchar_t *path, DWORD access, DWORD disposition)
{
    SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
    HANDLE f = CreateFileW(path, access, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, &sa, disposition,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    return f == INVALID_HANDLE_VALUE ? NULL : f;
}

static HANDLE append_file(const wchar_t *path)
{
    HANDLE f = inheritable_file(path, GENERIC_WRITE, OPEN_ALWAYS);
    if (f) {
        LARGE_INTEGER zero = { 0 };
        SetFilePointerEx(f, zero, NULL, FILE_END);
    }
    return f;
}

/* Starts a program with no window. Only the given standard handles are inherited. */
static DWORD spawn(const wchar_t *exe, const wchar_t *args, const wchar_t *cwd, HANDLE in, HANDLE out,
                   PROCESS_INFORMATION *pi)
{
    wchar_t *command = malloc(COMMAND_CAP * sizeof(wchar_t));
    if (!command)
        return ERROR_OUTOFMEMORY;
    if (FAILED(StringCchPrintfW(command, COMMAND_CAP, L"\"%ls\" %ls", exe, args ? args : L""))) {
        free(command);
        return ERROR_FILENAME_EXCED_RANGE;
    }
    STARTUPINFOEXW info = { .StartupInfo.cb = sizeof(info) };
    HANDLE nul_in = NULL, nul_out = NULL, list[2];
    DWORD count = 0, flags = CREATE_NO_WINDOW, error = ERROR_SUCCESS;
    LPPROC_THREAD_ATTRIBUTE_LIST attributes = NULL;
    BOOL inherit = in || out;
    if (inherit) {
        if (!in)
            in = nul_in = inheritable_file(L"NUL", GENERIC_READ, OPEN_EXISTING);
        if (!out)
            out = nul_out = inheritable_file(L"NUL", GENERIC_WRITE, OPEN_EXISTING);
        SIZE_T size = 0;
        InitializeProcThreadAttributeList(NULL, 1, 0, &size);
        attributes = malloc(size);
        if (!in || !out || !attributes) {
            error = ERROR_OUTOFMEMORY;
        } else {
            list[count++] = in;
            if (out != in)
                list[count++] = out;
            if (!InitializeProcThreadAttributeList(attributes, 1, 0, &size)) {
                error = GetLastError();
                free(attributes);
                attributes = NULL;
            } else if (!UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, list,
                                                  count * sizeof(HANDLE), NULL, NULL)) {
                error = GetLastError();
            }
        }
        info.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        info.StartupInfo.hStdInput = in;
        info.StartupInfo.hStdOutput = out;
        info.StartupInfo.hStdError = out;
        info.lpAttributeList = attributes;
        flags |= EXTENDED_STARTUPINFO_PRESENT;
    }
    if (error == ERROR_SUCCESS && !CreateProcessW(exe, command, NULL, NULL, inherit, flags, NULL, cwd,
                                                  &info.StartupInfo, pi))
        error = GetLastError();
    if (attributes) {
        DeleteProcThreadAttributeList(attributes);
        free(attributes);
    }
    drop(&nul_in);
    drop(&nul_out);
    free(command);
    return error;
}

typedef struct Run {
    const wchar_t *cwd, *in_file, *out_file;
    const char *in_text;
    BOOL truncate, capture;
    DWORD timeout;
} Run;

/* Runs a tool to the end (for worker threads). Its output goes to a file or is captured. */
static BOOL run_tool(const wchar_t *exe, const wchar_t *args, const Run *run, DWORD *code, char **captured)
{
    SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
    HANDLE in = NULL, in_write = NULL, out = NULL, out_read = NULL;
    *code = (DWORD)-1;
    if (captured)
        *captured = NULL;
    if (run->in_file) {
        in = inheritable_file(run->in_file, GENERIC_READ, OPEN_EXISTING);
        if (!in)
            return FALSE;
    } else if (run->in_text) {
        if (!CreatePipe(&in, &in_write, &sa, 1 << 16))
            return FALSE;
        SetHandleInformation(in_write, HANDLE_FLAG_INHERIT, 0);
    }
    if (run->capture) {
        if (!CreatePipe(&out_read, &out, &sa, 1 << 16)) {
            drop(&in);
            drop(&in_write);
            return FALSE;
        }
        SetHandleInformation(out_read, HANDLE_FLAG_INHERIT, 0);
    } else if (run->out_file) {
        out = run->truncate ? inheritable_file(run->out_file, GENERIC_WRITE, CREATE_ALWAYS) : append_file(run->out_file);
    }
    PROCESS_INFORMATION pi = { 0 };
    DWORD error = spawn(exe, args, run->cwd, in, out, &pi);
    drop(&in);
    drop(&out);
    if (error != ERROR_SUCCESS) {
        drop(&in_write);
        drop(&out_read);
        SetLastError(error);
        return FALSE;
    }
    CloseHandle(pi.hThread);
    if (in_write) {
        DWORD wrote;
        WriteFile(in_write, run->in_text, (DWORD)strlen(run->in_text), &wrote, NULL);
        drop(&in_write);
    }
    char *buffer = NULL;
    size_t used = 0, cap = 0;
    BOOL finished = FALSE, ok = FALSE;
    ULONGLONG deadline = now_ms() + run->timeout;
    for (;;) {
        DWORD avail = 0;
        while (out_read && PeekNamedPipe(out_read, NULL, 0, NULL, &avail, NULL) && avail) {
            if (used + avail + 1 > cap) {
                size_t grow = cap ? cap * 2 : 8192;
                while (grow < used + avail + 1)
                    grow *= 2;
                if (grow > (32u << 20))
                    break;
                char *bigger = realloc(buffer, grow);
                if (!bigger)
                    break;
                buffer = bigger;
                cap = grow;
            }
            DWORD got = 0;
            if (!ReadFile(out_read, buffer + used, avail, &got, NULL) || !got)
                break;
            used += got;
        }
        if (finished)
            break;
        if (WaitForSingleObject(pi.hProcess, 50) == WAIT_OBJECT_0) {
            finished = TRUE;
            continue;  /* one last read */
        }
        if (now_ms() > deadline) {
            TerminateProcess(pi.hProcess, 1);
            WaitForSingleObject(pi.hProcess, 5000);
            break;
        }
    }
    if (finished && GetExitCodeProcess(pi.hProcess, code))
        ok = TRUE;
    CloseHandle(pi.hProcess);
    drop(&out_read);
    if (captured) {
        if (buffer)
            buffer[used] = '\0';
        *captured = buffer;
    } else {
        free(buffer);
    }
    return ok;
}

static void tool(const wchar_t *name, wchar_t *out) { pj(out, g.bin, name); }

static void admin_args(const Server *s, wchar_t *out, size_t cap, const wchar_t *more)
{
    wchar_t ini[PATH_CAP];
    server_path(s, L"database-admin.ini", ini);
    StringCchPrintfW(out, cap, L"--defaults-file=\"%ls\" --skip-ssl %ls", ini, more ? more : L"");
}

static HANDLE open_matching(DWORD pid, const wchar_t *image)
{
    HANDLE h = OpenProcess(SYNCHRONIZE | PROCESS_TERMINATE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h)
        return NULL;
    wchar_t path[PATH_CAP];
    DWORD len = PATH_CAP;
    if (QueryFullProcessImageNameW(h, 0, path, &len) && !_wcsicmp(path, image))
        return h;
    CloseHandle(h);
    return NULL;
}

/* ---------------------------------------------------------------- configuration files */

static BOOL write_database_ini(const Server *s)
{
    char text[400];
    wchar_t path[PATH_CAP];
    StringCchPrintfA(text, sizeof(text),
                     "[mysqld]\r\nbind-address=127.0.0.1\r\nskip-name-resolve\r\nperformance-schema=OFF\r\n"
                     "innodb-buffer-pool-size=96M\r\ncharacter-set-server=utf8mb4\r\n"
                     "collation-server=utf8mb4_general_ci\r\nport=%d\r\n", s->db_port);
    server_path(s, L"database.ini", path);
    return write_bytes(path, text, (DWORD)strlen(text));
}

static BOOL write_admin_ini(const Server *s, const char *password)
{
    char text[300];
    wchar_t path[PATH_CAP];
    StringCchPrintfA(text, sizeof(text), "[client]\r\nuser=root\r\npassword=%s\r\nhost=127.0.0.1\r\nport=%d\r\n"
                     "protocol=tcp\r\n", password, s->db_port);
    server_path(s, L"database-admin.ini", path);
    return write_bytes(path, text, (DWORD)strlen(text));
}

static BOOL write_server_cfg(const Server *s)
{
    char world[WORLD_CAP], welcome[TEXT_CAP], text[2048];
    ascii_line(s->world_name, world, sizeof(world));
    ascii_line(s->welcome, welcome, sizeof(welcome));
    if (FAILED(StringCchPrintfA(text, sizeof(text),
            "# Written by AC1ModServerTool each time this server starts. Change these settings in AC1ModServerTool.\r\n"
            "server_mode=release\r\nworld_name=%s\r\nwelcome_message=%s\r\nbind_ip=%s\r\nbind_port=%d\r\n"
            "database_host=127.0.0.1\r\ndatabase_port=%d\r\ndatabase_user=" GAME_USER "\r\ndatabase_password=%s\r\n"
            "world_database_name=ac1999_world_release\r\nshard_database_name=ac1999_shard_release\r\n"
            "auto_create_accounts=%d\r\nmax_accounts_per_ip=0\r\nmax_sessions_per_ip=%d\r\n"
            "shutdown_warning_seconds=%d\r\npopulation_log_seconds=300\r\n",
            world, welcome, s->reach == REACH_PC ? "127.0.0.1" : "0.0.0.0", s->game_port, s->db_port,
            s->game_password, s->auto_accounts ? 1 : 0, s->per_ip, s->warn_seconds)))
        return FALSE;
    wchar_t path[PATH_CAP];
    server_path(s, L"Server\\Bin\\server.cfg", path);
    return write_bytes(path, text, (DWORD)strlen(text));
}

/* ---------------------------------------------------------------- the running servers */

static void set_state(Server *s, State state)
{
    s->state = state;
    s->since = now_ms();
    ui_changed(s);
}

BOOL database_alive(const Server *s) { return alive(s->db); }

BOOL is_running(const Server *s)
{
    return s->state >= ST_DB_STARTING && s->state <= ST_WAITING;
}

BOOL can_start(const Server *s)
{
    return g.package_ok && !s->busy && s->ready &&
           (s->state == ST_STOPPED || s->state == ST_FAILED || s->state == ST_WAITING);
}

BOOL can_stop(const Server *s)
{
    return (s->state >= ST_DB_STARTING && s->state <= ST_ONLINE) || s->state == ST_WAITING ||
           ((s->state == ST_STOPPED || s->state == ST_FAILED) && alive(s->db));
}

int running_count(void)
{
    int n = 0;
    for (int i = 0; i < g.count; ++i)
        n += is_running(g.servers[i]) || alive(g.servers[i]->db) || alive(g.servers[i]->game);
    return n;
}

int total_players(void)
{
    int n = 0;
    for (int i = 0; i < g.count; ++i)
        n += g.servers[i]->state == ST_ONLINE ? g.servers[i]->players : 0;
    return n;
}

const wchar_t *state_word(const Server *s)
{
    switch (s->state) {
    case ST_CREATING: return L"SETTING UP";
    case ST_BROKEN: return L"NOT FINISHED";
    case ST_DB_STARTING:
    case ST_GAME_STARTING: return L"STARTING";
    case ST_ONLINE: return L"ONLINE";
    case ST_STOPPING_GAME: return s->restart ? L"RESTARTING" : L"STOPPING";
    case ST_STOPPING_DB: return L"STOPPING";
    case ST_WAITING: return L"RESTARTING";
    case ST_FAILED: return L"STOPPED";
    default: return L"STOPPED";
    }
}

void state_line(const Server *s, wchar_t *out, size_t cap)
{
    switch (s->state) {
    case ST_ONLINE:
        StringCchPrintfW(out, cap, L"Online · %d player%ls · port %d", s->players, s->players == 1 ? L"" : L"s",
                         s->game_port);
        break;
    case ST_WAITING: {
        LONGLONG left = (LONGLONG)(s->retry_at - now_ms()) / 1000;
        StringCchPrintfW(out, cap, L"Starts again in %lld s", left > 0 ? left : 0);
        break;
    }
    case ST_CREATING: StringCchCopyW(out, cap, s->note); break;
    case ST_BROKEN: StringCchCopyW(out, cap, L"Setup did not finish"); break;
    case ST_DB_STARTING: StringCchCopyW(out, cap, L"Starting its database…"); break;
    case ST_GAME_STARTING: StringCchCopyW(out, cap, L"Loading the world…"); break;
    case ST_STOPPING_GAME:
    case ST_STOPPING_DB: StringCchCopyW(out, cap, s->restart ? L"Restarting…" : L"Stopping…"); break;
    case ST_FAILED: StringCchCopyW(out, cap, L"Stopped after a problem"); break;
    default: StringCchPrintfW(out, cap, L"Stopped · port %d", s->game_port); break;
    }
}

static void clear_players(Server *s)
{
    s->players = 0;
    for (int i = 0; i < MAX_ONLINE; ++i)
        s->online[i][0] = L'\0';
}

static void begin_db_stop(Server *s)
{
    if (!alive(s->db)) {
        drop(&s->db);
        s->db_pid = 0;
        State final = s->failed_stop ? ST_FAILED : ST_STOPPED;
        s->failed_stop = FALSE;
        if (final == ST_STOPPED)
            StringCchCopyW(s->note, NOTE_CAP, L"Stopped.");
        set_state(s, final);
        return;
    }
    wchar_t exe[PATH_CAP], args[COMMAND_CAP];
    tool(L"mariadb-admin.exe", exe);
    admin_args(s, args, COMMAND_CAP, L"shutdown");
    PROCESS_INFORMATION pi = { 0 };
    drop(&s->helper);
    if (spawn(exe, args, s->folder, NULL, NULL, &pi) == ERROR_SUCCESS) {
        CloseHandle(pi.hThread);
        s->helper = pi.hProcess;
    }
    set_state(s, ST_STOPPING_DB);
}

/* Something went wrong: the game stops; the watchdog tries again later, or the server stops. */
static void fail(Server *s, const wchar_t *format, ...)
{
    wchar_t text[NOTE_CAP];
    va_list args;
    va_start(args, format);
    StringCchVPrintfW(text, ARRAYSIZE(text), format, args);
    va_end(args);
    if (alive(s->game))
        TerminateProcess(s->game, 1);
    drop(&s->game);
    s->game_pid = 0;
    clear_players(s);
    s->restart = FALSE;
    if (s->want && s->watchdog && !g.quitting) {
        static const int delays[] = { 10, 30, 60, 300, 900 };
        int wait = delays[s->crashes < 4 ? s->crashes : 4];
        s->crashes++;
        s->retry_at = now_ms() + (ULONGLONG)wait * 1000;
        StringCchPrintfW(s->note, NOTE_CAP, L"%ls It starts again in %d seconds.", text, wait);
        activity(s, L"%ls Starting it again in %d seconds.", text, wait);
        set_state(s, ST_WAITING);
    } else {
        s->want = FALSE;
        StringCchCopyW(s->note, NOTE_CAP, text);
        activity(s, L"%ls", text);
        s->failed_stop = TRUE;
        begin_db_stop(s);
    }
}

static void start_game(Server *s)
{
    wchar_t exe[PATH_CAP], bin[PATH_CAP], cfg[PATH_CAP], log[PATH_CAP], old[PATH_CAP], args[COMMAND_CAP];
    server_path(s, L"Server\\Bin", bin);
    pj(exe, bin, L"GDLEnhanced.exe");
    pj(cfg, bin, L"server.cfg");
    server_path(s, L"logs\\game.log", log);
    server_path(s, L"logs\\game-previous.log", old);
    MoveFileExW(log, old, MOVEFILE_REPLACE_EXISTING);
    HANDLE out = inheritable_file(log, GENERIC_WRITE, CREATE_ALWAYS);
    StringCchPrintfW(args, COMMAND_CAP, L"-c \"%ls\"", cfg);
    PROCESS_INFORMATION pi = { 0 };
    DWORD error = out ? spawn(exe, args, bin, NULL, out, &pi) : ERROR_OPEN_FAILED;
    drop(&out);
    s->log_pos = 0;
    s->partial_len = 0;
    s->last_error[0] = L'\0';
    clear_players(s);
    if (error != ERROR_SUCCESS) {
        fail(s, L"The game server could not start (Windows error %lu).", error);
        return;
    }
    CloseHandle(pi.hThread);
    s->game = pi.hProcess;
    s->game_pid = pi.dwProcessId;
    StringCchCopyW(s->note, NOTE_CAP, L"Loading the world…");
    set_state(s, ST_GAME_STARTING);
}

static BOOL launch_database(Server *s, PROCESS_INFORMATION *pi)
{
    wchar_t exe[PATH_CAP], ini[PATH_CAP], data[PATH_CAP], log[PATH_CAP], args[COMMAND_CAP];
    tool(L"mariadbd.exe", exe);
    server_path(s, L"database.ini", ini);
    server_path(s, L"database", data);
    server_path(s, L"logs\\database.log", log);
    if (!write_database_ini(s))
        return FALSE;
    StringCchPrintfW(args, COMMAND_CAP, L"--defaults-file=\"%ls\" --datadir=\"%ls\" --console", ini, data);
    HANDLE out = append_file(log);
    DWORD error = out ? spawn(exe, args, s->folder, NULL, out, pi) : ERROR_OPEN_FAILED;
    drop(&out);
    SetLastError(error);
    if (error == ERROR_SUCCESS) {
        CloseHandle(pi->hThread);
        pi->hThread = NULL;
    }
    return error == ERROR_SUCCESS;
}

static void start_database(Server *s)
{
    wchar_t exe[PATH_CAP];
    tool(L"mariadbd.exe", exe);
    DWORD owner = local_tcp_listener((USHORT)s->db_port);
    if (owner) {
        HANDLE h = open_matching(owner, exe);
        if (!h) {
            fail(s, L"Another program uses this server's database port %d.", s->db_port);
            return;
        }
        s->db = h;  /* its own database, left running earlier */
        s->db_pid = owner;
        start_game(s);
        return;
    }
    PROCESS_INFORMATION pi = { 0 };
    if (!launch_database(s, &pi)) {
        fail(s, L"The database could not start (Windows error %lu).", GetLastError());
        return;
    }
    s->db = pi.hProcess;
    s->db_pid = pi.dwProcessId;
    StringCchCopyW(s->note, NOTE_CAP, L"Starting its database…");
    set_state(s, ST_DB_STARTING);
}

void begin_start(Server *s)
{
    if (!can_start(s))
        return;
    s->want = TRUE;
    s->restart = FALSE;
    if (s->state != ST_WAITING)
        s->crashes = 0;
    BOOL loopback;
    DWORD a = udp_listener((USHORT)s->game_port, 0, &loopback), b = udp_listener((USHORT)(s->game_port + 1), 0, &loopback);
    if ((a && a != s->game_pid) || (b && b != s->game_pid)) {
        fail(s, L"Another program uses game port %d or %d. Choose another port on the Overview page.", s->game_port,
             s->game_port + 1);
        return;
    }
    if (!write_server_cfg(s) || !write_database_ini(s)) {
        fail(s, L"The server's settings could not be written to its folder.");
        return;
    }
    activity(s, L"Starting on port %d.", s->game_port);
    if (alive(s->db))
        start_game(s);
    else
        start_database(s);
}

/* The game server is asked to close the way Ctrl+C asks it: it warns its players, saves and exits. The Ctrl+C is
   sent by a short-lived copy of this program (--close <pid>, see close_by_ctrl_c), so it can never reach this one. */
static BOOL ask_to_close(DWORD pid)
{
    wchar_t exe[PATH_CAP], args[32];
    DWORD n = GetModuleFileNameW(NULL, exe, PATH_CAP), code = 1;
    if (!n || n >= PATH_CAP)
        return FALSE;
    StringCchPrintfW(args, ARRAYSIZE(args), L"--close %lu", pid);
    PROCESS_INFORMATION pi = { 0 };
    if (spawn(exe, args, g.exe_dir, NULL, NULL, &pi) != ERROR_SUCCESS)
        return FALSE;
    CloseHandle(pi.hThread);
    if (WaitForSingleObject(pi.hProcess, 10000) != WAIT_OBJECT_0)
        TerminateProcess(pi.hProcess, 1);
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    return code == 0;
}

int close_by_ctrl_c(DWORD pid)
{
    FreeConsole();
    if (!pid || !AttachConsole(pid))
        return 2;
    SetConsoleCtrlHandler(NULL, TRUE);  /* this copy ignores it */
    BOOL ok = GenerateConsoleCtrlEvent(CTRL_C_EVENT, 0);
    Sleep(300);
    FreeConsole();
    return ok ? 0 : 3;
}

static void stop_game(Server *s)
{
    if (!ask_to_close(s->game_pid))
        TerminateProcess(s->game, 1);
    set_state(s, ST_STOPPING_GAME);
}

void begin_stop(Server *s)
{
    s->want = FALSE;
    s->restart = FALSE;
    if (!can_stop(s))
        return;
    activity(s, L"Stopping.");
    if (alive(s->game)) {
        StringCchPrintfW(s->note, NOTE_CAP, s->players ? L"Stopping: players have %d seconds to finish." : L"Stopping…",
                         s->warn_seconds);
        stop_game(s);
    } else {
        drop(&s->game);
        begin_db_stop(s);
    }
}

void begin_restart(Server *s)
{
    if (s->state == ST_ONLINE && alive(s->game)) {
        activity(s, L"Restarting.");
        s->want = TRUE;
        s->restart = TRUE;
        StringCchCopyW(s->note, NOTE_CAP, L"Restarting…");
        stop_game(s);
    } else {
        begin_start(s);
    }
}

static void add_online(Server *s, const wchar_t *name)
{
    for (int i = 0; i < MAX_ONLINE; ++i)
        if (!_wcsicmp(s->online[i], name))
            return;
    for (int i = 0; i < MAX_ONLINE; ++i)
        if (!s->online[i][0]) {
            StringCchCopyW(s->online[i], USER_CAP, name);
            s->players++;
            return;
        }
}

static void remove_online(Server *s, const wchar_t *name)
{
    for (int i = 0; i < MAX_ONLINE; ++i)
        if (s->online[i][0] && !_wcsicmp(s->online[i], name)) {
            s->online[i][0] = L'\0';
            s->players--;
            return;
        }
}

static BOOL client_name(const char *line, wchar_t *out)
{
    const char *p = strstr(line, "Client ");
    if (!p)
        return FALSE;
    p += 7;
    const char *end = strstr(p, " (");
    if (!end || end == p || end - p >= USER_CAP)
        return FALSE;
    int n = MultiByteToWideChar(CP_UTF8, 0, p, (int)(end - p), out, USER_CAP - 1);
    out[n > 0 ? n : 0] = L'\0';
    return n > 0;
}

static void game_line(Server *s, const char *line, BOOL quiet)
{
    wchar_t name[USER_CAP];
    if (strstr(line, "The server is now online")) {
        if (s->state == ST_GAME_STARTING) {
            s->online_since = now_ms();
            StringCchCopyW(s->note, NOTE_CAP, L"Online. Players can sign in.");
            if (!quiet)
                activity(s, L"Online: players can sign in on port %d.", s->game_port);
            set_state(s, ST_ONLINE);
        }
    } else if (strstr(line, " connected on slot ") && client_name(line, name)) {
        add_online(s, name);
        if (!quiet)
            activity(s, L"%ls signed in.", name);
        ui_changed(s);
    } else if (strstr(line, ") disconnected") && client_name(line, name)) {
        remove_online(s, name);
        if (!quiet)
            activity(s, L"%ls signed out.", name);
        ui_changed(s);
    }
    if (strstr(line, "| ERROR |") || strstr(line, "| CRITICAL |") || strstr(line, "| FATAL |")) {
        wchar_t text[1400];
        format_log_line(line, text, ARRAYSIZE(text));
        StringCchCopyW(s->last_error, ARRAYSIZE(s->last_error), text);
    }
    if (!quiet) {
        wchar_t text[1400];
        format_log_line(line, text, ARRAYSIZE(text));
        ui_log_line(s, text);
    }
}

static void tail_game_log(Server *s, BOOL quiet)
{
    wchar_t path[PATH_CAP];
    server_path(s, L"logs\\game.log", path);
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return;
    LARGE_INTEGER size;
    if (!GetFileSizeEx(f, &size) || size.QuadPart == s->log_pos) {
        CloseHandle(f);
        return;
    }
    if (size.QuadPart < s->log_pos) {
        s->log_pos = 0;
        s->partial_len = 0;
    }
    static char chunk[1 << 18];
    LARGE_INTEGER at = { .QuadPart = s->log_pos };
    SetFilePointerEx(f, at, NULL, FILE_BEGIN);
    DWORD got = 0;
    LONGLONG left = size.QuadPart - s->log_pos;
    ReadFile(f, chunk, (DWORD)(left < (LONGLONG)sizeof(chunk) ? left : (LONGLONG)sizeof(chunk)), &got, NULL);
    CloseHandle(f);
    s->log_pos += got;
    for (DWORD i = 0; i < got; ++i) {
        char c = chunk[i];
        if (c == '\n') {
            if (s->partial_len && s->partial[s->partial_len - 1] == '\r')
                s->partial_len--;
            s->partial[s->partial_len] = '\0';
            if (s->partial_len)
                game_line(s, s->partial, quiet);
            s->partial_len = 0;
        } else if (s->partial_len < (int)sizeof(s->partial) - 1) {
            s->partial[s->partial_len++] = c;
        }
    }
}

static void tick_one(Server *s, ULONGLONG t)
{
    BOOL game_up = alive(s->game), db_up = alive(s->db);
    if (s->game && (s->state == ST_GAME_STARTING || s->state == ST_ONLINE || s->state == ST_STOPPING_GAME))
        tail_game_log(s, FALSE);
    switch (s->state) {
    case ST_DB_STARTING:
        if (!db_up) {
            drop(&s->db);
            fail(s, L"Its database stopped while starting. Its log is in the server folder: logs\\database.log.");
        } else if (local_tcp_listener((USHORT)s->db_port) == s->db_pid) {
            start_game(s);
        } else if (t - s->since > 120000) {
            TerminateProcess(s->db, 1);
            fail(s, L"Its database did not start within two minutes.");
        }
        break;
    case ST_GAME_STARTING:
    case ST_ONLINE:
        if (!db_up) {
            drop(&s->db);
            fail(s, L"Its database stopped unexpectedly.");
        } else if (!game_up) {
            DWORD code = 0;
            GetExitCodeProcess(s->game, &code);
            if (s->state == ST_GAME_STARTING)
                fail(s, L"The game server closed while loading (code %ld). %ls", (long)code, s->last_error);
            else
                fail(s, L"The game server stopped unexpectedly (code %ld).", (long)code);
        } else if (s->state == ST_GAME_STARTING && t - s->since > 300000) {
            fail(s, L"The game server did not finish loading within five minutes.");
        } else if (s->state == ST_ONLINE && s->crashes && t - s->online_since > 20 * 60000) {
            s->crashes = 0;
        }
        break;
    case ST_STOPPING_GAME:
        if (!game_up) {
            drop(&s->game);
            s->game_pid = 0;
            clear_players(s);
            if (s->restart && s->want) {
                s->restart = FALSE;
                if (!write_server_cfg(s))
                    fail(s, L"The server's settings could not be written to its folder.");
                else if (db_up)
                    start_game(s);
                else
                    start_database(s);
            } else {
                begin_db_stop(s);
            }
        } else if (t - s->since > (ULONGLONG)(s->warn_seconds + 45) * 1000) {
            activity(s, L"The game server did not close in time, so it was ended.");
            TerminateProcess(s->game, 1);
        }
        break;
    case ST_STOPPING_DB:
        if (!db_up) {
            drop(&s->helper);
            begin_db_stop(s);
        } else if (t - s->since > 60000) {
            activity(s, L"The database did not close in time, so it was ended.");
            TerminateProcess(s->db, 1);
        }
        break;
    case ST_WAITING:
        if (t >= s->retry_at) {
            begin_start(s);  /* the count of tries so far is kept */
        } else {
            ui_changed(s);
        }
        break;
    default:
        if (s->db && !db_up) {
            drop(&s->db);
            s->db_pid = 0;
            ui_changed(s);
        }
        break;
    }
}

void tick_servers(void)
{
    ULONGLONG t = now_ms();
    for (int i = 0; i < g.count; ++i)
        tick_one(g.servers[i], t);
    apply_keep_awake();
}

void apply_keep_awake(void)
{
    BOOL want = g.keep_awake && running_count() > 0;
    if (want != g.awake_on) {
        SetThreadExecutionState(ES_CONTINUOUS | (want ? ES_SYSTEM_REQUIRED : 0));
        g.awake_on = want;
    }
}

/* Servers left running by an earlier AC1ModServerTool (it was closed or crashed) are picked up again. */
void adopt_running(void)
{
    wchar_t mariadbd[PATH_CAP];
    tool(L"mariadbd.exe", mariadbd);
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    for (int i = 0; i < g.count; ++i) {
        Server *s = g.servers[i];
        if (!s->ready)
            continue;
        wchar_t game_exe[PATH_CAP];
        server_path(s, L"Server\\Bin\\GDLEnhanced.exe", game_exe);
        PROCESSENTRY32W entry = { .dwSize = sizeof(entry) };
        if (snap != INVALID_HANDLE_VALUE && Process32FirstW(snap, &entry)) {
            do {
                if (_wcsicmp(entry.szExeFile, L"GDLEnhanced.exe"))
                    continue;
                HANDLE h = open_matching(entry.th32ProcessID, game_exe);
                if (h) {
                    s->game = h;
                    s->game_pid = entry.th32ProcessID;
                    break;
                }
            } while (Process32NextW(snap, &entry));
        }
        DWORD owner = local_tcp_listener((USHORT)s->db_port);
        if (owner) {
            HANDLE h = open_matching(owner, mariadbd);
            if (h) {
                s->db = h;
                s->db_pid = owner;
            }
        }
        if (s->game && s->db) {
            s->want = TRUE;
            s->state = ST_GAME_STARTING;
            s->since = now_ms();
            s->log_pos = 0;
            tail_game_log(s, TRUE);
            activity(s, L"Found it already running%ls.", s->state == ST_ONLINE ? L" and online" : L"");
        } else if (s->game) {
            TerminateProcess(s->game, 1);  /* a game server without its database cannot work */
            drop(&s->game);
            activity(s, L"Ended a game server that had lost its database.");
        } else if (s->db) {
            StringCchCopyW(s->note, NOTE_CAP, L"Stopped. Its database is still running: Stop closes it.");
        }
    }
    if (snap != INVALID_HANDLE_VALUE)
        CloseHandle(snap);
}

/* Windows is shutting down: everything closes now, as well as it can in a few seconds. */
void stop_all_now(void)
{
    g.quitting = TRUE;
    for (int i = 0; i < g.count; ++i)
        if (alive(g.servers[i]->game) && !ask_to_close(g.servers[i]->game_pid))
            TerminateProcess(g.servers[i]->game, 1);
    for (int i = 0; i < g.count; ++i) {
        Server *s = g.servers[i];
        if (s->game && WaitForSingleObject(s->game, 8000) != WAIT_OBJECT_0)
            TerminateProcess(s->game, 1);
        if (alive(s->db)) {
            wchar_t exe[PATH_CAP], args[COMMAND_CAP];
            tool(L"mariadb-admin.exe", exe);
            admin_args(s, args, COMMAND_CAP, L"shutdown");
            PROCESS_INFORMATION pi = { 0 };
            if (spawn(exe, args, s->folder, NULL, NULL, &pi) == ERROR_SUCCESS) {
                CloseHandle(pi.hThread);
                CloseHandle(pi.hProcess);
            }
        }
    }
    for (int i = 0; i < g.count; ++i)
        if (g.servers[i]->db && WaitForSingleObject(g.servers[i]->db, 10000) != WAIT_OBJECT_0)
            TerminateProcess(g.servers[i]->db, 1);
    if (g.awake_on)
        SetThreadExecutionState(ES_CONTINUOUS);
}

void daily_tasks(void)
{
    if (!g.daily_backup)
        return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    unsigned today = t.wYear * 10000u + t.wMonth * 100u + t.wDay;
    if (t.wHour != g.backup_hour)
        return;
    for (int i = 0; i < g.count; ++i) {
        Server *s = g.servers[i];
        if (s->state != ST_ONLINE || s->busy || s->last_daily == today)
            continue;
        s->last_daily = today;
        save_server(s);
        Job *job = calloc(1, sizeof(*job));
        if (!job)
            continue;
        job->kind = JOB_BACKUP;
        job->server = s;
        job->then_restart = g.daily_restart;
        activity(s, L"The daily save is starting.");
        start_job(job);
    }
}

/* ---------------------------------------------------------------- worker jobs */

static void say(Job *job, BOOL ok, const wchar_t *format, ...)
{
    va_list args;
    va_start(args, format);
    StringCchVPrintfW(job->message, ARRAYSIZE(job->message), format, args);
    va_end(args);
    job->ok = ok;
}

static BOOL wait_listening(int port, DWORD pid, HANDLE process, DWORD timeout)
{
    ULONGLONG end = now_ms() + timeout;
    while (now_ms() < end) {
        if (local_tcp_listener((USHORT)port) == pid)
            return TRUE;
        if (!alive(process))
            return FALSE;
        Sleep(250);
    }
    return FALSE;
}

static void stop_database_blocking(Server *s, HANDLE process)
{
    wchar_t exe[PATH_CAP], args[COMMAND_CAP];
    DWORD code;
    tool(L"mariadb-admin.exe", exe);
    admin_args(s, args, COMMAND_CAP, L"shutdown");
    Run run = { .cwd = s->folder, .timeout = 30000 };
    run_tool(exe, args, &run, &code, NULL);
    if (WaitForSingleObject(process, 60000) != WAIT_OBJECT_0)
        TerminateProcess(process, 1);
}

static BOOL skip_file(const wchar_t *name, BOOL dir)
{
    if (dir)
        return !_wcsicmp(name, L"Logs");
    if (!_wcsicmp(name, L"server.cfg") || !_wcsicmp(name, L"debug_server.cfg"))
        return TRUE;
    const wchar_t *dot = wcsrchr(name, L'.');
    return dot && (!_wcsicmp(dot, L".pem") || !_wcsicmp(dot, L".log"));
}

static BOOL copy_tree(const wchar_t *from, const wchar_t *to)
{
    if (!CreateDirectoryW(to, NULL) && GetLastError() != ERROR_ALREADY_EXISTS)
        return FALSE;
    wchar_t pattern[PATH_CAP];
    pj(pattern, from, L"*");
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW(pattern, &f);
    if (h == INVALID_HANDLE_VALUE)
        return FALSE;
    BOOL ok = TRUE;
    do {
        if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L".."))
            continue;
        BOOL dir = (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (skip_file(f.cFileName, dir))
            continue;
        wchar_t a[PATH_CAP], b[PATH_CAP];
        if (!pj(a, from, f.cFileName) || !pj(b, to, f.cFileName))
            ok = FALSE;
        else
            ok = dir ? copy_tree(a, b) : CopyFileW(a, b, FALSE);
    } while (ok && FindNextFileW(h, &f));
    FindClose(h);
    return ok;
}

static void job_create(Job *job)
{
    Server *s = job->server;
    wchar_t from[PATH_CAP], to[PATH_CAP], path[PATH_CAP], exe[PATH_CAP], args[COMMAND_CAP], setup_log[PATH_CAP];
    wchar_t data[PATH_CAP], ini[PATH_CAP];
    char root[64], sql[1400];
    DWORD code = 0;
    PROCESS_INFORMATION db = { 0 };
    server_path(s, L"logs", path);
    CreateDirectoryW(path, NULL);
    server_path(s, L"backups", path);
    CreateDirectoryW(path, NULL);
    server_path(s, L"logs\\setup.log", setup_log);

    post_note(s, L"Copying the server program (about 160 MB)…");
    pj(from, g.package, L"Server");
    server_path(s, L"Server", to);
    if (!copy_tree(from, to)) {
        say(job, FALSE, L"The server program could not be copied (Windows error %lu). Is the disk full?", GetLastError());
        return;
    }
    if (!g.game_in_package) {
        post_note(s, L"Copying portal.dat and cell.dat from your game folder…");
        static const wchar_t *const dats[] = { L"portal.dat", L"cell.dat" };
        for (size_t i = 0; i < ARRAYSIZE(dats); ++i) {
            wchar_t a[PATH_CAP], b[PATH_CAP], leaf[80];
            StringCchPrintfW(leaf, ARRAYSIZE(leaf), L"Server\\Bin\\ServerModes\\Release\\Data\\%ls", dats[i]);
            pj(a, g.game_dir, dats[i]);
            server_path(s, leaf, b);
            if (!CopyFileW(a, b, FALSE)) {
                say(job, FALSE, L"%ls could not be copied from your game folder (Windows error %lu).", dats[i], GetLastError());
                return;
            }
        }
    }
    if (!write_database_ini(s)) {
        say(job, FALSE, L"The database settings could not be written.");
        return;
    }
    post_note(s, L"Making its own database…");
    tool(L"mariadb-install-db.exe", exe);
    server_path(s, L"database", data);
    server_path(s, L"database.ini", ini);
    StringCchPrintfW(args, COMMAND_CAP, L"--datadir=\"%ls\" --port=%d --config=\"%ls\"", data, s->db_port, ini);
    Run install = { .cwd = s->folder, .out_file = setup_log, .timeout = 300000 };
    if (!run_tool(exe, args, &install, &code, NULL) || code) {
        say(job, FALSE, L"The database could not be made (code %ld). See logs\\setup.log in the server folder.", (long)code);
        return;
    }
    if (!write_admin_ini(s, "") || !random_hex(root, 48)) {
        say(job, FALSE, L"The database settings could not be written.");
        return;
    }
    post_note(s, L"Starting its database…");
    if (!launch_database(s, &db) || !wait_listening(s->db_port, db.dwProcessId, db.hProcess, 120000)) {
        say(job, FALSE, L"Its database did not start. See logs\\database.log in the server folder.");
        goto stop;
    }
    StringCchPrintfA(sql, sizeof(sql),
        "SET PASSWORD = PASSWORD('%s');\n"
        "CREATE DATABASE IF NOT EXISTS `ac1999_world_release` CHARACTER SET utf8mb4 COLLATE utf8mb4_general_ci;\n"
        "CREATE DATABASE IF NOT EXISTS `ac1999_shard_release` CHARACTER SET utf8mb4 COLLATE utf8mb4_general_ci;\n"
        "CREATE USER '" GAME_USER "'@'127.0.0.1' IDENTIFIED BY '%s';\n"
        "GRANT SELECT ON `ac1999_world_release`.* TO '" GAME_USER "'@'127.0.0.1';\n"
        "GRANT ALL ON `ac1999_shard_release`.* TO '" GAME_USER "'@'127.0.0.1';\n"
        "FLUSH PRIVILEGES;\n", root, s->game_password);
    tool(L"mariadb.exe", exe);
    admin_args(s, args, COMMAND_CAP, NULL);
    Run accounts = { .cwd = s->folder, .in_text = sql, .out_file = setup_log, .timeout = 60000 };
    BOOL done = run_tool(exe, args, &accounts, &code, NULL) && !code;
    SecureZeroMemory(sql, sizeof(sql));
    if (!done) {
        say(job, FALSE, L"The database accounts could not be made (code %ld). See logs\\setup.log.", (long)code);
        goto stop;
    }
    write_admin_ini(s, root);
    SecureZeroMemory(root, sizeof(root));
    post_note(s, L"Loading the 1999 world into its database (about a minute)…");
    admin_args(s, args, COMMAND_CAP, L"--default-character-set=utf8mb4 " WORLD_DB);
    Run world = { .cwd = s->folder, .in_file = job->path, .out_file = setup_log, .timeout = 1800000 };
    if (!run_tool(exe, args, &world, &code, NULL) || code) {
        say(job, FALSE, L"The world could not be loaded (code %ld). See logs\\setup.log.", (long)code);
        goto stop;
    }
    say(job, TRUE, L"Made. It starts now.");
stop:
    if (db.hProcess) {
        post_note(s, L"Closing its database…");
        stop_database_blocking(s, db.hProcess);
        CloseHandle(db.hProcess);
    }
}

static void prune_saves(const wchar_t *dir)
{
    wchar_t pattern[PATH_CAP], names[400][64];
    int n = 0;
    pj(pattern, dir, L"save-*.sql");
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW(pattern, &f);
    if (h == INVALID_HANDLE_VALUE)
        return;
    do {
        if (n < 400 && wcslen(f.cFileName) < 64)
            StringCchCopyW(names[n++], 64, f.cFileName);
    } while (FindNextFileW(h, &f));
    FindClose(h);
    qsort(names, (size_t)n, sizeof(names[0]), (int (*)(const void *, const void *))wcscmp);
    for (int i = 0; i + g.keep_saves < n; ++i) {
        wchar_t path[PATH_CAP];
        pj(path, dir, names[i]);
        DeleteFileW(path);
    }
}

static BOOL dump_shard(Job *job, const wchar_t *prefix, wchar_t *saved, size_t cap)
{
    Server *s = job->server;
    wchar_t dir[PATH_CAP], file[PATH_CAP], part[PATH_CAP], name[80], exe[PATH_CAP], args[COMMAND_CAP];
    SYSTEMTIME t;
    GetLocalTime(&t);
    server_path(s, L"backups", dir);
    CreateDirectoryW(dir, NULL);
    StringCchPrintfW(name, ARRAYSIZE(name), L"%ls-%04u-%02u-%02u-%02u%02u%02u.sql", prefix, t.wYear, t.wMonth,
                     t.wDay, t.wHour, t.wMinute, t.wSecond);
    pj(file, dir, name);
    StringCchPrintfW(part, PATH_CAP, L"%ls.part", file);
    tool(L"mariadb-dump.exe", exe);
    admin_args(s, args, COMMAND_CAP, L"--single-transaction --routines --default-character-set=utf8mb4 --databases " SHARD_DB);
    Run run = { .cwd = s->folder, .out_file = part, .truncate = TRUE, .timeout = 900000 };
    DWORD code = 0;
    if (!run_tool(exe, args, &run, &code, NULL) || code || !MoveFileExW(part, file, MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(part);
        say(job, FALSE, L"The save could not be made (code %ld).", (long)code);
        return FALSE;
    }
    StringCchCopyW(saved, cap, name);
    return TRUE;
}

static void job_backup(Job *job)
{
    Server *s = job->server;
    if (!local_tcp_listener((USHORT)s->db_port)) {
        say(job, FALSE, L"Start the server first: saves are made while it runs.");
        return;
    }
    wchar_t name[80], dir[PATH_CAP];
    if (!dump_shard(job, L"save", name, ARRAYSIZE(name)))
        return;
    server_path(s, L"backups", dir);
    prune_saves(dir);
    say(job, TRUE, L"Saved players and characters to backups\\%ls.", name);
}

static void job_restore(Job *job)
{
    Server *s = job->server;
    PROCESS_INFORMATION db = { 0 };
    wchar_t exe[PATH_CAP], args[COMMAND_CAP], name[80];
    DWORD code = 0;
    if (!local_tcp_listener((USHORT)s->db_port)) {
        post_note(s, L"Starting its database to restore the save…");
        if (!launch_database(s, &db) || !wait_listening(s->db_port, db.dwProcessId, db.hProcess, 120000)) {
            say(job, FALSE, L"Its database did not start, so nothing was restored.");
            goto stop;
        }
    }
    post_note(s, L"Keeping a copy of the world as it is now…");
    if (!dump_shard(job, L"before-restore", name, ARRAYSIZE(name)))
        goto stop;
    post_note(s, L"Restoring the save…");
    tool(L"mariadb.exe", exe);
    admin_args(s, args, COMMAND_CAP, L"--default-character-set=utf8mb4");
    Run run = { .cwd = s->folder, .in_file = job->path, .timeout = 1800000 };
    if (!run_tool(exe, args, &run, &code, NULL) || code)
        say(job, FALSE, L"The save could not be restored (code %ld). The world as it was is in backups\\%ls.", (long)code, name);
    else
        say(job, TRUE, L"Restored. The world as it was before is kept in backups\\%ls.", name);
stop:
    if (db.hProcess) {
        stop_database_blocking(s, db.hProcess);
        CloseHandle(db.hProcess);
    }
}

static BOOL shard_query(Job *job, const wchar_t *sql, char **out)
{
    Server *s = job->server;
    wchar_t exe[PATH_CAP], args[COMMAND_CAP], more[700];
    DWORD code = 0;
    if (!local_tcp_listener((USHORT)s->db_port)) {
        say(job, FALSE, L"Start the server to see and change its accounts.");
        return FALSE;
    }
    tool(L"mariadb.exe", exe);
    StringCchPrintfW(more, ARRAYSIZE(more), L"--batch --skip-column-names --default-character-set=utf8mb4 %ls -e \"%ls\"",
                     SHARD_DB, sql);
    admin_args(s, args, COMMAND_CAP, more);
    Run run = { .cwd = s->folder, .capture = TRUE, .timeout = 30000 };
    if (!run_tool(exe, args, &run, &code, out) || code) {
        if (*out && strstr(*out, "doesn't exist"))
            say(job, TRUE, L"No accounts yet. The first player to sign in makes one.");
        else
            say(job, FALSE, L"The accounts could not be read (code %ld).", (long)code);
        free(*out);
        *out = NULL;
        return FALSE;
    }
    return TRUE;
}

static void job_accounts(Job *job)
{
    char *out = NULL;
    if (!shard_query(job, L"SELECT a.id, a.username, a.access, a.banned, a.date_created, (SELECT COUNT(*) FROM "
                          L"characters c WHERE c.account_id = a.id AND c.ts_deleted = 0) FROM accounts a ORDER BY "
                          L"a.username", &out))
        return;
    int lines = 0;
    for (char *p = out; *p; ++p)
        lines += *p == '\n';
    job->accounts = calloc((size_t)lines + 1, sizeof(Account));
    if (!job->accounts) {
        free(out);
        say(job, FALSE, L"Out of memory.");
        return;
    }
    for (char *line = out; line && *line;) {
        char *end = strchr(line, '\n');
        if (end)
            *end = '\0';
        char *field[6] = { 0 };
        int n = 0;
        for (char *p = line; n < 6;) {
            field[n++] = p;
            char *tab = strchr(p, '\t');
            if (!tab)
                break;
            *tab = '\0';
            p = tab + 1;
        }
        if (n == 6) {
            Account *a = &job->accounts[job->account_count++];
            a->id = atoi(field[0]);
            int w = MultiByteToWideChar(CP_UTF8, 0, field[1], -1, a->user, USER_CAP - 1);
            a->user[w > 0 ? w - 1 : 0] = L'\0';
            a->access = atoi(field[2]);
            a->banned = atoi(field[3]);
            a->created = (unsigned)strtoul(field[4], NULL, 10);
            a->characters = atoi(field[5]);
        }
        line = end ? end + 1 : NULL;
    }
    free(out);
    say(job, TRUE, job->account_count ? L"" : L"No accounts yet. The first player to sign in makes one.");
}

static void job_account_set(Job *job)
{
    wchar_t sql[200];
    char *out = NULL;
    StringCchPrintfW(sql, ARRAYSIZE(sql), L"UPDATE accounts SET %ls = %d WHERE id = %d",
                     job->field ? L"banned" : L"access", job->value, job->id);
    if (shard_query(job, sql, &out))
        say(job, TRUE, L"Changed. It takes effect the next time that player signs in.");
    free(out);
}

static void firewall_rule(const Server *s, wchar_t *out, size_t cap)
{
    StringCchPrintfW(out, cap, L"AC1ModServerTool - %ls", s->name);
}

static void job_firewall_check(Job *job)
{
    wchar_t exe[PATH_CAP], args[300], rule[96];
    char want[32], *out = NULL;
    DWORD code = 0;
    firewall_rule(job->server, rule, ARRAYSIZE(rule));
    GetSystemDirectoryW(exe, PATH_CAP);
    StringCchCatW(exe, PATH_CAP, L"\\netsh.exe");
    StringCchPrintfW(args, ARRAYSIZE(args), L"advfirewall firewall show rule name=\"%ls\"", rule);
    StringCchPrintfA(want, sizeof(want), "%d-%d", job->port, job->port + 1);
    Run run = { .capture = TRUE, .timeout = 30000 };
    if (run_tool(exe, args, &run, &code, &out) && !code && out && strstr(out, want))
        say(job, TRUE, L"Allowed: Windows Firewall lets players in on UDP ports %d and %d.", job->port, job->port + 1);
    else if (!code && out)
        say(job, FALSE, L"The firewall rule is for other ports. Press Allow again to update it.");
    else
        say(job, FALSE, L"Not allowed yet. Press Allow: Windows asks you once for permission.");
    free(out);
}

static void job_firewall_add(Job *job)
{
    wchar_t params[900], rule[96];
    firewall_rule(job->server, rule, ARRAYSIZE(rule));
    StringCchPrintfW(params, ARRAYSIZE(params),
                     L"/c \"netsh advfirewall firewall delete rule name=\"%ls\" >nul 2>&1 & netsh advfirewall firewall "
                     L"add rule name=\"%ls\" dir=in action=allow protocol=UDP localport=%d-%d profile=any\"",
                     rule, rule, job->port, job->port + 1);
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    SHELLEXECUTEINFOW info = { .cbSize = sizeof(info), .fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC,
                               .hwnd = g.window, .lpVerb = L"runas", .lpFile = L"cmd.exe", .lpParameters = params,
                               .nShow = SW_HIDE };
    BOOL started = ShellExecuteExW(&info);
    DWORD error = started ? ERROR_SUCCESS : GetLastError();
    CoUninitialize();
    if (!started) {
        say(job, FALSE, error == ERROR_CANCELLED ? L"Windows asked for permission and it was not given, so nothing changed."
                                                 : L"The firewall could not be changed (Windows error %lu).", error);
        return;
    }
    if (info.hProcess) {
        WaitForSingleObject(info.hProcess, 60000);
        CloseHandle(info.hProcess);
    }
    job_firewall_check(job);
}

void primary_lan_ip(wchar_t *out, size_t cap)
{
    StringCchCopyW(out, cap, L"");
    ULONG size = 20000;
    IP_ADAPTER_ADDRESSES *adapters = NULL;
    DWORD result = ERROR_BUFFER_OVERFLOW;
    for (int attempt = 0; attempt < 3 && result == ERROR_BUFFER_OVERFLOW; ++attempt) {
        free(adapters);
        adapters = malloc(size);
        if (!adapters)
            return;
        result = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST |
                                      GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, NULL, adapters, &size);
    }
    wchar_t fallback[64] = L"";
    if (result == NO_ERROR) {
        for (IP_ADAPTER_ADDRESSES *a = adapters; a; a = a->Next) {
            if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK)
                continue;
            for (IP_ADAPTER_UNICAST_ADDRESS *u = a->FirstUnicastAddress; u; u = u->Next) {
                SOCKADDR_IN *sin = (SOCKADDR_IN *)u->Address.lpSockaddr;
                wchar_t text[64];
                if (!sin || sin->sin_family != AF_INET || (ntohl(sin->sin_addr.s_addr) >> 16) == 0xA9FE ||
                    !InetNtopW(AF_INET, &sin->sin_addr, text, ARRAYSIZE(text)))
                    continue;
                if (a->FirstGatewayAddress) {
                    StringCchCopyW(out, cap, text);
                    free(adapters);
                    return;
                }
                if (!*fallback)
                    StringCchCopyW(fallback, ARRAYSIZE(fallback), text);
            }
        }
    }
    free(adapters);
    StringCchCopyW(out, cap, fallback);
}

/* Addresses no one on the internet can reach: private networks and the shared space internet providers use. */
BOOL shared_address(const wchar_t *ip)
{
    IN_ADDR a;
    if (!ip || !*ip || InetPtonW(AF_INET, ip, &a) != 1)
        return FALSE;
    unsigned v = ntohl(a.s_addr);
    return (v >> 24) == 10 || (v >> 20) == 0xAC1 || (v >> 16) == 0xC0A8 || (v >> 22) == (100u << 2 | 1);
}

static void job_upnp(Job *job, BOOL open)
{
    HRESULT init = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    IUPnPNAT *nat = NULL;
    IStaticPortMappingCollection *maps = NULL;
    wchar_t lan[64];
    primary_lan_ip(lan, ARRAYSIZE(lan));
    BSTR udp = SysAllocString(L"UDP"), client = SysAllocString(lan), desc = NULL;
    wchar_t text[96];
    firewall_rule(job->server, text, ARRAYSIZE(text));
    desc = SysAllocString(text);
    HRESULT hr = CoCreateInstance(&clsid_upnp_nat, NULL, CLSCTX_INPROC_SERVER, &iid_upnp_nat, (void **)&nat);
    if (FAILED(hr) || !nat) {
        say(job, FALSE, L"Windows UPnP support is not available on this PC. Forward the ports by hand (see below).");
        goto done;
    }
    hr = IUPnPNAT_get_StaticPortMappingCollection(nat, &maps);
    if (FAILED(hr) || !maps) {
        say(job, FALSE, L"No router answered over UPnP. Turn UPnP on in your router's settings, or forward the ports "
                        L"by hand (see below).");
        goto done;
    }
    if (!*lan) {
        say(job, FALSE, L"This PC's home network address was not found.");
        goto done;
    }
    for (int i = 0; i < 2; ++i) {
        long port = job->port + i;
        IStaticPortMappingCollection_Remove(maps, port, udp);
        if (!open)
            continue;
        IStaticPortMapping *map = NULL;
        hr = IStaticPortMappingCollection_Add(maps, port, udp, port, client, VARIANT_TRUE, desc, &map);
        if (FAILED(hr) || !map) {
            say(job, FALSE, L"The router refused to open port %ld (0x%08lX). Forward the ports by hand (see below).",
                port, (unsigned long)hr);
            goto done;
        }
        if (i == 0) {
            BSTR external = NULL;
            if (SUCCEEDED(IStaticPortMapping_get_ExternalIPAddress(map, &external)) && external) {
                StringCchCopyW(job->extra, ARRAYSIZE(job->extra), external);
                SysFreeString(external);
            }
        }
        IStaticPortMapping_Release(map);
    }
    if (open)
        say(job, TRUE, L"Open: your router sends UDP ports %d and %d to this PC (%ls).", job->port, job->port + 1, lan);
    else
        say(job, TRUE, L"Closed: your router no longer sends ports %d and %d to this PC.", job->port, job->port + 1);
done:
    if (maps)
        IStaticPortMappingCollection_Release(maps);
    if (nat)
        IUPnPNAT_Release(nat);
    SysFreeString(udp);
    SysFreeString(client);
    SysFreeString(desc);
    if (SUCCEEDED(init))
        CoUninitialize();
}

static void job_public_ip(Job *job)
{
    HINTERNET session = WinHttpOpen(L"AC1ModServerTool/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, NULL, NULL, 0);
    HINTERNET connection = session ? WinHttpConnect(session, L"api.ipify.org", INTERNET_DEFAULT_HTTPS_PORT, 0) : NULL;
    HINTERNET request = connection ? WinHttpOpenRequest(connection, L"GET", L"/", NULL, WINHTTP_NO_REFERER,
                                                         WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : NULL;
    char body[80] = "";
    DWORD got = 0, status = 0, size = sizeof(status);
    if (session)
        WinHttpSetTimeouts(session, 8000, 8000, 8000, 8000);
    if (request && WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, NULL, 0, 0, 0) &&
        WinHttpReceiveResponse(request, NULL) &&
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &status, &size,
                            NULL) && status == 200)
        WinHttpReadData(request, body, sizeof(body) - 1, &got);
    body[got] = '\0';
    BOOL valid = got > 6;
    for (DWORD i = 0; i < got; ++i)
        valid &= (body[i] >= '0' && body[i] <= '9') || body[i] == '.';
    if (valid) {
        StringCchPrintfW(job->extra, ARRAYSIZE(job->extra), L"%hs", body);
        say(job, TRUE, L"");
    } else {
        say(job, FALSE, L"Your public address could not be found. Is this PC on the internet?");
    }
    if (request)
        WinHttpCloseHandle(request);
    if (connection)
        WinHttpCloseHandle(connection);
    if (session)
        WinHttpCloseHandle(session);
}

static DWORD WINAPI worker(void *param)
{
    Job *job = param;
    switch (job->kind) {
    case JOB_CREATE: job_create(job); break;
    case JOB_BACKUP: job_backup(job); break;
    case JOB_RESTORE: job_restore(job); break;
    case JOB_ACCOUNTS: job_accounts(job); break;
    case JOB_ACCOUNT_SET: job_account_set(job); break;
    case JOB_FIREWALL_CHECK: job_firewall_check(job); break;
    case JOB_FIREWALL_ADD: job_firewall_add(job); break;
    case JOB_UPNP_OPEN: job_upnp(job, TRUE); break;
    case JOB_UPNP_CLOSE: job_upnp(job, FALSE); break;
    case JOB_PUBLIC_IP: job_public_ip(job); break;
    }
    while (!PostMessageW(g.window, WM_APP_JOB, 0, (LPARAM)job))
        Sleep(200);
    return 0;
}

void start_job(Job *job)
{
    if (job->kind <= JOB_RESTORE && job->server)
        job->server->busy = TRUE;
    else if (job->kind <= JOB_ACCOUNT_SET)
        g.accounts_busy = TRUE;
    else
        g.net_busy = TRUE;
    HANDLE thread = CreateThread(NULL, 0, worker, job, 0, NULL);
    if (thread) {
        CloseHandle(thread);
    } else {
        say(job, FALSE, L"A worker thread could not start.");
        PostMessageW(g.window, WM_APP_JOB, 0, (LPARAM)job);
    }
}

const wchar_t *access_name(int access)
{
    switch (access) {
    case 6: return L"Admin";
    case 5:
    case 4: return L"Sentinel";
    case 3:
    case 2: return L"Advocate";
    default: return L"Player";
    }
}
