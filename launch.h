#ifndef AC1MOD_LAUNCH_H
#define AC1MOD_LAUNCH_H

#include <winsock2.h>
#include <windows.h>

enum { PATH_CAP = 1024, HOST_CAP = 254, LOGIN_CAP = 64, COMMAND_CAP = 4096 };

BOOL file_exists(const wchar_t *path);
BOOL join_path(wchar_t *out, const wchar_t *folder, const wchar_t *file);
BOOL full_path(wchar_t *out, const wchar_t *path);
void parent_path(wchar_t *path);
BOOL valid_host(const wchar_t *host);
BOOL valid_login(const wchar_t *value);
USHORT parse_port(const wchar_t *text);
BOOL make_client_command(wchar_t *command, const wchar_t *exe, const wchar_t *host,
                         USHORT port, const wchar_t *user, const wchar_t *password,
                         BOOL modern);
BOOL make_server_command(wchar_t *command, const wchar_t *exe, const wchar_t *config);
DWORD start_process(const wchar_t *exe, wchar_t *command, const wchar_t *folder,
                    DWORD flags, const wchar_t *dll_folder, PROCESS_INFORMATION *process);
DWORD udp_listener(USHORT port, DWORD owner, BOOL *loopback);
DWORD local_tcp_listener(USHORT port);
BOOL list_lan_addresses(wchar_t *out, size_t capacity, USHORT port);

#endif
