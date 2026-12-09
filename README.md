# AC1ModServerTool

Host your own Asheron's Call 1 world on Windows, for friends at home or anywhere, and keep it running while you are
away from the keyboard.

![AC1ModServerTool with a server online](docs/servertool-overview.png)

**Download:** [AC1ModServerTool on the AC1 page](https://www.mod-ac2.net/ac1/#servertool), or the zip on the
[Releases](https://github.com/Amad1-cyber/AC1ModServerTool/releases/latest) page.

## What it does

- **Make a server in about a minute.** It copies the AC1999 server, gives it its own private MariaDB database and loads
  the 1999 world into it. It takes `portal.dat` and `cell.dat` from your own October 1999 Asheron's Call (it finds the
  game folder, or you pick `portal.dat`). No game files are included in the download.
- **Run it.** Start, restart and stop. Players get a warning and are saved before a stop. You can see who is online,
  how long it has been up, the address players use, and the server's live log.
- **Accounts.** See every account, make admins, ban and unban.
- **Let players in.** Choose this PC only, your home network or the internet. Then three steps: the Windows firewall,
  your router (UPnP, or by hand with the exact ports shown), and your public address, ready to copy. It warns you when
  your internet provider shares one address between many homes (CGNAT).
- **Away from the keyboard.** It keeps the PC awake while a server runs, starts with Windows, keeps running by the clock
  when the window is closed, starts a server again if it stops unexpectedly, saves players and characters every day,
  and restores a save.
- **A built-in guide** covers every step, including the Windows power and update settings for a PC that hosts while you
  are away.

| Away mode | The guide |
| --- | --- |
| ![Away mode](docs/servertool-away.png) | ![The built-in guide](docs/servertool-guide.png) |

Players join with [AC1Mod](https://www.mod-ac2.net/ac1/): **World › Custom server**, your address and port.

## Using it

1. Unzip the download anywhere and keep `AC1ModServerTool.exe` beside its `local-server` folder.
2. Start `AC1ModServerTool.exe`, press **New server**, and follow the **Guide** tab.

Each server lives in `%LOCALAPPDATA%\AC1ModServerTool\servers\<name>`. Its folder holds the server program, its
database, its logs and its saves.

## Building

Needs Visual Studio Build Tools with the Desktop development with C++ workload.

```
servertool\build.cmd
```

This builds `AC1ModServerTool.exe` in the repository root. To make the download, put the AC1999 server
(`local-server\Server`), MariaDB 11.4 (`local-server\mariadb`) and the 1999 world database dump
(`local-server\world-content.sql`) beside it, then run `python servertool\package.py 1.0.0`.

Two test modes run without showing a window:

- `AC1ModServerTool.exe --home <empty folder> --selftest <name> <port>` makes a server, starts it, saves, reads and
  changes accounts, crashes it on purpose, restarts it, stops it and restores a save. It writes `selftest.log` and
  exits with 0 when everything passes.
- `--shot <folder>` draws every page to a picture.

## What the download includes

- `AC1ModServerTool.exe`, built from this repository.
- The AC1999 server (GDLEnhanced), AGPL-3.0. Its source: [AC1999 server source](https://www.mod-ac2.net/ac1/AC1999-server-source.zip),
  upstream at [gitlab.com/adamplumb/ac1999](https://gitlab.com/adamplumb/ac1999).
- The MariaDB Community Server 11.4 programs it needs, GPL-2.0. Source at [mariadb.org](https://mariadb.org/download/).
- The 1999 world database the AC1999 server reads.

Created by A-Mad Studio / Othman Creativity.
