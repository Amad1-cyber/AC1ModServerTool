"""Packages AC1ModServerTool for download: the tool, the AC1999 server, the MariaDB programs it needs and the 1999 world.

usage, from the AC1 MOD folder:  python servertool/package.py [version]
Writes build/servertool-release/AC1ModServerTool-<version>/ (a folder to test with AC1TOOL_PACKAGE) and
build/servertool-release/AC1ModServerTool-<version>.zip. The October 1999 game's portal.dat and cell.dat are never
packaged: the tool copies them from the host's own game folder.
"""
import hashlib
import shutil
import sys
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

app = Path(__file__).resolve().parents[1]
version = sys.argv[1] if len(sys.argv) > 1 else "1.0.0"
name = f"AC1ModServerTool-{version}"
out = app / "build" / "servertool-release"
stage = out / name
lan = app / "local-server"

MARIADB_PROGRAMS = ("mariadbd.exe", "mysqld.exe", "mariadb.exe", "mariadb-admin.exe", "mariadb-dump.exe", "mariadb-install-db.exe")

README = f"""AC1ModServerTool {version}
Host your own Asheron's Call 1 (AC1999) server on Windows: make it, run it, let players in, and keep it running while
you are away from the keyboard.

1. Keep this folder together (AC1ModServerTool.exe beside its local-server folder). Put it anywhere, for example
   in your AC1Mod folder or in Documents.
2. Start AC1ModServerTool.exe and press New server. It needs your own October 1999 Asheron's Call: it finds your game
   folder by itself, or press Choose... beside Your 1999 game and pick portal.dat. It copies portal.dat and
   cell.dat from there; your game is never changed.
3. The Guide tab explains everything else: becoming the admin, letting friends in over your home network or the
   internet, and settings for hosting while you are away.

Players join with AC1Mod (https://www.mod-ac2.net/ac1/): World > Custom server, your address and port.

What is inside
- AC1ModServerTool.exe: the tool (source: https://github.com/Amad1-cyber/AC1ModServerTool).
- local-server\\Server: the AC1999 server (GDLEnhanced), AGPL-3.0, see LICENSES\\AC1999-Server-LICENSE.txt.
  Its source: https://www.mod-ac2.net/ac1/AC1999-server-source.zip and https://gitlab.com/adamplumb/ac1999
- local-server\\mariadb: MariaDB Community Server 11.4 programs, GPL-2.0, see LICENSES\\MariaDB-COPYING.txt.
  Its source: https://mariadb.org/download/ (source tarballs for 11.4).
- local-server\\world-content.sql: the 1999 world database (weenies, landblocks, spawns) the AC1999 server reads.
- No files of the game itself are included.

Created by A-Mad Studio / Othman Creativity.
"""


def copy(source, target):
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(source, target)


def server_files():
    root = lan / "Server"
    for path in sorted(root.rglob("*")):
        if not path.is_file():
            continue
        rel = path.relative_to(root)
        parts = {p.lower() for p in rel.parts}
        low = path.name.lower()
        if "logs" in parts or low in ("server.cfg", "debug_server.cfg") or path.suffix.lower() in (".dat", ".pem", ".log", ".pdb"):
            continue
        yield path, Path("local-server/Server") / rel


def mariadb_files():
    root = lan / "mariadb"
    for program in MARIADB_PROGRAMS:
        yield root / "bin" / program, Path("local-server/mariadb/bin") / program
    for dll in sorted((root / "bin").glob("*.dll")):
        yield dll, Path("local-server/mariadb/bin") / dll.name
    share = root / "share"
    for path in sorted(share.glob("*.sql")):
        yield path, Path("local-server/mariadb/share") / path.name
    for folder in ("english", "charsets"):
        for path in sorted((share / folder).rglob("*")):
            if path.is_file():
                yield path, Path("local-server/mariadb/share") / path.relative_to(share)
    for doc in ("COPYING", "CREDITS", "README.md", "THIRDPARTY"):
        yield root / doc, Path("local-server/mariadb") / doc


def main():
    if stage.exists():
        shutil.rmtree(stage)
    files = [(app / "AC1ModServerTool.exe", Path("AC1ModServerTool.exe")),
             (lan / "world-content.sql", Path("local-server/world-content.sql")),
             (lan / "AC1999-Server-LICENSE.txt", Path("LICENSES/AC1999-Server-LICENSE.txt")),
             (lan / "mariadb" / "COPYING", Path("LICENSES/MariaDB-COPYING.txt"))]
    files += list(server_files()) + list(mariadb_files())
    for source, target in files:
        assert source.is_file(), source
        assert source.suffix.lower() != ".dat", source
        copy(source, stage / target)
    (stage / "README.txt").write_text(README.replace("\n", "\r\n"), encoding="utf-8", newline="")
    archive = out / f"{name}.zip"
    with ZipFile(archive, "w", ZIP_DEFLATED, compresslevel=9) as package:
        for path in sorted(stage.rglob("*")):
            if path.is_file():
                package.write(path, Path(name) / path.relative_to(stage))
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    total = sum(p.stat().st_size for p in stage.rglob("*") if p.is_file())
    print(f"{archive} {archive.stat().st_size / 1048576:.1f} MB (unpacked {total / 1048576:.1f} MB), sha256 {digest}")


if __name__ == "__main__":
    main()
