/* AC1ModServerTool's window: black, gold and silver. Your servers on the left; on the right their Overview, Players,
   Internet and Away mode pages, the Guide, and the page that makes a new server. Everything is painted here: the
   buttons, check boxes and lists are owner-drawn, and the window paints its own text into one buffer. */
#include "tool.h"
#include <windowsx.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <richedit.h>
#include <shlobj.h>
#include <commdlg.h>
#include <stdio.h>

#define C_BG RGB(8, 8, 10)
#define C_HEADER RGB(12, 12, 15)
#define C_PANEL RGB(19, 19, 23)
#define C_FIELD RGB(28, 28, 33)
#define C_LOG RGB(13, 13, 16)
#define C_EDGE RGB(56, 58, 64)
#define C_GOLD RGB(212, 169, 55)
#define C_GOLD_HI RGB(242, 206, 112)
#define C_GOLD_DK RGB(128, 97, 30)
#define C_SILVER RGB(196, 200, 208)
#define C_WHITE RGB(238, 239, 243)
#define C_DIM RGB(130, 134, 143)
#define C_RED RGB(222, 96, 80)

#define S(v) MulDiv((v), ui.dpi, 96)

static const wchar_t window_class[] = L"AC1ModServerToolWindow";

enum { P_OVERVIEW, P_PLAYERS, P_INTERNET, P_AWAY, P_GUIDE, P_NEW, P_ALL = -1 };
enum { TAB_COUNT = 5 };
static const wchar_t *const tab_names[TAB_COUNT] = { L"Overview", L"Players", L"Internet", L"Away mode", L"Guide" };

enum { K_EDIT = 1, K_PRIMARY, K_BUTTON, K_CHECK, K_RADIO, K_LIST, K_ACCOUNTS, K_LOG, K_RICH };

enum {
    ID_LIST = 100, ID_NEW, ID_REMOVE,
    ID_START, ID_RESTART, ID_STOP, ID_WORLD, ID_WELCOME, ID_PORT, ID_PERIP, ID_WARN, ID_AUTOACC, ID_WATCHDOG,
    ID_AUTOSTART, ID_SAVE, ID_LOG, ID_FOLDER, ID_FIRST,
    ID_REFRESH, ID_ACCOUNTS, ID_MAKE_ADMIN, ID_MAKE_PLAYER, ID_BAN, ID_UNBAN,
    ID_REACH_PC, ID_REACH_LAN, ID_REACH_NET, ID_FW_ALLOW, ID_FW_CHECK, ID_UPNP_OPEN, ID_UPNP_CLOSE, ID_PUBLIC, ID_COPY,
    ID_AWAKE, ID_SIGNIN, ID_TRAY, ID_DAILY, ID_HOUR, ID_KEEP, ID_DAILY_RESTART, ID_SAVE_NOW, ID_RESTORE, ID_SAVES,
    ID_GO_AWAY, ID_ACTIVITY,
    ID_GUIDE,
    ID_NEW_NAME, ID_NEW_WORLD, ID_NEW_PORT, ID_NEW_PC, ID_NEW_LAN, ID_NEW_NET, ID_NEW_BROWSE, ID_NEW_GAME, ID_NEW_CREATE,
    ID_NEW_CANCEL,
    ID_MENU_OPEN = 900, ID_MENU_START_ALL, ID_MENU_STOP_ALL, ID_MENU_EXIT
};

typedef struct Ctl {
    int id, page, kind, group;
    const wchar_t *text;
    HWND hwnd;
    RECT frame;
    BOOL checked, hover;
} Ctl;

static Ctl ctls[] = {
    { ID_LIST, P_ALL, K_LIST, 0, NULL },
    { ID_NEW, P_ALL, K_PRIMARY, 0, L"+   New server" },
    { ID_REMOVE, P_ALL, K_BUTTON, 0, L"Remove" },
    { ID_START, P_OVERVIEW, K_PRIMARY, 0, L"Start" },
    { ID_RESTART, P_OVERVIEW, K_BUTTON, 0, L"Restart" },
    { ID_STOP, P_OVERVIEW, K_BUTTON, 0, L"Stop" },
    { ID_WORLD, P_OVERVIEW, K_EDIT, 0, L"World name players see" },
    { ID_WELCOME, P_OVERVIEW, K_EDIT, 0, L"Welcome message" },
    { ID_PORT, P_OVERVIEW, K_EDIT, 0, L"Game port (UDP)" },
    { ID_PERIP, P_OVERVIEW, K_EDIT, 0, L"Players per address (0 = any)" },
    { ID_WARN, P_OVERVIEW, K_EDIT, 0, L"Warning before a stop (seconds)" },
    { ID_AUTOACC, P_OVERVIEW, K_CHECK, 0, L"Make an account when someone new signs in" },
    { ID_WATCHDOG, P_OVERVIEW, K_CHECK, 0, L"Start it again by itself if it stops" },
    { ID_AUTOSTART, P_OVERVIEW, K_CHECK, 0, L"Start it when AC1ModServerTool opens" },
    { ID_SAVE, P_OVERVIEW, K_PRIMARY, 0, L"Save settings" },
    { ID_LOG, P_OVERVIEW, K_LOG, 0, NULL },
    { ID_FOLDER, P_OVERVIEW, K_BUTTON, 0, L"Open folder" },
    { ID_FIRST, P_OVERVIEW, K_PRIMARY, 0, L"Make my first server" },
    { ID_REFRESH, P_PLAYERS, K_BUTTON, 0, L"Refresh" },
    { ID_ACCOUNTS, P_PLAYERS, K_ACCOUNTS, 0, NULL },
    { ID_MAKE_ADMIN, P_PLAYERS, K_BUTTON, 0, L"Make admin" },
    { ID_MAKE_PLAYER, P_PLAYERS, K_BUTTON, 0, L"Make normal player" },
    { ID_BAN, P_PLAYERS, K_BUTTON, 0, L"Ban" },
    { ID_UNBAN, P_PLAYERS, K_BUTTON, 0, L"Unban" },
    { ID_REACH_PC, P_INTERNET, K_RADIO, 1, L"This PC only" },
    { ID_REACH_LAN, P_INTERNET, K_RADIO, 1, L"My home network" },
    { ID_REACH_NET, P_INTERNET, K_RADIO, 1, L"The internet" },
    { ID_FW_ALLOW, P_INTERNET, K_PRIMARY, 0, L"Allow through the firewall" },
    { ID_FW_CHECK, P_INTERNET, K_BUTTON, 0, L"Check again" },
    { ID_UPNP_OPEN, P_INTERNET, K_PRIMARY, 0, L"Open the ports (UPnP)" },
    { ID_UPNP_CLOSE, P_INTERNET, K_BUTTON, 0, L"Close them" },
    { ID_PUBLIC, P_INTERNET, K_BUTTON, 0, L"Find my public address" },
    { ID_COPY, P_INTERNET, K_BUTTON, 0, L"Copy" },
    { ID_AWAKE, P_AWAY, K_CHECK, 0, L"Keep this PC awake while a server runs" },
    { ID_SIGNIN, P_AWAY, K_CHECK, 0, L"Start AC1ModServerTool when I sign in to Windows" },
    { ID_TRAY, P_AWAY, K_CHECK, 0, L"Keep running by the clock when I close the window" },
    { ID_DAILY, P_AWAY, K_CHECK, 0, L"Save players and characters every day" },
    { ID_HOUR, P_AWAY, K_EDIT, 0, NULL },
    { ID_KEEP, P_AWAY, K_EDIT, 0, NULL },
    { ID_DAILY_RESTART, P_AWAY, K_CHECK, 0, L"Restart the servers after the daily save" },
    { ID_SAVE_NOW, P_AWAY, K_BUTTON, 0, L"Save now" },
    { ID_RESTORE, P_AWAY, K_BUTTON, 0, L"Restore a save…" },
    { ID_SAVES, P_AWAY, K_BUTTON, 0, L"Open saves folder" },
    { ID_GO_AWAY, P_AWAY, K_PRIMARY, 0, L"Go away now" },
    { ID_ACTIVITY, P_AWAY, K_LOG, 0, NULL },
    { ID_GUIDE, P_GUIDE, K_RICH, 0, NULL },
    { ID_NEW_NAME, P_NEW, K_EDIT, 0, L"Server name (only you see it)" },
    { ID_NEW_WORLD, P_NEW, K_EDIT, 0, L"World name players see" },
    { ID_NEW_PORT, P_NEW, K_EDIT, 0, L"Game port (UDP)" },
    { ID_NEW_PC, P_NEW, K_RADIO, 2, L"This PC only" },
    { ID_NEW_LAN, P_NEW, K_RADIO, 2, L"My home network" },
    { ID_NEW_NET, P_NEW, K_RADIO, 2, L"The internet" },
    { ID_NEW_BROWSE, P_NEW, K_BUTTON, 0, L"Choose…" },
    { ID_NEW_GAME, P_NEW, K_BUTTON, 0, L"Choose…" },
    { ID_NEW_CREATE, P_NEW, K_PRIMARY, 0, L"Create server" },
    { ID_NEW_CANCEL, P_NEW, K_BUTTON, 0, L"Cancel" },
};

static struct {
    HWND w;
    int page, dpi, body_h;
    HFONT title, sub, h1, h2, body, bold, minor, mono, big, button;
    HBRUSH field_brush, log_brush, panel_brush;
    HICON icon_big, icon_small, icon_art;
    RECT header, side, content, tabs[TAB_COUNT], cards[4], address_box;
    int cx0, cx1, cy0, bottom, y_lower, x_right, y_save, y_sec[6];
    Server *selected;
    Account *accounts;
    int account_count;
    Server *accounts_for, *net_for;
    BOOL fw_ok, reach_changed;
    wchar_t form_note[NOTE_CAP], players_note[NOTE_CAP], away_note[NOTE_CAP], new_note[NOTE_CAP], seed[PATH_CAP];
    BOOL new_error;
    NOTIFYICONDATAW tray;
    UINT taskbar_created;
    BOOL balloon_shown, shot_mode, really_quit;
    int ticks, exit_code;
    /* --selftest */
    BOOL selftest;
    wchar_t test_name[NAME_CAP];
    int test_port, test_step;
    ULONGLONG test_since;
    BOOL test_seen_stop, test_job_ok;
    wchar_t test_job_message[600];
} ui;

/* ---------------------------------------------------------------- small helpers */

static Ctl *find(int id)
{
    for (size_t i = 0; i < ARRAYSIZE(ctls); ++i)
        if (ctls[i].id == id)
            return &ctls[i];
    return NULL;
}

static HWND item(int id)
{
    Ctl *c = find(id);
    return c ? c->hwnd : NULL;
}

static void enable(int id, BOOL on)
{
    HWND h = item(id);
    if (h && (IsWindowEnabled(h) != 0) != (on != 0))
        EnableWindow(h, on);
}

static void set_check(int id, BOOL on)
{
    Ctl *c = find(id);
    if (c && c->checked != on) {
        c->checked = on;
        InvalidateRect(c->hwnd, NULL, FALSE);
    }
}

static BOOL checked(int id)
{
    Ctl *c = find(id);
    return c && c->checked;
}

static void set_text(int id, const wchar_t *text) { SetWindowTextW(item(id), text); }

static void set_number(int id, int value)
{
    wchar_t text[16];
    StringCchPrintfW(text, ARRAYSIZE(text), L"%d", value);
    set_text(id, text);
}

static void get_text(int id, wchar_t *out, int cap)
{
    GetWindowTextW(item(id), out, cap);
    /* trim spaces */
    size_t len = wcslen(out);
    while (len && out[len - 1] == L' ')
        out[--len] = L'\0';
    size_t lead = 0;
    while (out[lead] == L' ')
        ++lead;
    if (lead)
        memmove(out, out + lead, (len - lead + 1) * sizeof(wchar_t));
}

static int get_number(int id, BOOL *ok)
{
    wchar_t text[24], *end;
    get_text(id, text, ARRAYSIZE(text));
    long v = wcstol(text, &end, 10);
    *ok = *text && !*end;
    return (int)v;
}

static RECT R(int x, int y, int w, int h)
{
    RECT r = { x, y, x + w, y + h };
    return r;
}

static void fill(HDC dc, RECT r, COLORREF c)
{
    SetDCBrushColor(dc, c);
    FillRect(dc, &r, GetStockObject(DC_BRUSH));
}

static void box(HDC dc, RECT r, COLORREF inside, COLORREF edge, int radius)
{
    SelectObject(dc, GetStockObject(DC_BRUSH));
    SelectObject(dc, GetStockObject(DC_PEN));
    SetDCBrushColor(dc, inside);
    SetDCPenColor(dc, edge);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, radius, radius);
}

static int text(HDC dc, HFONT font, COLORREF color, RECT r, const wchar_t *s, UINT flags)
{
    SelectObject(dc, font);
    SetTextColor(dc, color);
    SetBkMode(dc, TRANSPARENT);
    return DrawTextW(dc, s, -1, &r, flags | DT_NOPREFIX);
}

static int width_of(HDC dc, HFONT font, const wchar_t *s)
{
    SIZE size = { 0 };
    SelectObject(dc, font);
    GetTextExtentPoint32W(dc, s, (int)wcslen(s), &size);
    return size.cx;
}

static void heading(HDC dc, int x, int y, const wchar_t *s)
{
    SetTextCharacterExtra(dc, S(2));
    text(dc, ui.h2, C_GOLD, R(x, y, S(700), S(20)), s, DT_SINGLELINE | DT_LEFT | DT_VCENTER);
    SetTextCharacterExtra(dc, 0);
}

static int para(HDC dc, int x, int y, int w, const wchar_t *s, COLORREF color, HFONT font)
{
    RECT r = R(x, y, w, S(400));
    return text(dc, font ? font : ui.body, color, r, s, DT_WORDBREAK | DT_LEFT);
}

static void gold_rule(HDC dc, int x0, int x1, int y, int thick)
{
    TRIVERTEX v[4] = {
        { x0, y, 0x0800, 0x0800, 0x0A00, 0 }, { (x0 + x1) / 2, y + thick, 0xD400, 0xA900, 0x3700, 0 },
        { (x0 + x1) / 2, y, 0xD400, 0xA900, 0x3700, 0 }, { x1, y + thick, 0x0800, 0x0800, 0x0A00, 0 } };
    GRADIENT_RECT rects[2] = { { 0, 1 }, { 2, 3 } };
    GradientFill(dc, v, 4, rects, 2, GRADIENT_FILL_RECT_H);
}

static int index_of(const Server *s)
{
    for (int i = 0; i < g.count; ++i)
        if (g.servers[i] == s)
            return i;
    return -1;
}

static void connect_address(const Server *s, wchar_t *out, size_t cap)
{
    if (s->reach == REACH_PC)
        StringCchCopyW(out, cap, L"127.0.0.1");
    else if (s->reach == REACH_INTERNET && *g.public_ip)
        StringCchCopyW(out, cap, g.public_ip);
    else if (*g.lan_ip)
        StringCchCopyW(out, cap, g.lan_ip);
    else
        StringCchCopyW(out, cap, L"this PC");
}

/* ---------------------------------------------------------------- fonts and layout */

static HFONT make_font(const wchar_t *face, int px, int weight)
{
    return CreateFontW(-S(px), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
}

static void make_fonts(void)
{
    HFONT *all[] = { &ui.title, &ui.sub, &ui.h1, &ui.h2, &ui.body, &ui.bold, &ui.minor, &ui.mono, &ui.big, &ui.button };
    for (size_t i = 0; i < ARRAYSIZE(all); ++i)
        if (*all[i]) {
            DeleteObject(*all[i]);
            *all[i] = NULL;
        }
    ui.title = make_font(L"Palatino Linotype", 29, FW_BOLD);
    ui.sub = make_font(L"Segoe UI", 13, FW_NORMAL);
    ui.h1 = make_font(L"Segoe UI", 25, FW_SEMIBOLD);
    ui.h2 = make_font(L"Segoe UI", 12, FW_BOLD);
    ui.body = make_font(L"Segoe UI", 15, FW_NORMAL);
    ui.bold = make_font(L"Segoe UI", 15, FW_SEMIBOLD);
    ui.minor = make_font(L"Segoe UI", 12, FW_NORMAL);
    ui.mono = make_font(L"Consolas", 13, FW_NORMAL);
    ui.big = make_font(L"Segoe UI", 21, FW_SEMIBOLD);
    ui.button = make_font(L"Segoe UI", 14, FW_SEMIBOLD);
    HDC dc = GetDC(ui.w);
    TEXTMETRICW tm;
    SelectObject(dc, ui.body);
    GetTextMetricsW(dc, &tm);
    ui.body_h = tm.tmHeight;
    ReleaseDC(ui.w, dc);
    for (size_t i = 0; i < ARRAYSIZE(ctls); ++i) {
        HFONT f = ctls[i].kind == K_LOG ? ui.mono : ctls[i].kind == K_EDIT ? ui.body : ui.button;
        /* the Guide keeps its own fonts: a font sent to rich text resets all of its formatting */
        if (ctls[i].hwnd && ctls[i].kind != K_RICH)
            SendMessageW(ctls[i].hwnd, WM_SETFONT, (WPARAM)f, FALSE);
    }
    if (item(ID_LIST)) {
        SendMessageW(item(ID_LIST), LB_SETITEMHEIGHT, 0, S(62));
        SendMessageW(item(ID_ACCOUNTS), LB_SETITEMHEIGHT, 0, S(32));
    }
}

static void place(int id, int x, int y, int w, int h)
{
    Ctl *c = find(id);
    if (!c)
        return;
    c->frame = R(x, y, w, h);
    MoveWindow(c->hwnd, x, y, w, h, FALSE);
}

/* An edit field with its label above: y is the label's top. */
static void place_field(int id, int x, int y, int w)
{
    Ctl *c = find(id);
    int h = S(34);
    c->frame = R(x, y + S(21), w, h);
    MoveWindow(c->hwnd, x + S(10), c->frame.top + (h - ui.body_h) / 2, w - S(20), ui.body_h, FALSE);
}

/* An edit field in a line of text: y is its box's top. */
static void place_inline(int id, int x, int y, int w)
{
    Ctl *c = find(id);
    int h = S(30);
    c->frame = R(x, y, w, h);
    MoveWindow(c->hwnd, x + S(8), y + (h - ui.body_h) / 2, w - S(16), ui.body_h, FALSE);
}

static void layout(void)
{
    if (!ui.w)
        return;
    RECT client;
    GetClientRect(ui.w, &client);
    int W = client.right, H = client.bottom;
    ui.header = R(0, 0, W, S(80));
    ui.side = R(S(18), S(98), S(278), H - S(98) - S(18));
    int mx = ui.side.right + S(18);
    HDC dc = GetDC(ui.w);
    for (int i = 0, x = mx; i < TAB_COUNT; ++i) {
        int w = width_of(dc, ui.bold, tab_names[i]) + S(40);
        ui.tabs[i] = R(x, S(98), w, S(38));
        x += w + S(4);
    }
    ReleaseDC(ui.w, dc);
    ui.content = R(mx, S(142), W - mx - S(18), H - S(142) - S(18));
    ui.cx0 = ui.content.left + S(26);
    ui.cx1 = ui.content.right - S(26);
    ui.cy0 = ui.content.top + S(22);
    ui.bottom = ui.content.bottom - S(22);
    int cx0 = ui.cx0, cx1 = ui.cx1, cy0 = ui.cy0, sw = ui.side.right - ui.side.left;

    place(ID_LIST, ui.side.left + S(8), ui.side.top + S(46), sw - S(16), ui.side.bottom - S(118) - (ui.side.top + S(46)));
    place(ID_NEW, ui.side.left + S(16), ui.side.bottom - S(106), sw - S(32), S(42));
    place(ID_REMOVE, ui.side.left + S(16), ui.side.bottom - S(54), sw - S(32), S(36));

    /* Overview */
    int bw = S(106), bh = S(40);
    place(ID_STOP, cx1 - bw, cy0, bw, bh);
    place(ID_RESTART, cx1 - 2 * bw - S(10), cy0, bw, bh);
    place(ID_START, cx1 - 3 * bw - S(20), cy0, bw, bh);
    int card_y = cy0 + S(78), cw = (cx1 - cx0 - 3 * S(14)) / 4;
    for (int i = 0; i < 4; ++i)
        ui.cards[i] = R(cx0 + i * (cw + S(14)), card_y, cw, S(82));
    ui.y_lower = card_y + S(82) + S(26);
    int lw = S(350), fy = ui.y_lower + S(30);
    place_field(ID_WORLD, cx0, fy, lw);
    fy += S(64);
    place_field(ID_WELCOME, cx0, fy, lw);
    fy += S(64);
    place_field(ID_PORT, cx0, fy, S(165));
    place_field(ID_PERIP, cx0 + S(185), fy, S(165));
    fy += S(64);
    place_field(ID_WARN, cx0, fy, S(165));
    fy += S(68);
    place(ID_AUTOACC, cx0, fy, lw, S(26));
    place(ID_WATCHDOG, cx0, fy + S(30), lw, S(26));
    place(ID_AUTOSTART, cx0, fy + S(60), lw, S(26));
    ui.y_save = fy + S(98);
    place(ID_SAVE, cx0, ui.y_save, S(150), S(40));
    ui.x_right = cx0 + lw + S(30);
    place(ID_FOLDER, cx1 - S(124), ui.y_lower - S(6), S(124), S(30));
    place(ID_LOG, ui.x_right, ui.y_lower + S(32), cx1 - ui.x_right, ui.bottom - ui.y_lower - S(32));
    place(ID_FIRST, cx0, cy0 + S(170), S(260), S(46));

    /* Players */
    place(ID_REFRESH, cx1 - S(124), cy0 - S(4), S(124), S(32));
    int list_top = cy0 + S(96), by = ui.bottom - S(40);
    place(ID_ACCOUNTS, cx0, list_top, cx1 - cx0, by - S(18) - list_top);
    place(ID_MAKE_ADMIN, cx0, by, S(130), S(40));
    place(ID_MAKE_PLAYER, cx0 + S(140), by, S(180), S(40));
    place(ID_BAN, cx0 + S(330), by, S(96), S(40));
    place(ID_UNBAN, cx0 + S(436), by, S(96), S(40));

    /* Internet */
    ui.y_sec[0] = cy0;
    for (int i = 0; i < 3; ++i)
        place(ID_REACH_PC + i, cx0, cy0 + S(30) + i * S(30), S(230), S(26));
    ui.y_sec[1] = cy0 + S(140);
    place(ID_FW_ALLOW, cx0, ui.y_sec[1] + S(56), S(240), S(40));
    place(ID_FW_CHECK, cx0 + S(250), ui.y_sec[1] + S(56), S(140), S(40));
    ui.y_sec[2] = ui.y_sec[1] + S(116);
    place(ID_UPNP_OPEN, cx0, ui.y_sec[2] + S(56), S(240), S(40));
    place(ID_UPNP_CLOSE, cx0 + S(250), ui.y_sec[2] + S(56), S(140), S(40));
    ui.y_sec[3] = ui.y_sec[2] + S(152);
    place(ID_PUBLIC, cx0, ui.y_sec[3] + S(28), S(240), S(38));
    ui.address_box = R(cx0, ui.y_sec[3] + S(78), cx1 - cx0, S(72));
    place(ID_COPY, cx1 - S(112), ui.address_box.top + S(19), S(96), S(34));

    /* Away mode */
    int ay = cy0 + S(32);
    place(ID_AWAKE, cx0, ay, S(470), S(26));
    place(ID_SIGNIN, cx0, ay + S(34), S(470), S(26));
    place(ID_TRAY, cx0, ay + S(68), S(470), S(26));
    place(ID_DAILY, cx0, ay + S(102), S(470), S(26));
    ui.y_sec[4] = ay + S(136);
    place_inline(ID_HOUR, cx0 + S(56), ui.y_sec[4], S(58));
    place_inline(ID_KEEP, cx0 + S(254), ui.y_sec[4], S(58));
    place(ID_DAILY_RESTART, cx0, ay + S(178), S(470), S(26));
    int saves_y = ay + S(250);
    place(ID_SAVE_NOW, cx0, saves_y, S(120), S(38));
    place(ID_RESTORE, cx0 + S(130), saves_y, S(160), S(38));
    place(ID_SAVES, cx0 + S(300), saves_y, S(170), S(38));
    ui.y_sec[5] = saves_y + S(66);
    place(ID_GO_AWAY, cx0, ui.y_sec[5], S(170), S(42));
    int away_right = cx0 + S(500);
    place(ID_ACTIVITY, away_right, cy0 + S(32), cx1 - away_right, ui.bottom - cy0 - S(32));

    /* Guide */
    place(ID_GUIDE, ui.content.left + S(8), ui.content.top + S(8), ui.content.right - ui.content.left - S(16),
          ui.content.bottom - ui.content.top - S(16));
    RECT inner;
    GetClientRect(item(ID_GUIDE), &inner);
    InflateRect(&inner, -S(26), -S(14));
    SendMessageW(item(ID_GUIDE), EM_SETRECT, 0, (LPARAM)&inner);

    /* New server */
    int ny = cy0 + S(96);
    place_field(ID_NEW_NAME, cx0, ny, S(380));
    place_field(ID_NEW_WORLD, cx0, ny + S(64), S(380));
    place_field(ID_NEW_PORT, cx0, ny + S(128), S(165));
    int ry = ny + S(196);
    for (int i = 0; i < 3; ++i)
        place(ID_NEW_PC + i, cx0, ry + S(30) + i * S(30), S(230), S(26));
    int wy = ry + S(128), gy = wy + S(74);
    place(ID_NEW_BROWSE, cx1 - S(130), wy + S(22), S(130), S(34));
    place(ID_NEW_GAME, cx1 - S(130), gy + S(22), S(130), S(34));
    place(ID_NEW_CREATE, cx0, gy + S(84), S(180), S(44));
    place(ID_NEW_CANCEL, cx0 + S(190), gy + S(84), S(120), S(44));

    /* what shows */
    BOOL any = g.count > 0;
    for (size_t i = 0; i < ARRAYSIZE(ctls); ++i) {
        Ctl *c = &ctls[i];
        BOOL show = c->page == P_ALL || c->page == ui.page;
        if (c->page == P_OVERVIEW)
            show = show && (c->id == ID_FIRST ? !any : any);
        if (c->page == P_PLAYERS || c->page == P_INTERNET)
            show = show && ui.selected;
        ShowWindow(c->hwnd, show ? SW_SHOWNA : SW_HIDE);
    }
    InvalidateRect(ui.w, NULL, FALSE);
}

/* ---------------------------------------------------------------- filling in */

static void refresh_list(void)
{
    HWND list = item(ID_LIST);
    SendMessageW(list, WM_SETREDRAW, FALSE, 0);
    SendMessageW(list, LB_RESETCONTENT, 0, 0);
    for (int i = 0; i < g.count; ++i)
        SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)i);
    int at = index_of(ui.selected);
    SendMessageW(list, LB_SETCURSEL, (WPARAM)at, 0);
    SendMessageW(list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(list, NULL, TRUE);
}

static void refresh_accounts(void)
{
    HWND list = item(ID_ACCOUNTS);
    SendMessageW(list, LB_RESETCONTENT, 0, 0);
    if (ui.accounts_for == ui.selected)
        for (int i = 0; i < ui.account_count; ++i)
            SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)i);
}

static void load_log(void)
{
    wchar_t path[PATH_CAP], *text_ = NULL;
    if (ui.selected) {
        server_path(ui.selected, L"logs\\game.log", path);
        read_tail(path, 96 * 1024, TRUE, &text_);
    }
    SetWindowTextW(item(ID_LOG), text_ ? text_ : (ui.selected ? L"The server's log shows here while it runs.\r\n" : L""));
    free(text_);
    int len = GetWindowTextLengthW(item(ID_LOG));
    SendMessageW(item(ID_LOG), EM_SETSEL, (WPARAM)len, len);
    SendMessageW(item(ID_LOG), EM_SCROLLCARET, 0, 0);
    SendMessageW(item(ID_LOG), WM_VSCROLL, SB_BOTTOM, 0);
}

static void load_activity(void)
{
    wchar_t *text_ = NULL;
    read_tail(g.activity_file, 64 * 1024, FALSE, &text_);
    SetWindowTextW(item(ID_ACTIVITY), text_ ? text_ : L"What your servers do shows here: starts, stops, players "
                                                      L"signing in and out, saves and restarts.\r\n");
    free(text_);
    int len = GetWindowTextLengthW(item(ID_ACTIVITY));
    SendMessageW(item(ID_ACTIVITY), EM_SETSEL, (WPARAM)len, len);
    SendMessageW(item(ID_ACTIVITY), EM_SCROLLCARET, 0, 0);
}

static void append(HWND edit, const wchar_t *line)
{
    int len = GetWindowTextLengthW(edit);
    if (len > 400000) {
        SendMessageW(edit, EM_SETSEL, 0, len / 2);
        SendMessageW(edit, EM_REPLACESEL, FALSE, (LPARAM)L"");
        len = GetWindowTextLengthW(edit);
    }
    SendMessageW(edit, EM_SETSEL, (WPARAM)len, len);
    SendMessageW(edit, EM_REPLACESEL, FALSE, (LPARAM)line);
    SendMessageW(edit, EM_REPLACESEL, FALSE, (LPARAM)L"\r\n");
    SendMessageW(edit, WM_VSCROLL, SB_BOTTOM, 0);
}

static void load_form(void)
{
    Server *s = ui.selected;
    if (!s)
        return;
    set_text(ID_WORLD, s->world_name);
    set_text(ID_WELCOME, s->welcome);
    set_number(ID_PORT, s->game_port);
    set_number(ID_PERIP, s->per_ip);
    set_number(ID_WARN, s->warn_seconds);
    set_check(ID_AUTOACC, s->auto_accounts);
    set_check(ID_WATCHDOG, s->watchdog);
    set_check(ID_AUTOSTART, s->autostart);
    for (int i = 0; i < 3; ++i)
        set_check(ID_REACH_PC + i, s->reach == i);
    ui.form_note[0] = L'\0';
    ui.reach_changed = FALSE;
}

static void update_tray_tip(void)
{
    if (!ui.tray.cbSize)
        return;
    int running = running_count(), players = total_players();
    if (running)
        StringCchPrintfW(ui.tray.szTip, ARRAYSIZE(ui.tray.szTip), L"AC1ModServerTool · %d running · %d player%ls",
                         running, players, players == 1 ? L"" : L"s");
    else
        StringCchCopyW(ui.tray.szTip, ARRAYSIZE(ui.tray.szTip), L"AC1ModServerTool · no server running");
    ui.tray.uFlags = NIF_TIP | NIF_SHOWTIP;
    Shell_NotifyIconW(NIM_MODIFY, &ui.tray);
}

static void update_controls(void)
{
    Server *s = ui.selected;
    BOOL editable = s && s->ready && s->state != ST_CREATING && !s->busy;
    BOOL db = s && (s->state == ST_ONLINE || s->state == ST_GAME_STARTING);
    enable(ID_NEW, g.count < MAX_SERVERS);
    enable(ID_REMOVE, s && !s->busy && !is_running(s) && !database_alive(s) && s->state != ST_CREATING);
    enable(ID_START, s && can_start(s));
    set_text(ID_START, s && s->state == ST_WAITING ? L"Start now" : L"Start");
    enable(ID_STOP, s && can_stop(s));
    enable(ID_RESTART, s && s->state == ST_ONLINE);
    static const int form[] = { ID_WORLD, ID_WELCOME, ID_PORT, ID_PERIP, ID_WARN, ID_AUTOACC, ID_WATCHDOG,
                                ID_AUTOSTART, ID_SAVE, ID_REACH_PC, ID_REACH_LAN, ID_REACH_NET };
    for (size_t i = 0; i < ARRAYSIZE(form); ++i)
        enable(form[i], editable);
    enable(ID_FOLDER, s != NULL);
    int pick = (int)SendMessageW(item(ID_ACCOUNTS), LB_GETCURSEL, 0, 0);
    BOOL picked = db && !g.accounts_busy && pick >= 0 && pick < ui.account_count && ui.accounts_for == s;
    enable(ID_REFRESH, db && !g.accounts_busy);
    enable(ID_MAKE_ADMIN, picked);
    enable(ID_MAKE_PLAYER, picked);
    enable(ID_BAN, picked);
    enable(ID_UNBAN, picked);
    BOOL net = s && s->ready && !g.net_busy;
    enable(ID_FW_ALLOW, net);
    enable(ID_FW_CHECK, net);
    enable(ID_UPNP_OPEN, net && *g.lan_ip);
    enable(ID_UPNP_CLOSE, net);
    enable(ID_PUBLIC, !g.net_busy);
    enable(ID_COPY, s != NULL);
    enable(ID_SAVE_NOW, s && s->state == ST_ONLINE && !s->busy);
    enable(ID_RESTORE, s && s->ready && !s->busy && (s->state == ST_STOPPED || s->state == ST_FAILED));
    enable(ID_SAVES, s != NULL);
    enable(ID_HOUR, g.daily_backup);
    enable(ID_KEEP, TRUE);
    enable(ID_DAILY_RESTART, g.daily_backup);
    enable(ID_NEW_CREATE, g.package_ok && g.game_ok && g.count < MAX_SERVERS);
    update_tray_tip();
}

static void show_page(int page);

static void select_server(Server *s)
{
    if (ui.selected != s) {
        ui.selected = s;
        ui.net_for = NULL;
        g.firewall_note[0] = g.router_note[0] = g.address_note[0] = g.router_ip[0] = L'\0';
        ui.players_note[0] = L'\0';
    }
    SendMessageW(item(ID_LIST), LB_SETCURSEL, (WPARAM)index_of(s), 0);
    load_form();
    load_log();
    refresh_accounts();
    if (ui.page == P_PLAYERS || ui.page == P_INTERNET)
        show_page(ui.page);
    else
        layout();
    update_controls();
}

static void start_simple_job(JobKind kind, Server *s)
{
    Job *job = calloc(1, sizeof(*job));
    if (!job)
        return;
    job->kind = kind;
    job->server = s;
    job->port = s ? s->game_port : 0;
    start_job(job);
    update_controls();
    InvalidateRect(ui.w, NULL, FALSE);
}

static void show_page(int page)
{
    ui.page = page;
    Server *s = ui.selected;
    if (page == P_PLAYERS && s && s->state == ST_ONLINE && !g.accounts_busy) {
        ui.players_note[0] = L'\0';
        start_simple_job(JOB_ACCOUNTS, s);
    }
    if (page == P_INTERNET) {
        primary_lan_ip(g.lan_ip, ARRAYSIZE(g.lan_ip));
        if (s && s->ready && ui.net_for != s && !g.net_busy) {
            ui.net_for = s;
            start_simple_job(JOB_FIREWALL_CHECK, s);
        }
    }
    if (page == P_AWAY)
        load_activity();
    layout();
    update_controls();
}

static void show_new_page(void)
{
    wchar_t name[NAME_CAP], why[160];
    StringCchCopyW(name, NAME_CAP, L"My Server");
    for (int n = 2; !valid_server_name(name, why, ARRAYSIZE(why)) && n < 100; ++n)
        StringCchPrintfW(name, NAME_CAP, L"My Server %d", n);
    set_text(ID_NEW_NAME, name);
    set_text(ID_NEW_WORLD, L"Dereth");
    int game, db;
    suggest_ports(&game, &db, NULL);
    set_number(ID_NEW_PORT, game);
    set_check(ID_NEW_PC, FALSE);
    set_check(ID_NEW_LAN, TRUE);
    set_check(ID_NEW_NET, FALSE);
    StringCchCopyW(ui.seed, PATH_CAP, g.seed);
    ui.new_note[0] = L'\0';
    ui.new_error = FALSE;
    show_page(P_NEW);
    SetFocus(item(ID_NEW_NAME));
    SendMessageW(item(ID_NEW_NAME), EM_SETSEL, 0, -1);
}

/* ---------------------------------------------------------------- painting */

static void paint_cards(HDC dc, Server *s)
{
    static const wchar_t *const labels[4] = { L"STATUS", L"PLAYERS ONLINE", L"UP FOR", L"PLAYERS CONNECT TO" };
    wchar_t values[4][96];
    StringCchCopyW(values[0], 96, s->state == ST_ONLINE ? L"Online" : s->state == ST_STOPPED ? L"Stopped" :
                   s->state == ST_FAILED ? L"Stopped" : s->state == ST_WAITING ? L"Restarting" :
                   s->state == ST_CREATING ? L"Setting up" : s->state == ST_BROKEN ? L"Not finished" :
                   (s->state == ST_STOPPING_GAME || s->state == ST_STOPPING_DB) ? L"Stopping" : L"Starting");
    StringCchPrintfW(values[1], 96, L"%d", s->state == ST_ONLINE ? s->players : 0);
    if (s->state == ST_ONLINE) {
        ULONGLONG up = (GetTickCount64() - s->online_since) / 60000;
        if (up >= 1440)
            StringCchPrintfW(values[2], 96, L"%llu d %llu h", up / 1440, up / 60 % 24);
        else
            StringCchPrintfW(values[2], 96, L"%llu h %02llu m", up / 60, up % 60);
    } else {
        StringCchCopyW(values[2], 96, L"—");
    }
    wchar_t address[64];
    connect_address(s, address, ARRAYSIZE(address));
    StringCchPrintfW(values[3], 96, L"%ls : %d", address, s->game_port);
    for (int i = 0; i < 4; ++i) {
        RECT r = ui.cards[i];
        box(dc, r, C_FIELD, C_EDGE, S(12));
        SetTextCharacterExtra(dc, S(1));
        text(dc, ui.minor, C_DIM, R(r.left + S(16), r.top + S(12), r.right - r.left - S(24), S(18)), labels[i],
             DT_SINGLELINE | DT_END_ELLIPSIS);
        SetTextCharacterExtra(dc, 0);
        COLORREF color = i == 0 ? (s->state == ST_ONLINE ? C_GOLD : s->state == ST_FAILED || s->state == ST_BROKEN
                                   ? C_RED : C_SILVER) : C_WHITE;
        text(dc, i == 3 ? ui.bold : ui.big, color, R(r.left + S(16), r.top + S(34), r.right - r.left - S(24), S(36)),
             values[i], DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    }
}

static void paint_overview(HDC dc)
{
    int cx0 = ui.cx0, cx1 = ui.cx1, cy0 = ui.cy0;
    Server *s = ui.selected;
    if (!s) {
        text(dc, ui.h1, C_WHITE, R(cx0, cy0 + S(8), cx1 - cx0, S(40)), L"Make your first server", DT_SINGLELINE);
        para(dc, cx0, cy0 + S(60), S(680),
             L"AC1ModServerTool copies the AC1999 server program, gives it a private database and loads the 1999 "
             L"world of Dereth into it. Then you start it, and players join it with AC1Mod. Making one takes about a "
             L"minute and about 500 MB of disk space.", C_SILVER, NULL);
        if (!g.package_ok)
            para(dc, cx0, cy0 + S(236), S(680), g.package_problem, C_RED, NULL);
        para(dc, cx0, cy0 + S(290), S(680), L"New to hosting? The Guide tab walks you through it, step by step, and "
             L"shows how to keep your server running while you are away from the keyboard.", C_DIM, NULL);
        return;
    }
    text(dc, ui.h1, C_WHITE, R(cx0, cy0 - S(2), S(520), S(40)), s->name, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    int nw = width_of(dc, ui.h1, s->name);
    if (nw > S(520))
        nw = S(520);
    const wchar_t *word = state_word(s);
    SetTextCharacterExtra(dc, S(1));
    int chip_w = width_of(dc, ui.h2, word) + S(24);
    RECT chip = R(cx0 + nw + S(16), cy0 + S(7), chip_w, S(24));
    BOOL online = s->state == ST_ONLINE;
    box(dc, chip, online ? C_GOLD : C_FIELD, online ? C_GOLD_HI : (s->state == ST_FAILED || s->state == ST_BROKEN)
        ? C_RED : C_GOLD_DK, S(12));
    text(dc, ui.h2, online ? RGB(20, 16, 6) : C_GOLD, chip, word, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
    SetTextCharacterExtra(dc, 0);
    wchar_t line[NOTE_CAP + 120];
    StringCchPrintfW(line, ARRAYSIZE(line), L"%ls   ·   %ls", s->world_name, s->note);
    text(dc, ui.body, (s->state == ST_FAILED || s->state == ST_BROKEN) ? C_RED : C_DIM,
         R(cx0, cy0 + S(44), cx1 - cx0, S(24)), line, DT_SINGLELINE | DT_END_ELLIPSIS);
    paint_cards(dc, s);
    heading(dc, cx0, ui.y_lower, L"SETTINGS");
    heading(dc, ui.x_right, ui.y_lower, L"LIVE LOG");
    if (*ui.form_note)
        para(dc, cx0 + S(164), ui.y_save, S(350) - S(164), ui.form_note, C_SILVER, ui.minor);
}

static const int account_columns[5] = { 0, 34, 52, 68, 84 };

static void paint_players(HDC dc)
{
    int cx0 = ui.cx0, cx1 = ui.cx1, cy0 = ui.cy0;
    Server *s = ui.selected;
    if (!s) {
        para(dc, cx0, cy0, S(600), L"Make a server first.", C_SILVER, NULL);
        return;
    }
    heading(dc, cx0, cy0, L"ACCOUNTS");
    wchar_t line[1600] = L"";
    if (s->state != ST_ONLINE) {
        StringCchCopyW(line, ARRAYSIZE(line), L"Start the server to see who is online and to change accounts.");
    } else if (!s->players) {
        StringCchCopyW(line, ARRAYSIZE(line), L"Nobody is signed in right now.");
    } else {
        StringCchCopyW(line, ARRAYSIZE(line), L"Online now:  ");
        BOOL first = TRUE;
        for (int i = 0; i < MAX_ONLINE; ++i)
            if (s->online[i][0]) {
                if (!first)
                    StringCchCatW(line, ARRAYSIZE(line), L",  ");
                StringCchCatW(line, ARRAYSIZE(line), s->online[i]);
                first = FALSE;
            }
    }
    text(dc, ui.body, C_SILVER, R(cx0, cy0 + S(30), cx1 - cx0 - S(140), S(24)), line, DT_SINGLELINE | DT_END_ELLIPSIS);
    RECT head = R(cx0, cy0 + S(66), cx1 - cx0, S(28));
    fill(dc, head, C_FIELD);
    static const wchar_t *const names[5] = { L"ACCOUNT", L"LEVEL", L"CHARACTERS", L"MADE ON", L"NOW" };
    int w = cx1 - cx0;
    SetTextCharacterExtra(dc, S(1));
    for (int i = 0; i < 5; ++i)
        text(dc, ui.minor, C_DIM, R(cx0 + S(14) + w * account_columns[i] / 100, head.top, S(200), S(28)), names[i],
             DT_SINGLELINE | DT_VCENTER);
    SetTextCharacterExtra(dc, 0);
    const wchar_t *note = *ui.players_note ? ui.players_note
        : L"Pick an account to change it. Changes apply the next time that player signs in.";
    para(dc, cx0 + S(548), ui.bottom - S(40), cx1 - cx0 - S(548), note, C_DIM, ui.minor);
}

static void paint_internet(HDC dc)
{
    int cx0 = ui.cx0, cx1 = ui.cx1, cy0 = ui.cy0;
    Server *s = ui.selected;
    if (!s) {
        para(dc, cx0, cy0, S(600), L"Make a server first.", C_SILVER, NULL);
        return;
    }
    wchar_t buf[900];
    heading(dc, cx0, cy0, L"WHO CAN JOIN");
    static const wchar_t *const reach_text[3] = {
        L"Just you, to try it out. Nobody else can reach it.",
        L"Players on the same Wi-Fi or router as this PC.",
        L"Friends anywhere. Do steps 1, 2 and 3 below." };
    for (int i = 0; i < 3; ++i)
        text(dc, ui.body, C_DIM, R(cx0 + S(240), cy0 + S(30) + i * S(30), cx1 - cx0 - S(240), S(26)), reach_text[i],
             DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    if (ui.reach_changed && is_running(s))
        text(dc, ui.minor, C_GOLD, R(cx0, cy0 + S(118), cx1 - cx0, S(18)),
             L"Saved. Restart the server (Overview) for this to take effect.", DT_SINGLELINE);

    int y = ui.y_sec[1];
    heading(dc, cx0, y, s->reach == REACH_PC ? L"1   WINDOWS FIREWALL   (not needed for This PC only)" : L"1   WINDOWS FIREWALL");
    text(dc, ui.body, ui.fw_ok ? C_GOLD : C_SILVER, R(cx0, y + S(26), cx1 - cx0, S(24)),
         *g.firewall_note ? g.firewall_note : L"Checking…", DT_SINGLELINE | DT_END_ELLIPSIS);

    y = ui.y_sec[2];
    heading(dc, cx0, y, s->reach != REACH_INTERNET ? L"2   YOUR ROUTER   (only for The internet)" : L"2   YOUR ROUTER");
    StringCchPrintfW(buf, ARRAYSIZE(buf), L"Your router must send UDP ports %d and %d to this PC.", s->game_port,
                     s->game_port + 1);
    text(dc, ui.body, C_SILVER, R(cx0, y + S(26), cx1 - cx0, S(24)), *g.router_note ? g.router_note : buf,
         DT_SINGLELINE | DT_END_ELLIPSIS);
    StringCchPrintfW(buf, ARRAYSIZE(buf), L"By hand: open your router's page (often 192.168.1.1 or 192.168.0.1), "
                     L"find Port Forwarding, and send UDP ports %d to %d to %ls. Give this PC a fixed address there "
                     L"too, so the rule keeps working.", s->game_port, s->game_port + 1, *g.lan_ip ? g.lan_ip : L"this PC");
    para(dc, cx0, y + S(102), cx1 - cx0, buf, C_DIM, ui.minor);

    y = ui.y_sec[3];
    heading(dc, cx0, y, L"3   TELL YOUR PLAYERS");
    if (*g.public_ip && s->reach == REACH_INTERNET) {
        StringCchPrintfW(buf, ARRAYSIZE(buf), L"Your public address is %ls.", g.public_ip);
        text(dc, ui.body, C_SILVER, R(cx0 + S(254), y + S(28), cx1 - cx0 - S(254), S(38)), buf,
             DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    } else if (*g.address_note) {
        text(dc, ui.body, C_RED, R(cx0 + S(254), y + S(28), cx1 - cx0 - S(254), S(38)), g.address_note,
             DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    }
    RECT b = ui.address_box;
    box(dc, b, RGB(22, 19, 12), C_GOLD, S(14));
    wchar_t address[64];
    connect_address(s, address, ARRAYSIZE(address));
    SetTextCharacterExtra(dc, S(1));
    text(dc, ui.minor, C_DIM, R(b.left + S(20), b.top + S(10), b.right - b.left - S(150), S(18)),
         s->reach == REACH_LAN ? L"IN AC1MOD:   WORLD  ›  JOIN A LAN GAME   (OR CUSTOM SERVER)"
                               : L"IN AC1MOD:   WORLD  ›  CUSTOM SERVER", DT_SINGLELINE);
    SetTextCharacterExtra(dc, 0);
    StringCchPrintfW(buf, ARRAYSIZE(buf), L"Address  %ls        Port  %d", address, s->game_port);
    text(dc, ui.big, C_GOLD_HI, R(b.left + S(20), b.top + S(30), b.right - b.left - S(150), S(32)), buf,
         DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    int ly = b.bottom + S(12);
    if (s->reach == REACH_INTERNET && *g.lan_ip) {
        StringCchPrintfW(buf, ARRAYSIZE(buf), L"Players in your own home use %ls, port %d, instead: the public address "
                         L"often does not work from inside the home that hosts it.", g.lan_ip, s->game_port);
        ly += para(dc, cx0, ly, cx1 - cx0, buf, C_DIM, ui.minor) + S(6);
    } else if (s->reach == REACH_INTERNET) {
        ly += para(dc, cx0, ly, cx1 - cx0, L"Press Find my public address, then give your players the address and port.",
                   C_DIM, ui.minor) + S(6);
    }
    BOOL shared = *g.router_ip && (shared_address(g.router_ip) || (*g.public_ip && wcscmp(g.router_ip, g.public_ip)));
    if (shared && s->reach == REACH_INTERNET) {
        StringCchPrintfW(buf, ARRAYSIZE(buf), L"Your router's internet address (%ls) is not your public address: your "
                         L"internet provider shares one address between many homes (CGNAT), so opening ports cannot "
                         L"work. The Guide, under \"If friends cannot connect\", shows what to do.", g.router_ip);
        para(dc, cx0, ly, cx1 - cx0, buf, C_RED, ui.minor);
    }
}

static void paint_away(HDC dc)
{
    int cx0 = ui.cx0, cy0 = ui.cy0, away_right = cx0 + S(500);
    heading(dc, cx0, cy0, L"WHILE YOU ARE AWAY");
    int y = ui.y_sec[4];
    COLORREF c = g.daily_backup ? C_SILVER : C_DIM;
    text(dc, ui.body, c, R(cx0 + S(30), y, S(26), S(30)), L"at", DT_SINGLELINE | DT_VCENTER);
    text(dc, ui.body, c, R(cx0 + S(120), y, S(134), S(30)), L":00, keep the last", DT_SINGLELINE | DT_VCENTER);
    text(dc, ui.body, C_SILVER, R(cx0 + S(318), y, S(160), S(30)), L"saves", DT_SINGLELINE | DT_VCENTER);
    wchar_t buf[300];
    int saves_y = cy0 + S(32) + S(250);
    StringCchPrintfW(buf, ARRAYSIZE(buf), L"Saves of %ls (picked on the left):", ui.selected ? ui.selected->name : L"—");
    text(dc, ui.minor, C_DIM, R(cx0, saves_y - S(24), S(480), S(18)), buf, DT_SINGLELINE | DT_END_ELLIPSIS);
    if (*ui.away_note)
        text(dc, ui.minor, C_SILVER, R(cx0, saves_y + S(42), S(480), S(18)), ui.away_note, DT_SINGLELINE | DT_END_ELLIPSIS);
    para(dc, cx0 + S(186), ui.y_sec[5], S(300), L"Hides this window. Your servers keep running; the icon by the clock "
         L"brings it back.", C_DIM, ui.minor);
    int hy = ui.y_sec[5] + S(70);
    heading(dc, cx0, hy, L"BEFORE YOU LEAVE THE PC");
    static const wchar_t *const tips[] = {
        L"Plug it in and turn sleep off: Settings › System › Power › Screen and sleep › Never (the screen may sleep).",
        L"Laptop: closing the lid must do nothing (Control Panel › Power Options › Choose what closing the lid does).",
        L"Lock it with Windows + L. Signing out or shutting down stops your servers.",
        L"Windows Update can restart the PC: set Active hours, or pause updates while you are away.",
        L"With Start when I sign in on, your servers come back as soon as you sign in again.",
        L"Copy the saves folder somewhere safe now and then (a USB stick or cloud folder)." };
    int ty = hy + S(28);
    for (size_t i = 0; i < ARRAYSIZE(tips); ++i) {
        box(dc, R(cx0 + S(2), ty + S(7), S(6), S(6)), C_GOLD, C_GOLD, S(6));
        ty += para(dc, cx0 + S(18), ty, S(470), tips[i], C_SILVER, ui.minor) + S(7);
    }
    heading(dc, away_right, cy0, L"ACTIVITY");
}

static void paint_new(HDC dc)
{
    int cx0 = ui.cx0, cx1 = ui.cx1, cy0 = ui.cy0;
    heading(dc, cx0, cy0, L"MAKE A NEW SERVER");
    para(dc, cx0, cy0 + S(30), cx1 - cx0,
         L"AC1ModServerTool copies the AC1999 server program, gives it its own private database and loads the 1999 "
         L"world into it. It takes about a minute and about 500 MB of disk space. Your other worlds are not touched.",
         C_SILVER, NULL);
    int ny = cy0 + S(96), ry = ny + S(196), wy = ry + S(128), gy = wy + S(74);
    text(dc, ui.minor, C_DIM, R(cx0 + S(185), ny + S(128) + S(21), cx1 - cx0 - S(185), S(34)),
         L"Each server needs its own port. The next port up is used too.", DT_SINGLELINE | DT_VCENTER);
    heading(dc, cx0, ry, L"WHO CAN JOIN");
    static const wchar_t *const reach_text[3] = {
        L"Just you, to try it out.", L"Players on the same Wi-Fi or router as this PC.",
        L"Friends anywhere: the Internet tab helps you open the way." };
    for (int i = 0; i < 3; ++i)
        text(dc, ui.body, C_DIM, R(cx0 + S(240), ry + S(30) + i * S(30), cx1 - cx0 - S(240), S(26)), reach_text[i],
             DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    heading(dc, cx0, wy, L"WORLD CONTENT");
    BOOL seed_ok = file_exists(ui.seed);
    text(dc, ui.body, seed_ok ? C_SILVER : C_RED, R(cx0, wy + S(26), cx1 - cx0 - S(150), S(24)),
         seed_ok ? ui.seed : L"The 1999 world file (world-content.sql) was not found. Choose a world .sql file.",
         DT_SINGLELINE | DT_PATH_ELLIPSIS);
    text(dc, ui.minor, C_DIM, R(cx0, wy + S(50), cx1 - cx0 - S(150), S(20)),
         L"The 1999 world of Dereth. A world database dump of your own (.sql) works too.", DT_SINGLELINE);
    heading(dc, cx0, gy, L"YOUR 1999 GAME");
    text(dc, ui.body, g.game_ok ? C_SILVER : C_RED, R(cx0, gy + S(26), cx1 - cx0 - S(150), S(24)),
         g.game_ok ? g.game_dir : L"Not found. Press Choose… and pick portal.dat in your Asheron's Call folder.",
         DT_SINGLELINE | DT_PATH_ELLIPSIS);
    text(dc, ui.minor, C_DIM, R(cx0, gy + S(50), cx1 - cx0 - S(150), S(20)),
         L"The server needs portal.dat and cell.dat from your own October 1999 game. They are copied, never changed.",
         DT_SINGLELINE | DT_END_ELLIPSIS);
    const wchar_t *note = !g.package_ok ? g.package_problem : ui.new_note;
    if (*note)
        para(dc, cx0 + S(326), gy + S(84), cx1 - cx0 - S(326), note, (!g.package_ok || ui.new_error) ? C_RED : C_SILVER,
             ui.minor);
}

static void paint_fields(HDC dc)
{
    HWND focus = GetFocus();
    for (size_t i = 0; i < ARRAYSIZE(ctls); ++i) {
        Ctl *c = &ctls[i];
        if (c->kind != K_EDIT || !(GetWindowLongW(c->hwnd, GWL_STYLE) & WS_VISIBLE))
            continue;
        if (c->text)
            text(dc, ui.minor, C_DIM, R(c->frame.left, c->frame.top - S(21), c->frame.right - c->frame.left + S(120),
                 S(18)), c->text, DT_SINGLELINE | DT_VCENTER);
        box(dc, c->frame, C_FIELD, focus == c->hwnd ? C_GOLD : IsWindowEnabled(c->hwnd) ? C_EDGE : RGB(36, 37, 42), S(8));
    }
}

static void paint(HDC dc)
{
    RECT client;
    GetClientRect(ui.w, &client);
    fill(dc, client, C_BG);

    /* header */
    fill(dc, ui.header, C_HEADER);
    DrawIconEx(dc, S(22), S(16), ui.icon_art, S(48), S(48), 0, NULL, DI_NORMAL);
    SetTextCharacterExtra(dc, S(1));
    text(dc, ui.title, C_GOLD, R(S(84), S(12), S(520), S(38)), L"AC1ModServerTool", DT_SINGLELINE | DT_VCENTER);
    SetTextCharacterExtra(dc, 0);
    text(dc, ui.sub, C_SILVER, R(S(86), S(48), S(620), S(20)),
         L"Host your own Asheron's Call world, for friends at home or anywhere", DT_SINGLELINE | DT_VCENTER);
    int running = running_count(), players = total_players();
    wchar_t summary[160];
    if (g.quitting)
        StringCchCopyW(summary, ARRAYSIZE(summary), L"Closing your servers before quitting…");
    else if (running)
        StringCchPrintfW(summary, ARRAYSIZE(summary), L"%d server%ls running   ·   %d player%ls online", running,
                         running == 1 ? L"" : L"s", players, players == 1 ? L"" : L"s");
    else
        StringCchCopyW(summary, ARRAYSIZE(summary), L"No server running");
    RECT sr = R(ui.header.right - S(460), S(22), S(430), S(36));
    int sw = width_of(dc, ui.bold, summary);
    box(dc, R(sr.right - sw - S(44), sr.top, sw + S(44), sr.bottom - sr.top), C_PANEL, running ? C_GOLD_DK : C_EDGE, S(18));
    box(dc, R(sr.right - sw - S(28), sr.top + S(13), S(10), S(10)), running ? C_GOLD : C_EDGE, running ? C_GOLD_HI : C_DIM,
        S(10));
    text(dc, ui.bold, running ? C_WHITE : C_DIM, R(sr.right - sw - S(12), sr.top, sw + S(4), sr.bottom - sr.top), summary,
         DT_SINGLELINE | DT_VCENTER);
    gold_rule(dc, 0, ui.header.right, ui.header.bottom - S(2), S(2));

    /* the servers */
    box(dc, ui.side, C_PANEL, C_EDGE, S(16));
    SetTextCharacterExtra(dc, S(2));
    text(dc, ui.h2, C_SILVER, R(ui.side.left + S(18), ui.side.top + S(14), S(200), S(22)), L"YOUR SERVERS",
         DT_SINGLELINE | DT_VCENTER);
    SetTextCharacterExtra(dc, 0);
    if (!g.count)
        para(dc, ui.side.left + S(18), ui.side.top + S(52), ui.side.right - ui.side.left - S(36),
             L"None yet. Press New server to make one.", C_DIM, ui.minor);

    /* tabs */
    for (int i = 0; i < TAB_COUNT; ++i) {
        BOOL active = ui.page == i;
        RECT t = ui.tabs[i];
        if (active) {
            box(dc, R(t.left, t.top, t.right - t.left, t.bottom - t.top + S(10)), C_PANEL, C_EDGE, S(12));
            fill(dc, R(t.left + S(14), t.bottom - S(4), t.right - t.left - S(28), S(3)), C_GOLD);
        }
        text(dc, ui.bold, active ? C_GOLD_HI : C_SILVER, t, tab_names[i], DT_SINGLELINE | DT_CENTER | DT_VCENTER);
    }
    box(dc, ui.content, C_PANEL, C_EDGE, S(16));
    if (ui.page >= 0 && ui.page < TAB_COUNT)
        fill(dc, R(ui.tabs[ui.page].left + S(1), ui.content.top - S(1), ui.tabs[ui.page].right - ui.tabs[ui.page].left - S(2),
                   S(3)), C_PANEL);

    switch (ui.page) {
    case P_OVERVIEW: paint_overview(dc); break;
    case P_PLAYERS: paint_players(dc); break;
    case P_INTERNET: paint_internet(dc); break;
    case P_AWAY: paint_away(dc); break;
    case P_NEW: paint_new(dc); break;
    default: break;
    }
    paint_fields(dc);
}

static void draw_button(const DRAWITEMSTRUCT *d)
{
    Ctl *c = find((int)d->CtlID);
    if (!c)
        return;
    HDC dc = d->hDC;
    RECT r = d->rcItem;
    BOOL disabled = (d->itemState & ODS_DISABLED) != 0, pressed = (d->itemState & ODS_SELECTED) != 0;
    BOOL focus = (d->itemState & ODS_FOCUS) && !(d->itemState & ODS_NOFOCUSRECT);
    wchar_t caption[120];
    GetWindowTextW(d->hwndItem, caption, ARRAYSIZE(caption));
    fill(dc, r, C_PANEL);
    if (c->kind == K_PRIMARY) {
        COLORREF inside = disabled ? RGB(52, 48, 38) : pressed ? C_GOLD_DK : c->hover ? C_GOLD_HI : C_GOLD;
        box(dc, r, inside, disabled ? RGB(70, 64, 48) : focus ? C_WHITE : C_GOLD_HI, S(10));
        text(dc, ui.button, disabled ? C_DIM : RGB(18, 14, 4), r, caption, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
    } else if (c->kind == K_BUTTON) {
        COLORREF inside = disabled ? C_PANEL : pressed ? RGB(44, 38, 24) : c->hover ? RGB(36, 33, 26) : C_FIELD;
        COLORREF edge = disabled ? RGB(42, 43, 48) : focus || c->hover ? C_GOLD : C_GOLD_DK;
        box(dc, r, inside, edge, S(10));
        text(dc, ui.button, disabled ? RGB(84, 87, 94) : c->hover ? C_WHITE : C_SILVER, r, caption,
             DT_SINGLELINE | DT_CENTER | DT_VCENTER);
    } else {
        int size = S(18), top = r.top + (r.bottom - r.top - size) / 2;
        RECT mark = R(r.left + S(1), top, size, size);
        COLORREF edge = disabled ? C_EDGE : c->hover || focus ? C_GOLD_HI : C_GOLD;
        if (c->kind == K_CHECK) {
            box(dc, mark, c->checked ? (disabled ? C_GOLD_DK : C_GOLD) : C_FIELD, edge, S(5));
            if (c->checked) {
                HPEN pen = CreatePen(PS_SOLID, S(2) > 1 ? S(2) : 2, RGB(18, 14, 4));
                HGDIOBJ old = SelectObject(dc, pen);
                POINT tick[3] = { { mark.left + S(4), mark.top + S(9) }, { mark.left + S(8), mark.top + S(13) },
                                  { mark.left + S(14), mark.top + S(5) } };
                Polyline(dc, tick, 3);
                SelectObject(dc, old);
                DeleteObject(pen);
            }
        } else {
            box(dc, mark, C_FIELD, edge, size);
            if (c->checked)
                box(dc, R(mark.left + S(5), mark.top + S(5), size - S(10), size - S(10)), disabled ? C_GOLD_DK : C_GOLD,
                    disabled ? C_GOLD_DK : C_GOLD_HI, size);
        }
        text(dc, c->kind == K_RADIO && c->checked ? ui.bold : ui.body,
             disabled ? RGB(84, 87, 94) : c->hover ? C_WHITE : C_SILVER,
             R(r.left + size + S(10), r.top, r.right - r.left - size - S(10), r.bottom - r.top), caption,
             DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    }
}

static void draw_server(const DRAWITEMSTRUCT *d)
{
    HDC dc = d->hDC;
    RECT r = d->rcItem;
    if ((int)d->itemID < 0 || (int)d->itemID >= g.count) {
        fill(dc, r, C_PANEL);
        return;
    }
    Server *s = g.servers[d->itemID];
    BOOL picked = (d->itemState & ODS_SELECTED) != 0;
    fill(dc, r, C_PANEL);
    RECT inner = r;
    InflateRect(&inner, -S(2), -S(3));
    if (picked) {
        box(dc, inner, C_FIELD, C_GOLD_DK, S(10));
        fill(dc, R(inner.left, inner.top + S(10), S(3), inner.bottom - inner.top - S(20)), C_GOLD);
    }
    int cy = (r.top + r.bottom) / 2;
    COLORREF dot = s->state == ST_ONLINE ? C_GOLD : (s->state == ST_FAILED || s->state == ST_BROKEN) ? C_RED
                 : is_running(s) || s->state == ST_CREATING ? C_GOLD_DK : C_EDGE;
    box(dc, R(inner.left + S(14), cy - S(5), S(10), S(10)), dot, s->state == ST_ONLINE ? C_GOLD_HI : dot, S(10));
    text(dc, ui.bold, C_WHITE, R(inner.left + S(34), inner.top + S(6), inner.right - inner.left - S(42), S(24)), s->name,
         DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    wchar_t line[NOTE_CAP];
    state_line(s, line, ARRAYSIZE(line));
    text(dc, ui.minor, s->state == ST_ONLINE ? C_GOLD : C_DIM,
         R(inner.left + S(34), inner.top + S(30), inner.right - inner.left - S(42), S(20)), line,
         DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
}

static void draw_account(const DRAWITEMSTRUCT *d)
{
    HDC dc = d->hDC;
    RECT r = d->rcItem;
    fill(dc, r, (d->itemState & ODS_SELECTED) ? RGB(40, 35, 22) : (d->itemID % 2 ? C_PANEL : RGB(23, 23, 27)));
    if ((int)d->itemID < 0 || (int)d->itemID >= ui.account_count)
        return;
    const Account *a = &ui.accounts[d->itemID];
    Server *s = ui.selected;
    int w = r.right - r.left;
    wchar_t cells[5][64];
    StringCchCopyW(cells[0], 64, a->user);
    StringCchCopyW(cells[1], 64, access_name(a->access));
    StringCchPrintfW(cells[2], 64, L"%d", a->characters);
    if (a->created) {
        LONGLONG t = (LONGLONG)a->created * 10000000LL + 116444736000000000LL;
        FILETIME ft = { (DWORD)t, (DWORD)(t >> 32) }, local;
        SYSTEMTIME st;
        FileTimeToLocalFileTime(&ft, &local);
        FileTimeToSystemTime(&local, &st);
        StringCchPrintfW(cells[3], 64, L"%04u-%02u-%02u", st.wYear, st.wMonth, st.wDay);
    } else {
        StringCchCopyW(cells[3], 64, L"—");
    }
    BOOL on = FALSE;
    for (int i = 0; s && i < MAX_ONLINE; ++i)
        on |= s->online[i][0] && !_wcsicmp(s->online[i], a->user);
    BOOL builtin = a->id == 1 && !_wcsicmp(a->user, L"admin");
    StringCchCopyW(cells[4], 64, a->banned ? L"Banned" : on ? L"Online" : builtin ? L"Built in (no sign-in)" : L"");
    for (int i = 0; i < 5; ++i) {
        COLORREF c = i == 0 ? C_WHITE : i == 1 && a->access >= 6 ? C_GOLD
                   : i == 4 ? (a->banned ? C_RED : builtin ? C_DIM : C_GOLD) : C_SILVER;
        int x = r.left + S(14) + w * account_columns[i] / 100;
        int next = i < 4 ? r.left + S(14) + w * account_columns[i + 1] / 100 : r.right;
        text(dc, i == 0 ? ui.bold : ui.body, c, R(x, r.top, next - x - S(8), r.bottom - r.top), cells[i],
             DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    }
}

/* ---------------------------------------------------------------- controls */

static LRESULT CALLBACK button_proc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR data)
{
    (void)id;
    Ctl *c = (Ctl *)data;
    if (m == WM_MOUSEMOVE && !c->hover) {
        c->hover = TRUE;
        TRACKMOUSEEVENT track = { sizeof(track), TME_LEAVE, h, 0 };
        TrackMouseEvent(&track);
        InvalidateRect(h, NULL, FALSE);
    } else if (m == WM_MOUSELEAVE) {
        c->hover = FALSE;
        InvalidateRect(h, NULL, FALSE);
    }
    return DefSubclassProc(h, m, w, l);
}

static void create_controls(void)
{
    for (size_t i = 0; i < ARRAYSIZE(ctls); ++i) {
        Ctl *c = &ctls[i];
        HMENU id = (HMENU)(INT_PTR)c->id;
        switch (c->kind) {
        case K_EDIT: {
            DWORD style = WS_CHILD | WS_TABSTOP | ES_AUTOHSCROLL;
            if (c->id == ID_PORT || c->id == ID_PERIP || c->id == ID_WARN || c->id == ID_HOUR || c->id == ID_KEEP ||
                c->id == ID_NEW_PORT)
                style |= ES_NUMBER;
            c->hwnd = CreateWindowExW(0, L"EDIT", L"", style, 0, 0, 10, 10, ui.w, id, g.instance, NULL);
            int limit = c->id == ID_WELCOME ? TEXT_CAP - 1 : c->id == ID_WORLD || c->id == ID_NEW_WORLD ? WORLD_CAP - 1
                      : c->id == ID_NEW_NAME ? NAME_CAP - 1 : 5;
            SendMessageW(c->hwnd, EM_LIMITTEXT, (WPARAM)limit, 0);
            break;
        }
        case K_LIST:
        case K_ACCOUNTS:
            c->hwnd = CreateWindowExW(0, L"LISTBOX", L"", WS_CHILD | WS_TABSTOP | WS_VSCROLL | LBS_OWNERDRAWFIXED |
                                      LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 0, 0, 10, 10, ui.w, id, g.instance, NULL);
            SetWindowTheme(c->hwnd, L"DarkMode_Explorer", NULL);
            break;
        case K_LOG:
            c->hwnd = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_READONLY |
                                      ES_AUTOVSCROLL | ES_NOHIDESEL, 0, 0, 10, 10, ui.w, id, g.instance, NULL);
            SendMessageW(c->hwnd, EM_SETLIMITTEXT, 1 << 21, 0);
            SendMessageW(c->hwnd, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(S(10), S(10)));
            SetWindowTheme(c->hwnd, L"DarkMode_Explorer", NULL);
            break;
        case K_RICH:
            c->hwnd = CreateWindowExW(0, MSFTEDIT_CLASS, L"", WS_CHILD | WS_VSCROLL | ES_MULTILINE | ES_READONLY |
                                      ES_AUTOVSCROLL, 0, 0, 10, 10, ui.w, id, g.instance, NULL);
            SendMessageW(c->hwnd, EM_SETBKGNDCOLOR, 0, C_PANEL);
            SetWindowTheme(c->hwnd, L"DarkMode_Explorer", NULL);
            break;
        default:
            c->hwnd = CreateWindowExW(0, L"BUTTON", c->text, WS_CHILD | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 10, 10, ui.w,
                                      id, g.instance, NULL);
            SetWindowSubclass(c->hwnd, button_proc, 1, (DWORD_PTR)c);
            break;
        }
    }
    SETTEXTEX how = { ST_DEFAULT, CP_ACP };
    SendMessageW(item(ID_GUIDE), EM_SETTEXTEX, (WPARAM)&how, (LPARAM)guide_rtf());
    set_check(ID_AWAKE, g.keep_awake);
    set_check(ID_SIGNIN, g.start_with_windows);
    set_check(ID_TRAY, g.close_to_tray);
    set_check(ID_DAILY, g.daily_backup);
    set_check(ID_DAILY_RESTART, g.daily_restart);
    wchar_t hour[8];
    StringCchPrintfW(hour, ARRAYSIZE(hour), L"%02d", g.backup_hour);
    set_text(ID_HOUR, hour);
    set_number(ID_KEEP, g.keep_saves);
}

/* ---------------------------------------------------------------- actions */

static void note_form(const wchar_t *text_)
{
    StringCchCopyW(ui.form_note, NOTE_CAP, text_);
    InvalidateRect(ui.w, NULL, FALSE);
}

static void save_form(void)
{
    Server *s = ui.selected;
    if (!s)
        return;
    wchar_t world[WORLD_CAP], welcome[TEXT_CAP];
    BOOL ok1, ok2, ok3;
    get_text(ID_WORLD, world, WORLD_CAP);
    get_text(ID_WELCOME, welcome, TEXT_CAP);
    int port = get_number(ID_PORT, &ok1), per_ip = get_number(ID_PERIP, &ok2), warn = get_number(ID_WARN, &ok3);
    if (!*world) {
        note_form(L"Give the world a name.");
        return;
    }
    if (!ok1 || port < 1024 || port > 65534) {
        note_form(L"The game port must be a number from 1024 to 65534.");
        return;
    }
    if (port != s->game_port && port_taken(port, s)) {
        note_form(L"Another server (or another AC1Mod world) uses that port or the one next to it.");
        return;
    }
    if (!ok2 || per_ip < 0 || per_ip > 100) {
        note_form(L"Players per address must be from 0 (any number) to 100.");
        return;
    }
    if (!ok3 || warn < 0 || warn > 600) {
        note_form(L"The warning must be from 0 to 600 seconds.");
        return;
    }
    StringCchCopyW(s->world_name, WORLD_CAP, world);
    StringCchCopyW(s->welcome, TEXT_CAP, welcome);
    s->game_port = port;
    s->per_ip = per_ip;
    s->warn_seconds = warn;
    s->auto_accounts = checked(ID_AUTOACC);
    s->watchdog = checked(ID_WATCHDOG);
    s->autostart = checked(ID_AUTOSTART);
    save_server(s);
    ui.net_for = NULL;
    note_form(is_running(s) ? L"Saved. Restart the server to use the new settings." : L"Saved.");
    refresh_list();
}

static void create_server(void)
{
    wchar_t name[NAME_CAP], world[WORLD_CAP], why[200];
    BOOL ok;
    get_text(ID_NEW_NAME, name, NAME_CAP);
    get_text(ID_NEW_WORLD, world, WORLD_CAP);
    int port = get_number(ID_NEW_PORT, &ok);
    ui.new_error = TRUE;
    if (!valid_server_name(name, why, ARRAYSIZE(why))) {
        StringCchCopyW(ui.new_note, NOTE_CAP, why);
    } else if (!*world) {
        StringCchCopyW(ui.new_note, NOTE_CAP, L"Give the world a name that players see.");
    } else if (!ok || port < 1024 || port > 65534) {
        StringCchCopyW(ui.new_note, NOTE_CAP, L"The game port must be a number from 1024 to 65534.");
    } else if (port_taken(port, NULL)) {
        StringCchCopyW(ui.new_note, NOTE_CAP, L"Another server (or another AC1Mod world) uses that port or the one next to it.");
    } else if (!file_exists(ui.seed)) {
        StringCchCopyW(ui.new_note, NOTE_CAP, L"Choose the world content file first.");
    } else if (!g.game_ok) {
        StringCchCopyW(ui.new_note, NOTE_CAP, L"Choose your 1999 game's portal.dat first.");
    } else {
        int reach = checked(ID_NEW_PC) ? REACH_PC : checked(ID_NEW_NET) ? REACH_INTERNET : REACH_LAN;
        Server *s = add_server(name, world, port, reach);
        if (!s) {
            StringCchCopyW(ui.new_note, NOTE_CAP, L"The server's folder could not be made.");
        } else {
            Job *job = calloc(1, sizeof(*job));
            if (job) {
                job->kind = JOB_CREATE;
                job->server = s;
                StringCchCopyW(job->path, PATH_CAP, ui.seed);
                activity(s, L"Making a new server: world \"%ls\", port %d.", world, port);
                start_job(job);
            }
            ui.new_error = FALSE;
            ui.new_note[0] = L'\0';
            refresh_list();
            ui.selected = NULL;
            select_server(s);
            show_page(P_OVERVIEW);
            return;
        }
    }
    InvalidateRect(ui.w, NULL, FALSE);
}

static void remove_selected(void)
{
    Server *s = ui.selected;
    if (!s)
        return;
    wchar_t ask[400];
    StringCchPrintfW(ask, ARRAYSIZE(ask), L"Remove the server \"%ls\"?\n\nIts world, characters and saves go to the "
                     L"Recycle Bin.", s->name);
    if (MessageBoxW(ui.w, ask, L"AC1ModServerTool", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK)
        return;
    activity(s, L"Removed (its folder went to the Recycle Bin).");
    int at = index_of(s);
    forget_server(s, TRUE);
    ui.selected = NULL;
    refresh_list();
    select_server(g.count ? g.servers[at < g.count ? at : g.count - 1] : NULL);
}

static void account_action(int field, int value, const wchar_t *confirm)
{
    Server *s = ui.selected;
    int pick = (int)SendMessageW(item(ID_ACCOUNTS), LB_GETCURSEL, 0, 0);
    if (!s || pick < 0 || pick >= ui.account_count)
        return;
    if (confirm) {
        wchar_t ask[300];
        StringCchPrintfW(ask, ARRAYSIZE(ask), confirm, ui.accounts[pick].user);
        if (MessageBoxW(ui.w, ask, L"AC1ModServerTool", MB_OKCANCEL | MB_ICONQUESTION) != IDOK)
            return;
    }
    Job *job = calloc(1, sizeof(*job));
    if (!job)
        return;
    job->kind = JOB_ACCOUNT_SET;
    job->server = s;
    job->id = ui.accounts[pick].id;
    job->field = field;
    job->value = value;
    activity(s, L"%ls: %ls.", ui.accounts[pick].user, field ? (value ? L"banned" : L"unbanned")
                                                             : (value >= 6 ? L"made an admin" : L"made a normal player"));
    start_job(job);
    update_controls();
}

static void copy_address(void)
{
    Server *s = ui.selected;
    if (!s || !OpenClipboard(ui.w))
        return;
    wchar_t address[64], text_[160];
    connect_address(s, address, ARRAYSIZE(address));
    StringCchPrintfW(text_, ARRAYSIZE(text_), L"AC1Mod, World: Custom server. Address: %ls  Port: %d", address, s->game_port);
    EmptyClipboard();
    size_t bytes = (wcslen(text_) + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (mem) {
        memcpy(GlobalLock(mem), text_, bytes);
        GlobalUnlock(mem);
        if (!SetClipboardData(CF_UNICODETEXT, mem))
            GlobalFree(mem);
    }
    CloseClipboard();
    set_text(ID_COPY, L"Copied");
}

static void open_folder(const wchar_t *leaf)
{
    if (!ui.selected)
        return;
    wchar_t path[PATH_CAP];
    if (leaf) {
        server_path(ui.selected, leaf, path);
        CreateDirectoryW(path, NULL);
    } else {
        StringCchCopyW(path, PATH_CAP, ui.selected->folder);
    }
    ShellExecuteW(ui.w, L"open", path, NULL, NULL, SW_SHOWNORMAL);
}

static void restore_save(void)
{
    Server *s = ui.selected;
    if (!s)
        return;
    wchar_t dir[PATH_CAP], file[PATH_CAP] = L"";
    server_path(s, L"backups", dir);
    OPENFILENAMEW pick = { .lStructSize = sizeof(pick), .hwndOwner = ui.w,
                           .lpstrFilter = L"Saves (*.sql)\0*.sql\0", .lpstrFile = file, .nMaxFile = PATH_CAP,
                           .lpstrInitialDir = dir, .lpstrTitle = L"Restore a save",
                           .Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_DONTADDTORECENT };
    if (!GetOpenFileNameW(&pick))
        return;
    wchar_t ask[PATH_CAP + 300];
    StringCchPrintfW(ask, ARRAYSIZE(ask), L"Put %ls back to this save?\n\n%ls\n\nAccounts and characters go back to how "
                     L"they were then. A copy of the world as it is now is kept first.", s->name, file);
    if (MessageBoxW(ui.w, ask, L"AC1ModServerTool", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK)
        return;
    Job *job = calloc(1, sizeof(*job));
    if (!job)
        return;
    job->kind = JOB_RESTORE;
    job->server = s;
    StringCchCopyW(job->path, PATH_CAP, file);
    activity(s, L"Restoring a save: %ls.", file);
    StringCchCopyW(ui.away_note, NOTE_CAP, L"Restoring…");
    start_job(job);
    update_controls();
}

static void choose_seed(void)
{
    wchar_t file[PATH_CAP] = L"";
    OPENFILENAMEW pick = { .lStructSize = sizeof(pick), .hwndOwner = ui.w,
                           .lpstrFilter = L"World database dumps (*.sql)\0*.sql\0", .lpstrFile = file,
                           .nMaxFile = PATH_CAP, .lpstrTitle = L"Choose the world content",
                           .Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_DONTADDTORECENT };
    if (GetOpenFileNameW(&pick)) {
        StringCchCopyW(ui.seed, PATH_CAP, file);
        InvalidateRect(ui.w, NULL, FALSE);
    }
}

static void choose_game(void)
{
    wchar_t file[PATH_CAP] = L"";
    OPENFILENAMEW pick = { .lStructSize = sizeof(pick), .hwndOwner = ui.w,
                           .lpstrFilter = L"portal.dat\0portal.dat\0", .lpstrFile = file, .nMaxFile = PATH_CAP,
                           .lpstrTitle = L"Find portal.dat in your Asheron's Call folder",
                           .Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_DONTADDTORECENT };
    if (!GetOpenFileNameW(&pick))
        return;
    wchar_t *slash = wcsrchr(file, L'\\');
    if (slash)
        *slash = L'\0';
    ui.new_error = !set_game_folder(file);
    StringCchCopyW(ui.new_note, NOTE_CAP, ui.new_error
                   ? L"Those are not the October 1999 game files: portal.dat and cell.dat must be from the 1999 release."
                   : L"");
    update_controls();
    InvalidateRect(ui.w, NULL, FALSE);
}

static void tray_add(void)
{
    ui.tray = (NOTIFYICONDATAW){ .cbSize = sizeof(ui.tray), .hWnd = ui.w, .uID = 1,
                                 .uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP,
                                 .uCallbackMessage = WM_APP_TRAY, .hIcon = ui.icon_small };
    StringCchCopyW(ui.tray.szTip, ARRAYSIZE(ui.tray.szTip), L"AC1ModServerTool");
    Shell_NotifyIconW(NIM_ADD, &ui.tray);
    update_tray_tip();
}

static void hide_to_tray(void)
{
    ShowWindow(ui.w, SW_HIDE);
    if (!ui.balloon_shown && ui.tray.cbSize) {
        ui.balloon_shown = TRUE;
        NOTIFYICONDATAW tip = ui.tray;
        tip.uFlags = NIF_INFO;
        tip.dwInfoFlags = NIIF_INFO | NIIF_RESPECT_QUIET_TIME;
        StringCchCopyW(tip.szInfoTitle, ARRAYSIZE(tip.szInfoTitle), L"AC1ModServerTool is still running");
        StringCchCopyW(tip.szInfo, ARRAYSIZE(tip.szInfo), L"Your servers keep running. Double-click this icon to open it.");
        Shell_NotifyIconW(NIM_MODIFY, &tip);
    }
}

static void bring_back(void)
{
    ShowWindow(ui.w, IsIconic(ui.w) ? SW_RESTORE : SW_SHOW);
    SetForegroundWindow(ui.w);
}

static void quit(void)
{
    int running = running_count();
    if (running) {
        wchar_t ask[200];
        StringCchPrintfW(ask, ARRAYSIZE(ask), L"Stop %d running server%ls and quit?\n\nPlayers get their warning first.",
                         running, running == 1 ? L"" : L"s");
        bring_back();
        if (MessageBoxW(ui.w, ask, L"AC1ModServerTool", MB_OKCANCEL | MB_ICONQUESTION) != IDOK)
            return;
        g.quitting = TRUE;
        for (int i = 0; i < g.count; ++i)
            begin_stop(g.servers[i]);
        InvalidateRect(ui.w, NULL, FALSE);
        return;  /* the timer closes the window once all are stopped */
    }
    DestroyWindow(ui.w);
}

static void tray_menu(void)
{
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, ID_MENU_OPEN, L"Open AC1ModServerTool");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, ID_MENU_START_ALL, L"Start all servers");
    AppendMenuW(menu, MF_STRING, ID_MENU_STOP_ALL, L"Stop all servers");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, ID_MENU_EXIT, L"Quit");
    SetMenuDefaultItem(menu, ID_MENU_OPEN, FALSE);
    POINT at;
    GetCursorPos(&at);
    SetForegroundWindow(ui.w);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, at.x, at.y, 0, ui.w, NULL);
    PostMessageW(ui.w, WM_NULL, 0, 0);
    DestroyMenu(menu);
}

static void away_number(int id)
{
    BOOL ok;
    int v = get_number(id, &ok);
    if (id == ID_HOUR && ok && v >= 0 && v <= 23)
        g.backup_hour = v;
    if (id == ID_KEEP && ok && v >= 1 && v <= 365)
        g.keep_saves = v;
    save_settings();
    wchar_t hour[8];
    StringCchPrintfW(hour, ARRAYSIZE(hour), L"%02d", g.backup_hour);
    if (id == ID_HOUR)
        set_text(ID_HOUR, hour);
    else
        set_number(ID_KEEP, g.keep_saves);
}

static void command(int id, int code)
{
    Server *s = ui.selected;
    Ctl *c = find(id);
    if (c && (c->kind == K_CHECK || c->kind == K_RADIO) && code == BN_CLICKED) {
        if (c->kind == K_CHECK) {
            c->checked = !c->checked;
        } else {
            for (size_t i = 0; i < ARRAYSIZE(ctls); ++i)
                if (ctls[i].kind == K_RADIO && ctls[i].group == c->group && ctls[i].checked != (&ctls[i] == c)) {
                    ctls[i].checked = &ctls[i] == c;
                    InvalidateRect(ctls[i].hwnd, NULL, FALSE);
                }
        }
        InvalidateRect(c->hwnd, NULL, FALSE);
    }
    if (c && c->kind == K_EDIT && (code == EN_SETFOCUS || code == EN_KILLFOCUS)) {
        RECT r = c->frame;
        InflateRect(&r, S(2), S(2));
        InvalidateRect(ui.w, &r, FALSE);
        if (code == EN_KILLFOCUS && (id == ID_HOUR || id == ID_KEEP))
            away_number(id);
        return;
    }
    switch (id) {
    case ID_LIST:
        if (code == LBN_SELCHANGE) {
            int at = (int)SendMessageW(item(ID_LIST), LB_GETCURSEL, 0, 0);
            if (at >= 0 && at < g.count) {
                if (ui.page == P_NEW)
                    ui.page = P_OVERVIEW;
                select_server(g.servers[at]);
            }
        }
        break;
    case ID_ACCOUNTS:
        if (code == LBN_SELCHANGE)
            update_controls();
        break;
    case ID_NEW:
    case ID_FIRST: show_new_page(); break;
    case ID_REMOVE: remove_selected(); break;
    case ID_START: if (s) begin_start(s); break;
    case ID_STOP: if (s) begin_stop(s); break;
    case ID_RESTART: if (s) begin_restart(s); break;
    case ID_SAVE: save_form(); break;
    case ID_AUTOACC:
    case ID_WATCHDOG:
    case ID_AUTOSTART:
        if (s) {
            s->auto_accounts = checked(ID_AUTOACC);
            s->watchdog = checked(ID_WATCHDOG);
            s->autostart = checked(ID_AUTOSTART);
            save_server(s);
            note_form(id == ID_AUTOACC && is_running(s) ? L"Saved. Restart the server to use it." : L"Saved.");
        }
        break;
    case ID_FOLDER: open_folder(NULL); break;
    case ID_REFRESH: if (s) start_simple_job(JOB_ACCOUNTS, s); break;
    case ID_MAKE_ADMIN: account_action(0, 6, L"Make %ls an admin?\n\nAdmins can use every @ command in the game."); break;
    case ID_MAKE_PLAYER: account_action(0, 0, NULL); break;
    case ID_BAN: account_action(1, 1, L"Ban %ls?\n\nThey can no longer sign in to this server."); break;
    case ID_UNBAN: account_action(1, 0, NULL); break;
    case ID_REACH_PC:
    case ID_REACH_LAN:
    case ID_REACH_NET:
        if (s && s->reach != id - ID_REACH_PC) {
            s->reach = id - ID_REACH_PC;
            save_server(s);
            ui.reach_changed = TRUE;
            activity(s, L"Who can join: %ls.", c->text);
            InvalidateRect(ui.w, NULL, FALSE);
        }
        break;
    case ID_FW_ALLOW: if (s) start_simple_job(JOB_FIREWALL_ADD, s); break;
    case ID_FW_CHECK: if (s) start_simple_job(JOB_FIREWALL_CHECK, s); break;
    case ID_UPNP_OPEN: if (s) start_simple_job(JOB_UPNP_OPEN, s); break;
    case ID_UPNP_CLOSE: if (s) start_simple_job(JOB_UPNP_CLOSE, s); break;
    case ID_PUBLIC: start_simple_job(JOB_PUBLIC_IP, NULL); break;
    case ID_COPY: copy_address(); break;
    case ID_AWAKE: g.keep_awake = checked(ID_AWAKE); save_settings(); apply_keep_awake(); break;
    case ID_SIGNIN:
        if (!set_run_at_signin(checked(ID_SIGNIN)))
            set_check(ID_SIGNIN, !checked(ID_SIGNIN));
        g.start_with_windows = run_at_signin();
        set_check(ID_SIGNIN, g.start_with_windows);
        activity(NULL, g.start_with_windows ? L"AC1ModServerTool now starts when you sign in to Windows."
                                            : L"AC1ModServerTool no longer starts when you sign in.");
        break;
    case ID_TRAY: g.close_to_tray = checked(ID_TRAY); save_settings(); break;
    case ID_DAILY:
    case ID_DAILY_RESTART:
        g.daily_backup = checked(ID_DAILY);
        g.daily_restart = checked(ID_DAILY_RESTART);
        save_settings();
        update_controls();
        InvalidateRect(ui.w, NULL, FALSE);
        break;
    case ID_SAVE_NOW:
        if (s) {
            StringCchCopyW(ui.away_note, NOTE_CAP, L"Saving…");
            activity(s, L"Saving now.");
            start_simple_job(JOB_BACKUP, s);
        }
        break;
    case ID_RESTORE: restore_save(); break;
    case ID_SAVES: open_folder(L"backups"); break;
    case ID_GO_AWAY: hide_to_tray(); break;
    case ID_NEW_BROWSE: choose_seed(); break;
    case ID_NEW_GAME: choose_game(); break;
    case ID_NEW_CREATE: create_server(); break;
    case ID_NEW_CANCEL: show_page(P_OVERVIEW); break;
    case ID_MENU_OPEN: bring_back(); break;
    case ID_MENU_START_ALL:
        for (int i = 0; i < g.count; ++i)
            begin_start(g.servers[i]);
        break;
    case ID_MENU_STOP_ALL:
        for (int i = 0; i < g.count; ++i)
            begin_stop(g.servers[i]);
        break;
    case ID_MENU_EXIT: quit(); break;
    default: break;
    }
}

/* ---------------------------------------------------------------- notifications from the engine */

void ui_changed(Server *s)
{
    if (!ui.w)
        return;
    int at = index_of(s);
    if (at >= 0) {
        RECT r;
        if (SendMessageW(item(ID_LIST), LB_GETITEMRECT, (WPARAM)at, (LPARAM)&r) != LB_ERR)
            InvalidateRect(item(ID_LIST), &r, FALSE);
    }
    if (s == ui.selected || !s) {
        update_controls();
        InvalidateRect(ui.w, NULL, FALSE);
    }
}

void ui_log_line(Server *s, const wchar_t *line)
{
    if (ui.w && s == ui.selected)
        append(item(ID_LOG), line);
}

static void selftest_log(const wchar_t *format, ...);

void ui_job_done(Job *job)
{
    Server *s = job->server;
    switch (job->kind) {
    case JOB_CREATE:
        if (job->ok) {
            s->ready = TRUE;
            s->state = ST_STOPPED;
            StringCchCopyW(s->note, NOTE_CAP, L"Made.");
            save_server(s);
            activity(s, L"Made. Starting it for the first time.");
            begin_start(s);
        } else {
            s->state = ST_BROKEN;
            StringCchCopyW(s->note, NOTE_CAP, job->message);
            activity(s, L"Making it failed: %ls", job->message);
        }
        break;
    case JOB_BACKUP:
    case JOB_RESTORE:
        activity(s, L"%ls", job->message);
        if (s == ui.selected)
            StringCchCopyW(ui.away_note, NOTE_CAP, job->message);
        if (job->kind == JOB_BACKUP && job->ok && job->then_restart)
            begin_restart(s);
        break;
    case JOB_ACCOUNTS:
        if (s == ui.selected) {
            free(ui.accounts);
            ui.accounts = job->accounts;
            ui.account_count = job->account_count;
            ui.accounts_for = s;
            job->accounts = NULL;
            StringCchCopyW(ui.players_note, NOTE_CAP, job->message);
            refresh_accounts();
        }
        break;
    case JOB_ACCOUNT_SET:
        if (s == ui.selected)
            StringCchCopyW(ui.players_note, NOTE_CAP, job->message);
        if (job->ok && s && s->state == ST_ONLINE) {
            Job *again = calloc(1, sizeof(*again));
            if (again) {
                again->kind = JOB_ACCOUNTS;
                again->server = s;
                start_job(again);
            }
        }
        break;
    case JOB_FIREWALL_CHECK:
    case JOB_FIREWALL_ADD:
        if (s == ui.selected) {
            StringCchCopyW(g.firewall_note, NOTE_CAP, job->message);
            ui.fw_ok = job->ok;
        }
        if (job->kind == JOB_FIREWALL_ADD)
            activity(s, L"Firewall: %ls", job->message);
        break;
    case JOB_UPNP_OPEN:
    case JOB_UPNP_CLOSE:
        if (s == ui.selected) {
            StringCchCopyW(g.router_note, NOTE_CAP, job->message);
            if (*job->extra)
                StringCchCopyW(g.router_ip, ARRAYSIZE(g.router_ip), job->extra);
        }
        activity(s, L"Router: %ls", job->message);
        break;
    case JOB_PUBLIC_IP:
        if (job->ok) {
            StringCchCopyW(g.public_ip, ARRAYSIZE(g.public_ip), job->extra);
            g.address_note[0] = L'\0';
        } else {
            StringCchCopyW(g.address_note, NOTE_CAP, job->message);
        }
        break;
    }
    if (ui.selftest) {
        ui.test_job_ok = job->ok || job->kind == JOB_ACCOUNTS;
        StringCchCopyW(ui.test_job_message, ARRAYSIZE(ui.test_job_message), job->message);
        selftest_log(L"job %d finished: ok=%d %ls (%d accounts)", (int)job->kind, job->ok, job->message, job->account_count);
    }
    refresh_list();
    update_controls();
    InvalidateRect(ui.w, NULL, FALSE);
}

/* ---------------------------------------------------------------- self-test and pictures (for checking builds) */

static void selftest_log(const wchar_t *format, ...)
{
    wchar_t text_[900], path[PATH_CAP];
    va_list args;
    va_start(args, format);
    StringCchVPrintfW(text_, ARRAYSIZE(text_), format, args);
    va_end(args);
    StringCchPrintfW(path, PATH_CAP, L"%ls\\selftest.log", g.home);
    FILE *f = _wfopen(path, L"a, ccs=UTF-8");
    if (f) {
        SYSTEMTIME t;
        GetLocalTime(&t);
        fwprintf(f, L"%02u:%02u:%02u  %ls\n", t.wHour, t.wMinute, t.wSecond, text_);
        fclose(f);
    }
}

static void selftest_end(BOOL ok, const wchar_t *why)
{
    selftest_log(L"%ls: %ls", ok ? L"PASS" : L"FAIL", why);
    ui.exit_code = ok ? 0 : 1;
    ui.selftest = FALSE;
    for (int i = 0; i < g.count; ++i)
        if (is_running(g.servers[i]) || database_alive(g.servers[i]))
            begin_stop(g.servers[i]);
    g.quitting = TRUE;
}

static void take_pictures(const wchar_t *dir);

static void selftest_step(void);

static void selftest_tick(void)
{
    static BOOL inside;  /* taking pictures pumps messages, and so timer ticks, while a step runs */
    if (inside)
        return;
    inside = TRUE;
    selftest_step();
    inside = FALSE;
}

static void selftest_step(void)
{
    Server *s = NULL;
    for (int i = 0; i < g.count; ++i)
        if (!_wcsicmp(g.servers[i]->name, ui.test_name))
            s = g.servers[i];
    ULONGLONG elapsed = GetTickCount64() - ui.test_since;
    if (ui.test_step > 0 && !s) {
        selftest_end(FALSE, L"the server disappeared");
        return;
    }
    if (ui.test_step > 0 && elapsed > 15 * 60000) {
        selftest_end(FALSE, L"step took too long");
        return;
    }
    if (s && (s->state == ST_FAILED || s->state == ST_BROKEN || (s->state == ST_WAITING && ui.test_step != 7))) {
        selftest_end(FALSE, s->note);
        return;
    }
    switch (ui.test_step) {
    case 0:
        ui.test_since = GetTickCount64();
        if (!s) {
            wchar_t why[200];
            if (!valid_server_name(ui.test_name, why, ARRAYSIZE(why))) {
                selftest_end(FALSE, why);
                return;
            }
            s = add_server(ui.test_name, L"Dereth", ui.test_port, REACH_PC);
            if (!s) {
                selftest_end(FALSE, L"could not add the server");
                return;
            }
            Job *job = calloc(1, sizeof(*job));
            job->kind = JOB_CREATE;
            job->server = s;
            StringCchCopyW(job->path, PATH_CAP, g.seed);
            selftest_log(L"creating %ls on port %d (database port %d)", s->name, s->game_port, s->db_port);
            start_job(job);
            refresh_list();
            select_server(s);
        } else {
            selftest_log(L"starting existing %ls", s->name);
            select_server(s);
            begin_start(s);
        }
        ui.test_step = 1;
        break;
    case 1:
        if (s->state == ST_ONLINE) {
            selftest_log(L"online after %llu s; saving", elapsed / 1000);
            wchar_t shots[PATH_CAP];
            DWORD got = GetEnvironmentVariableW(L"AC1TOOL_SHOTS", shots, PATH_CAP);
            if (got && got < PATH_CAP) {  /* pictures of the pages with the server online */
                take_pictures(shots);
                select_server(s);
                show_page(P_OVERVIEW);
            }
            ui.test_since = GetTickCount64();
            Job *job = calloc(1, sizeof(*job));
            job->kind = JOB_BACKUP;
            job->server = s;
            start_job(job);
            ui.test_step = 2;
        }
        break;
    case 2:
        if (!s->busy) {
            if (!ui.test_job_ok) {
                selftest_end(FALSE, ui.test_job_message);
                return;
            }
            Job *job = calloc(1, sizeof(*job));
            job->kind = JOB_ACCOUNTS;
            job->server = s;
            start_job(job);
            ui.test_step = 3;
        }
        break;
    case 3:
        if (!g.accounts_busy) {
            Job *job = calloc(1, sizeof(*job));  /* the built-in admin account is already an admin: a harmless change */
            job->kind = JOB_ACCOUNT_SET;
            job->server = s;
            job->id = 1;
            job->field = 0;
            job->value = 6;
            start_job(job);
            ui.test_step = 6;
        }
        break;
    case 6:
        if (!g.accounts_busy) {
            if (!ui.test_job_ok) {
                selftest_end(FALSE, ui.test_job_message);
                return;
            }
            selftest_log(L"ending the game server by force, as a crash would; the watchdog should start it again");
            ui.test_seen_stop = FALSE;
            ui.test_since = GetTickCount64();
            TerminateProcess(s->game, 9);
            ui.test_step = 7;
        }
        break;
    case 7:
        if (s->state == ST_WAITING)
            ui.test_seen_stop = TRUE;
        if (ui.test_seen_stop && s->state == ST_ONLINE) {
            selftest_log(L"the watchdog brought it back after %llu s; restarting", elapsed / 1000);
            ui.test_seen_stop = FALSE;
            ui.test_since = GetTickCount64();
            begin_restart(s);
            ui.test_step = 4;
        }
        break;
    case 4:
        if (s->state == ST_STOPPING_GAME)
            ui.test_seen_stop = TRUE;
        if (ui.test_seen_stop && s->state == ST_ONLINE) {
            selftest_log(L"online again after the restart (%llu s); stopping", elapsed / 1000);
            ui.test_since = GetTickCount64();
            begin_stop(s);
            ui.test_step = 5;
        }
        break;
    case 5:
        if (s->state == ST_STOPPED) {
            selftest_log(L"stopped after %llu s; restoring the newest save", elapsed / 1000);
            wchar_t pattern[PATH_CAP], newest[MAX_PATH] = L"";
            server_path(s, L"backups\\save-*.sql", pattern);
            WIN32_FIND_DATAW f;
            HANDLE h = FindFirstFileW(pattern, &f);
            if (h != INVALID_HANDLE_VALUE) {
                do {
                    if (wcscmp(f.cFileName, newest) > 0)
                        StringCchCopyW(newest, MAX_PATH, f.cFileName);
                } while (FindNextFileW(h, &f));
                FindClose(h);
            }
            if (!*newest) {
                selftest_end(FALSE, L"no save to restore");
                return;
            }
            Job *job = calloc(1, sizeof(*job));
            job->kind = JOB_RESTORE;
            job->server = s;
            wchar_t leaf[PATH_CAP];
            StringCchPrintfW(leaf, PATH_CAP, L"backups\\%ls", newest);
            server_path(s, leaf, job->path);
            start_job(job);
            ui.test_step = 8;
        }
        break;
    case 8:
        if (!s->busy) {
            if (!ui.test_job_ok || database_alive(s) || local_tcp_listener((USHORT)s->db_port)) {
                selftest_end(FALSE, ui.test_job_ok ? L"the database was left running after the restore" : ui.test_job_message);
                return;
            }
            ui.selftest = FALSE;
            selftest_end(TRUE, L"made, started, saved, read and changed accounts, came back from a crash, restarted, "
                               L"stopped and restored a save");
        }
        break;
    }
}

/* The window prints itself and its controls into a picture: this works while it is off the screen. */
static BOOL save_bitmap(HWND hwnd, const wchar_t *path)
{
    RECT r;
    GetClientRect(hwnd, &r);
    int w = r.right, h = r.bottom;
    HDC screen = GetDC(NULL), dc = CreateCompatibleDC(screen);
    BITMAPINFO info = { .bmiHeader = { sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB } };
    void *bits = NULL;
    HBITMAP bmp = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, NULL, 0);
    HGDIOBJ old = SelectObject(dc, bmp);
    SendMessageW(hwnd, WM_PRINTCLIENT, (WPARAM)dc, PRF_CLIENT);
    for (HWND child = GetWindow(hwnd, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        if (!(GetWindowLongW(child, GWL_STYLE) & WS_VISIBLE))  /* the window itself may be hidden */
            continue;
        RECT cr;
        GetWindowRect(child, &cr);
        MapWindowPoints(NULL, hwnd, (POINT *)&cr, 2);
        POINT before;
        SetViewportOrgEx(dc, cr.left, cr.top, &before);
        SendMessageW(child, WM_PRINT, (WPARAM)dc, PRF_CLIENT | PRF_NONCLIENT | PRF_ERASEBKGND | PRF_CHILDREN);
        SetViewportOrgEx(dc, before.x, before.y, NULL);
    }
    GdiFlush();
    BITMAPFILEHEADER file = { 0x4D42, (DWORD)(sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER) + (DWORD)w * h * 4), 0, 0,
                              sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER) };
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    BOOL ok = f != INVALID_HANDLE_VALUE;
    if (ok) {
        DWORD wrote;
        WriteFile(f, &file, sizeof(file), &wrote, NULL);
        WriteFile(f, &info.bmiHeader, sizeof(info.bmiHeader), &wrote, NULL);
        WriteFile(f, bits, (DWORD)w * h * 4, &wrote, NULL);
        CloseHandle(f);
    }
    SelectObject(dc, old);
    DeleteObject(bmp);
    DeleteDC(dc);
    ReleaseDC(NULL, screen);
    return ok;
}

static void pump(DWORD ms)
{
    ULONGLONG end = GetTickCount64() + ms;
    MSG msg;
    while (GetTickCount64() < end) {
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        Sleep(15);
    }
}

static void take_pictures(const wchar_t *dir)
{
    static const wchar_t *const names[] = { L"overview", L"players", L"internet", L"away", L"guide", L"new" };
    if (g.count)
        select_server(g.servers[0]);
    for (int page = P_OVERVIEW; page <= P_NEW; ++page) {
        if (page == P_NEW)
            show_new_page();
        else
            show_page(page);
        RedrawWindow(ui.w, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
        pump(700);
        wchar_t path[PATH_CAP];
        StringCchPrintfW(path, PATH_CAP, L"%ls\\%d-%ls.bmp", dir, page + 1, names[page]);
        save_bitmap(ui.w, path);
    }
}

/* ---------------------------------------------------------------- the window */

static void apply_dark_frame(HWND hwnd)
{
    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
    COLORREF caption = C_BG, title = C_GOLD, border = C_GOLD_DK;
    DwmSetWindowAttribute(hwnd, 35 /* DWMWA_CAPTION_COLOR */, &caption, sizeof(caption));
    DwmSetWindowAttribute(hwnd, 36 /* DWMWA_TEXT_COLOR */, &title, sizeof(title));
    DwmSetWindowAttribute(hwnd, 34 /* DWMWA_BORDER_COLOR */, &border, sizeof(border));
}

static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == ui.taskbar_created && ui.taskbar_created) {
        tray_add();
        return 0;
    }
    switch (msg) {
    case WM_CREATE:
        ui.w = hwnd;
        g.window = hwnd;
        ui.dpi = (int)GetDpiForWindow(hwnd);
        ui.field_brush = CreateSolidBrush(C_FIELD);
        ui.log_brush = CreateSolidBrush(C_LOG);
        ui.panel_brush = CreateSolidBrush(C_PANEL);
        make_fonts();
        create_controls();
        make_fonts();
        apply_dark_frame(hwnd);
        ui.taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT client;
        GetClientRect(hwnd, &client);
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, client.right, client.bottom);
        HGDIOBJ old = SelectObject(mem, bmp);
        paint(mem);
        BitBlt(dc, 0, 0, client.right, client.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_PRINTCLIENT:
        paint((HDC)wp);
        return 0;
    case WM_SIZE:
        layout();
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mm = (MINMAXINFO *)lp;
        mm->ptMinTrackSize.x = S(1160);
        mm->ptMinTrackSize.y = S(840);
        return 0;
    }
    case WM_DPICHANGED: {
        ui.dpi = HIWORD(wp);
        make_fonts();
        RECT *r = (RECT *)lp;
        SetWindowPos(hwnd, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        layout();
        return 0;
    }
    case WM_LBUTTONDOWN: {
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        for (int i = 0; i < TAB_COUNT; ++i)
            if (PtInRect(&ui.tabs[i], pt))
                show_page(i);
        return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(hwnd, &pt);
            for (int i = 0; i < TAB_COUNT; ++i)
                if (PtInRect(&ui.tabs[i], pt)) {
                    SetCursor(LoadCursorW(NULL, IDC_HAND));
                    return TRUE;
                }
        }
        break;
    case WM_MEASUREITEM: {
        MEASUREITEMSTRUCT *m = (MEASUREITEMSTRUCT *)lp;
        m->itemHeight = (UINT)(m->CtlID == ID_LIST ? S(62) : S(32));
        return TRUE;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT *d = (DRAWITEMSTRUCT *)lp;
        if (d->CtlID == ID_LIST)
            draw_server(d);
        else if (d->CtlID == ID_ACCOUNTS)
            draw_account(d);
        else
            draw_button(d);
        return TRUE;
    }
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wp;
        SetTextColor(dc, C_WHITE);
        SetBkColor(dc, C_FIELD);
        return (LRESULT)ui.field_brush;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wp;
        HWND from = (HWND)lp;
        if (from == item(ID_LOG) || from == item(ID_ACTIVITY)) {
            SetTextColor(dc, C_SILVER);
            SetBkColor(dc, C_LOG);
            return (LRESULT)ui.log_brush;
        }
        SetTextColor(dc, C_DIM);
        SetBkColor(dc, C_FIELD);
        return (LRESULT)ui.field_brush;
    }
    case WM_CTLCOLORLISTBOX:
        SetBkColor((HDC)wp, C_PANEL);
        return (LRESULT)ui.panel_brush;
    case WM_COMMAND:
        command(LOWORD(wp), HIWORD(wp));
        return 0;
    case WM_TIMER:
        if (wp == 1) {
            tick_servers();
            if (ui.selftest)
                selftest_tick();
            if (++ui.ticks % 4 == 0) {
                update_tray_tip();
                if (ui.page == P_OVERVIEW)
                    for (int i = 0; i < 4; ++i)
                        InvalidateRect(hwnd, &ui.cards[i], FALSE);
                InvalidateRect(hwnd, &ui.header, FALSE);
                if (find(ID_COPY)->hwnd && ui.ticks % 16 == 0)
                    set_text(ID_COPY, L"Copy");
            }
            if (g.quitting && running_count() == 0)
                DestroyWindow(hwnd);
        } else if (wp == 2) {
            daily_tasks();
        }
        return 0;
    case WM_APP_NOTE: {
        Server *s = (Server *)wp;
        wchar_t *text_ = (wchar_t *)lp;
        if (index_of(s) >= 0) {
            StringCchCopyW(s->note, NOTE_CAP, text_);
            ui_changed(s);
        }
        free(text_);
        return 0;
    }
    case WM_APP_JOB: {
        Job *job = (Job *)lp;
        if (job->kind <= JOB_RESTORE && job->server)
            job->server->busy = FALSE;
        else if (job->kind <= JOB_ACCOUNT_SET)
            g.accounts_busy = FALSE;
        else
            g.net_busy = FALSE;
        ui_job_done(job);
        free(job->accounts);
        free(job);
        return 0;
    }
    case WM_APP_ACTIVITY: {
        wchar_t *line = (wchar_t *)lp;
        append(item(ID_ACTIVITY), line);
        free(line);
        return 0;
    }
    case WM_APP_TRAY:
        if (LOWORD(lp) == WM_LBUTTONDBLCLK || LOWORD(lp) == WM_LBUTTONUP)
            bring_back();
        else if (LOWORD(lp) == WM_RBUTTONUP || LOWORD(lp) == WM_CONTEXTMENU)
            tray_menu();
        return 0;
    case WM_APP_SHOW:
        bring_back();
        return 0;
    case WM_CLOSE:
        if (g.close_to_tray && !ui.really_quit && ui.tray.cbSize)
            hide_to_tray();
        else
            quit();
        return 0;
    case WM_QUERYENDSESSION:
        return TRUE;
    case WM_ENDSESSION:
        if (wp) {
            activity(NULL, L"Windows is shutting down: closing every server.");
            stop_all_now();
        }
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, 1);
        KillTimer(hwnd, 2);
        if (ui.tray.cbSize)
            Shell_NotifyIconW(NIM_DELETE, &ui.tray);
        if (g.awake_on)
            SetThreadExecutionState(ES_CONTINUOUS);
        PostQuitMessage(ui.exit_code);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static unsigned long hash_text(const wchar_t *s)
{
    unsigned long h = 5381;
    for (; *s; ++s)
        h = h * 33 + (unsigned long)towlower(*s);
    return h;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, PWSTR command_line, int show)
{
    (void)previous;
    (void)command_line;
    /* Ctrl+C is how a game server is asked to close properly. Whoever started this program may have switched it
       off, and that setting passes on to every program started from here, so it is switched back on. */
    SetConsoleCtrlHandler(NULL, FALSE);
    int argc = 0;
    wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv && argc == 3 && !_wcsicmp(argv[1], L"--close"))
        return close_by_ctrl_c((DWORD)wcstoul(argv[2], NULL, 10));
    const wchar_t *home = NULL, *shots = NULL;
    for (int i = 1; argv && i < argc; ++i) {
        if (!_wcsicmp(argv[i], L"--away"))
            g.away = TRUE;
        else if (!_wcsicmp(argv[i], L"--home") && i + 1 < argc)
            home = argv[++i];
        else if (!_wcsicmp(argv[i], L"--shot") && i + 1 < argc)
            shots = argv[++i];
        else if (!_wcsicmp(argv[i], L"--selftest") && i + 2 < argc) {
            ui.selftest = TRUE;
            StringCchCopyW(ui.test_name, NAME_CAP, argv[++i]);
            ui.test_port = _wtoi(argv[++i]);
        }
    }
    g.instance = instance;
    if (!host_init(home)) {
        MessageBoxW(NULL, L"AC1ModServerTool could not make its folder in Local AppData.", L"AC1ModServerTool", MB_ICONERROR);
        return 1;
    }
    wchar_t mutex_name[96];
    StringCchPrintfW(mutex_name, ARRAYSIZE(mutex_name), L"Local\\AC1ModServerTool-%08lx", hash_text(g.home));
    HANDLE mutex = CreateMutexW(NULL, TRUE, mutex_name);
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND other = FindWindowW(window_class, NULL);
        if (other && !shots && !ui.selftest)
            PostMessageW(other, WM_APP_SHOW, 0, 0);
        return 0;
    }
    INITCOMMONCONTROLSEX controls = { sizeof(controls), ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&controls);
    LoadLibraryW(L"Msftedit.dll");
    load_servers();

    ui.dpi = (int)GetDpiForSystem();
    ui.icon_big = LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON),
                             GetSystemMetrics(SM_CYICON), 0);
    ui.icon_small = LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                               GetSystemMetrics(SM_CYSMICON), 0);
    ui.icon_art = LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON, S(48), S(48), 0);
    WNDCLASSEXW wc = { .cbSize = sizeof(wc), .style = CS_HREDRAW | CS_VREDRAW, .lpfnWndProc = window_proc,
                       .hInstance = instance, .hIcon = ui.icon_big, .hIconSm = ui.icon_small,
                       .hCursor = LoadCursorW(NULL, IDC_ARROW), .lpszClassName = window_class };
    RegisterClassExW(&wc);
    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int w = S(1280), h = S(880);
    if (w > work.right - work.left)
        w = work.right - work.left;
    if (h > work.bottom - work.top)
        h = work.bottom - work.top;
    int x = work.left + (work.right - work.left - w) / 2, y = work.top + (work.bottom - work.top - h) / 2;
    ui.shot_mode = shots != NULL;
    DWORD ex = WS_EX_CONTROLPARENT | (ui.shot_mode || ui.selftest ? WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE : 0);
    if (ui.shot_mode)
        x = -w - 400;
    HWND hwnd = CreateWindowExW(ex, window_class, L"AC1ModServerTool", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, x, y, w, h,
                                NULL, NULL, instance, NULL);
    if (!hwnd)
        return 1;
    refresh_list();
    if (g.count)
        select_server(g.servers[0]);
    show_page(P_OVERVIEW);
    if (!ui.shot_mode && !ui.selftest) {
        tray_add();
        adopt_running();
        for (int i = 0; i < g.count; ++i)
            if (g.servers[i]->autostart && g.servers[i]->state == ST_STOPPED && !database_alive(g.servers[i]))
                begin_start(g.servers[i]);
        activity(NULL, g.away ? L"AC1ModServerTool started with Windows (away mode)." : L"AC1ModServerTool opened.");
        load_activity();
    }
    SetTimer(hwnd, 1, 500, NULL);
    SetTimer(hwnd, 2, 30000, NULL);
    if (ui.shot_mode) {
        ShowWindow(hwnd, SW_SHOWNOACTIVATE);
        take_pictures(shots);
        DestroyWindow(hwnd);
    } else if (ui.selftest) {
        selftest_log(L"selftest of %ls on port %d, home %ls", ui.test_name, ui.test_port, g.home);
    } else if (!g.away) {
        ShowWindow(hwnd, show == SW_HIDE ? SW_SHOWNORMAL : show);
    }
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (!IsDialogMessageW(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    LocalFree(argv);
    if (mutex)
        CloseHandle(mutex);
    return ui.exit_code;
}
