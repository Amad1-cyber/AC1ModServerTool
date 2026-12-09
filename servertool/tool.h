/* AC1ModServerTool: make, run and look after your own Asheron's Call 1 (AC1999) servers. */
#ifndef AC1TOOL_H
#define AC1TOOL_H

#define COBJMACROS
#include "../launch.h"
#include <commctrl.h>
#include <shellapi.h>
#include <strsafe.h>
#include <stdlib.h>
#include <wchar.h>

enum { NAME_CAP = 33, WORLD_CAP = 64, TEXT_CAP = 160, NOTE_CAP = 300, MAX_SERVERS = 24, MAX_ONLINE = 96,
       USER_CAP = 41, SECRET_CAP = 64 };

typedef enum {
    ST_STOPPED,        /* nothing runs (the database may still run, left over) */
    ST_CREATING,       /* being made by a worker */
    ST_BROKEN,         /* making it did not finish */
    ST_DB_STARTING,
    ST_GAME_STARTING,
    ST_ONLINE,
    ST_STOPPING_GAME,
    ST_STOPPING_DB,
    ST_WAITING,        /* stopped unexpectedly; the watchdog starts it again at retry_at */
    ST_FAILED          /* stopped after a failure */
} State;

enum { REACH_PC, REACH_LAN, REACH_INTERNET };

typedef struct Server {
    wchar_t name[NAME_CAP];          /* also its folder's name */
    wchar_t folder[PATH_CAP];
    wchar_t world_name[WORLD_CAP];
    wchar_t welcome[TEXT_CAP];
    char game_password[SECRET_CAP];  /* the game's own database account */
    int game_port, db_port, reach, per_ip, warn_seconds;
    BOOL auto_accounts, watchdog, autostart, ready;
    unsigned last_daily;             /* yyyymmdd of the last daily save */

    State state;
    HANDLE db, game, helper;
    DWORD db_pid, game_pid;
    ULONGLONG since, online_since, retry_at;
    int crashes;
    BOOL want, restart, failed_stop, busy;
    int players;
    wchar_t online[MAX_ONLINE][USER_CAP];
    LONGLONG log_pos;
    char partial[2048];
    int partial_len;
    wchar_t note[NOTE_CAP];
    wchar_t last_error[200];
} Server;

typedef struct Account {
    int id, access, banned, characters;
    unsigned created;
    wchar_t user[USER_CAP];
} Account;

typedef enum {
    JOB_CREATE, JOB_BACKUP, JOB_RESTORE,
    JOB_ACCOUNTS, JOB_ACCOUNT_SET,
    JOB_FIREWALL_CHECK, JOB_FIREWALL_ADD, JOB_UPNP_OPEN, JOB_UPNP_CLOSE, JOB_PUBLIC_IP
} JobKind;

typedef struct Job {
    JobKind kind;
    Server *server;
    wchar_t path[PATH_CAP];
    int id, field, value, port;
    BOOL then_restart;
    BOOL ok;
    wchar_t message[600];
    wchar_t extra[128];
    Account *accounts;
    int account_count;
} Job;

typedef struct Host {
    HINSTANCE instance;
    HWND window;
    wchar_t exe_dir[PATH_CAP], home[PATH_CAP], servers_dir[PATH_CAP], package[PATH_CAP], bin[PATH_CAP];
    wchar_t seed[PATH_CAP], settings[PATH_CAP], activity_file[PATH_CAP];
    BOOL package_ok, game_ok, game_in_package;
    wchar_t game_dir[PATH_CAP];
    wchar_t package_problem[NOTE_CAP];
    Server *servers[MAX_SERVERS];
    int count;
    BOOL keep_awake, start_with_windows, close_to_tray, daily_backup, daily_restart;
    int backup_hour, keep_saves;
    BOOL away, quitting, awake_on, net_busy, accounts_busy;
    wchar_t lan_ip[64], public_ip[64], router_ip[64];
    wchar_t firewall_note[NOTE_CAP], router_note[NOTE_CAP], address_note[NOTE_CAP];
    CRITICAL_SECTION lock;
} Host;

extern Host g;

#define WM_APP_NOTE (WM_APP + 1)
#define WM_APP_JOB (WM_APP + 2)
#define WM_APP_TRAY (WM_APP + 3)
#define WM_APP_ACTIVITY (WM_APP + 4)
#define WM_APP_SHOW (WM_APP + 5)

/* engine.c */
BOOL host_init(const wchar_t *home_override);
void load_servers(void);
void save_server(const Server *s);
void save_settings(void);
void adopt_running(void);
void tick_servers(void);
void daily_tasks(void);
void begin_start(Server *s);
void begin_stop(Server *s);
void begin_restart(Server *s);
BOOL can_start(const Server *s);
BOOL can_stop(const Server *s);
BOOL is_running(const Server *s);
BOOL database_alive(const Server *s);
int running_count(void);
int total_players(void);
void state_line(const Server *s, wchar_t *out, size_t cap);
const wchar_t *state_word(const Server *s);
void suggest_ports(int *game, int *db, const Server *except);
BOOL port_taken(int port, const Server *except);
BOOL valid_server_name(const wchar_t *name, wchar_t *why, size_t cap);
Server *add_server(const wchar_t *name, const wchar_t *world, int game_port, int reach);
void forget_server(Server *s, BOOL delete_files);
void start_job(Job *job);
void activity(const Server *s, const wchar_t *format, ...);
void read_tail(const wchar_t *file, DWORD max_bytes, BOOL game_log, wchar_t **text);
void format_log_line(const char *line, wchar_t *out, size_t cap);
void stop_all_now(void);
int close_by_ctrl_c(DWORD pid);
BOOL set_run_at_signin(BOOL on);
BOOL run_at_signin(void);
void apply_keep_awake(void);
void server_path(const Server *s, const wchar_t *leaf, wchar_t *out);
void primary_lan_ip(wchar_t *out, size_t cap);
BOOL set_game_folder(const wchar_t *folder);
BOOL shared_address(const wchar_t *ip);
const wchar_t *access_name(int access);

/* ui.c */
void ui_changed(Server *s);
void ui_log_line(Server *s, const wchar_t *line);
void ui_job_done(Job *job);

/* guide.c */
const char *guide_rtf(void);

#endif
