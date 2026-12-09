#include "launch.h"
#include <iphlpapi.h>
#include <ws2tcpip.h>
#include <strsafe.h>
#include <stdlib.h>
#include <wchar.h>

BOOL file_exists(const wchar_t *path)
{
    DWORD attributes = GetFileAttributesW(path);
    return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

BOOL join_path(wchar_t *out, const wchar_t *folder, const wchar_t *file)
{
    size_t length = wcslen(folder);
    const wchar_t *separator = length && folder[length - 1] == L'\\' ? L"" : L"\\";
    return SUCCEEDED(StringCchPrintfW(out, PATH_CAP, L"%ls%ls%ls", folder, separator, file));
}

BOOL full_path(wchar_t *out, const wchar_t *path)
{
    DWORD length = *path ? GetFullPathNameW(path, PATH_CAP, out, NULL) : 0;
    return length > 0 && length < PATH_CAP;
}

void parent_path(wchar_t *path)
{
    wchar_t *last = wcsrchr(path, L'\\');
    if (last != NULL) {
        if (last > path && last[-1] == L':')
            ++last;
        *last = L'\0';
    }
}

BOOL valid_host(const wchar_t *host)
{
    IN_ADDR numeric;
    size_t label_length = 0;
    if (InetPtonW(AF_INET, host, &numeric) == 1)
        return TRUE;

    for (const wchar_t *c = host; *c; ++c) {
        if (*c == L'.') {
            if (!label_length || c[-1] == L'-')
                return FALSE;
            label_length = 0;
            continue;
        }
        BOOL alphanumeric = (*c >= L'a' && *c <= L'z') || (*c >= L'A' && *c <= L'Z') ||
                            (*c >= L'0' && *c <= L'9');
        if ((!alphanumeric && (*c != L'-' || !label_length)) || ++label_length > 63)
            return FALSE;
    }
    size_t length = wcslen(host);
    return length > 0 && length < HOST_CAP && host[length - 1] != L'-';
}

BOOL valid_login(const wchar_t *value)
{
    /* The legacy client parses the raw command line and uses ':' as a separator. */
    if (!*value || *value == L'-')
        return FALSE;
    for (; *value; ++value) {
        if (*value < 33 || *value > 126 || wcschr(L":\"\\", *value))
            return FALSE;
    }
    return TRUE;
}

USHORT parse_port(const wchar_t *text)
{
    unsigned int port = 0;
    for (; *text; ++text) {
        if (*text < L'0' || *text > L'9')
            return 0;
        port = port * 10 + (unsigned int)(*text - L'0');
        if (port > 65535)
            return 0;
    }
    return (USHORT)port;
}

BOOL make_client_command(wchar_t *command, const wchar_t *exe, const wchar_t *host,
                         USHORT port, const wchar_t *user, const wchar_t *password,
                         BOOL modern)
{
    if (!valid_host(host) || !port || !valid_login(user) || !valid_login(password))
        return FALSE;
    const wchar_t *format = modern ? L"\"%ls\" -h %ls:%u -a %ls -v %ls"
                                   : L"\"%ls\" -h %ls -p %u -a %ls:%ls";
    return SUCCEEDED(StringCchPrintfW(command, COMMAND_CAP, format, exe, host,
                                     (unsigned int)port, user, password));
}

BOOL make_server_command(wchar_t *command, const wchar_t *exe, const wchar_t *config)
{
    return SUCCEEDED(StringCchPrintfW(command, COMMAND_CAP, L"\"%ls\" -c \"%ls\"", exe, config));
}

DWORD start_process(const wchar_t *exe, wchar_t *command, const wchar_t *folder,
                    DWORD flags, const wchar_t *dll_folder, PROCESS_INFORMATION *process)
{
    STARTUPINFOW startup = { .cb = sizeof(startup) };
    wchar_t *old_path = NULL;
    BOOL path_missing = FALSE;
    if (dll_folder != NULL) {
        const DWORD environment_cap = 32767;
        wchar_t *updated = calloc(environment_cap, sizeof(*updated));
        old_path = calloc(environment_cap, sizeof(*old_path));
        if (old_path == NULL || updated == NULL) {
            free(old_path);
            free(updated);
            return ERROR_OUTOFMEMORY;
        }
        SetLastError(ERROR_SUCCESS);
        DWORD length = GetEnvironmentVariableW(L"Path", old_path, environment_cap);
        DWORD error = length ? ERROR_SUCCESS : GetLastError();
        path_missing = error == ERROR_ENVVAR_NOT_FOUND;
        if (length >= environment_cap || wcschr(dll_folder, L';') ||
            FAILED(StringCchPrintfW(updated, environment_cap, L"%ls%ls%ls", dll_folder,
                                    length ? L";" : L"", old_path))) {
            error = ERROR_BAD_ENVIRONMENT;
        } else if (length || error == ERROR_ENVVAR_NOT_FOUND || error == ERROR_SUCCESS) {
            error = SetEnvironmentVariableW(L"Path", updated) ? ERROR_SUCCESS : GetLastError();
        }
        free(updated);
        if (error != ERROR_SUCCESS) {
            free(old_path);
            return error;
        }
    }

    /* CreateProcess expands no shell syntax. The child inherits PATH before it is restored. */
    BOOL started = CreateProcessW(exe, command, NULL, NULL, FALSE, flags,
                                  NULL, folder, &startup, process);
    DWORD error = started ? ERROR_SUCCESS : GetLastError();
    if (old_path != NULL) {
        SetEnvironmentVariableW(L"Path", path_missing ? NULL : old_path);
        free(old_path);
    }
    return error;
}

DWORD udp_listener(USHORT port, DWORD owner, BOOL *loopback)
{
    DWORD size = 0;
    if (GetExtendedUdpTable(NULL, &size, FALSE, AF_INET, UDP_TABLE_OWNER_PID, 0)
        != ERROR_INSUFFICIENT_BUFFER)
        return 0;
    MIB_UDPTABLE_OWNER_PID *table = malloc(size);
    if (table == NULL)
        return 0;

    DWORD pid = 0;
    *loopback = TRUE;
    if (GetExtendedUdpTable(table, &size, FALSE, AF_INET, UDP_TABLE_OWNER_PID, 0) == NO_ERROR) {
        for (DWORD i = 0; i < table->dwNumEntries; ++i) {
            const MIB_UDPROW_OWNER_PID *row = &table->table[i];
            if ((owner == 0 || row->dwOwningPid == owner) &&
                ntohs((USHORT)row->dwLocalPort) == port) {
                pid = row->dwOwningPid;
                if ((ntohl(row->dwLocalAddr) >> 24) != 127)
                    *loopback = FALSE;
                if (!owner)
                    break;
            }
        }
    }
    free(table);
    return pid;
}

DWORD local_tcp_listener(USHORT port)
{
    DWORD size = 0;
    if (GetExtendedTcpTable(NULL, &size, FALSE, AF_INET, TCP_TABLE_OWNER_PID_LISTENER, 0)
        != ERROR_INSUFFICIENT_BUFFER)
        return 0;
    MIB_TCPTABLE_OWNER_PID *table = malloc(size);
    if (table == NULL)
        return 0;

    DWORD pid = 0;
    if (GetExtendedTcpTable(table, &size, FALSE, AF_INET, TCP_TABLE_OWNER_PID_LISTENER, 0)
        == NO_ERROR) {
        for (DWORD i = 0; i < table->dwNumEntries; ++i) {
            const MIB_TCPROW_OWNER_PID *row = &table->table[i];
            if (ntohl(row->dwLocalAddr) == INADDR_LOOPBACK &&
                ntohs((USHORT)row->dwLocalPort) == port) {
                pid = row->dwOwningPid;
                break;
            }
        }
    }
    free(table);
    return pid;
}

BOOL list_lan_addresses(wchar_t *out, size_t capacity, USHORT port)
{
    ULONG size = 15000;
    const ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    IP_ADAPTER_ADDRESSES *adapters = NULL;
    DWORD result = ERROR_BUFFER_OVERFLOW;
    for (int attempt = 0; attempt < 3 && result == ERROR_BUFFER_OVERFLOW; ++attempt) {
        free(adapters);
        adapters = malloc(size);
        if (adapters == NULL)
            return FALSE;
        result = GetAdaptersAddresses(AF_INET, flags, NULL, adapters, &size);
    }
    BOOL found = FALSE;
    if (result == NO_ERROR) {
        for (const IP_ADAPTER_ADDRESSES *adapter = adapters; adapter; adapter = adapter->Next) {
            if (adapter->OperStatus != IfOperStatusUp || adapter->IfType == IF_TYPE_SOFTWARE_LOOPBACK)
                continue;
            for (const IP_ADAPTER_UNICAST_ADDRESS *entry = adapter->FirstUnicastAddress;
                 entry; entry = entry->Next) {
                const SOCKADDR_IN *socket_address = (const SOCKADDR_IN *)entry->Address.lpSockaddr;
                wchar_t address[INET_ADDRSTRLEN];
                if (socket_address == NULL || socket_address->sin_family != AF_INET ||
                    !InetNtopW(AF_INET, &socket_address->sin_addr, address, ARRAYSIZE(address)))
                    continue;
                found = TRUE;
                if (FAILED(StringCchPrintfExW(out, capacity, &out, &capacity, STRSAFE_NO_TRUNCATION,
                                             L"%ls:%u  (%ls)\r\n", address, (unsigned int)port,
                                             adapter->FriendlyName))) {
                    free(adapters);
                    return TRUE;
                }
            }
        }
    }
    free(adapters);
    return found;
}
