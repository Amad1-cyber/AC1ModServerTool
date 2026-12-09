/* The Guide page: how to make a server, let players in, and keep it running at the keyboard and away from it.
   Rich text: \cf1 gold, \cf2 silver, \cf3 white, \cf4 grey. */
#include "tool.h"

#define H1(t) "\\pard\\sb120\\sa60\\f1\\fs40\\cf1\\b " t "\\b0\\par\n"
#define H2(t) "\\pard\\sb300\\sa90\\f1\\fs30\\cf1\\b " t "\\b0\\par\n"
#define P(t) "\\pard\\sa110\\sl300\\slmult1\\f0\\fs21\\cf2 " t "\\par\n"
#define STEP(n, t) "\\pard\\fi-400\\li400\\sa90\\sl300\\slmult1\\f0\\fs21\\cf1\\b " n "\\b0\\tab\\cf2 " t "\\par\n"
#define DOT(t) "\\pard\\fi-300\\li560\\sa70\\sl290\\slmult1\\f0\\fs21\\cf1 \\'95\\tab\\cf2 " t "\\par\n"
#define NOTE(t) "\\pard\\sa110\\sl290\\slmult1\\f0\\fs19\\cf4\\i " t "\\i0\\par\n"
#define B(t) "\\cf3\\b " t "\\b0\\cf2 "

static const char rtf[] =
"{\\rtf1\\ansi\\ansicpg1252\\deff0"
"{\\fonttbl{\\f0\\fswiss Segoe UI;}{\\f1\\froman Palatino Linotype;}}"
"{\\colortbl;\\red212\\green169\\blue55;\\red196\\green200\\blue208;\\red238\\green239\\blue243;\\red130\\green134\\blue143;}\n"
H1("The AC1ModServerTool Guide")
P("Host your own Asheron's Call world. This guide takes you from nothing to a server your friends can join, and then "
  "shows how to keep it running while you play, and while you are away from the keyboard (AFK).")

H2("1.  Make your server")
STEP("1", "Press " B("New server") " on the left.")
STEP("2", "Give it a " B("server name") " (only you see it) and a " B("world name") " (players see it when they sign in).")
STEP("3", "Keep the suggested " B("game port") ", unless you know you want another. The server also uses the next port up "
          "(for example 9500 " B("and") " 9501).")
STEP("4", "Choose " B("who can join") ": This PC only, My home network, or The internet. You can change it later.")
STEP("5", "Press " B("Create server") ". It copies the AC1999 server program, makes a private database and loads the 1999 "
          "world. That takes about a minute and about 500 MB of disk. When it is done, it starts by itself.")
P("When the dot beside its name turns gold and it says " B("Online") ", the world is up.")
NOTE("The server needs portal.dat and cell.dat from your own October 1999 Asheron's Call. AC1ModServerTool finds your game "
     "folder by itself (or press Choose... beside Your 1999 game and pick portal.dat) and copies the two files; your game is "
     "never changed.")

H2("2.  Play on it yourself, and become its admin")
STEP("1", "Open " B("AC1Mod") ". Under " B("World") " choose " B("Custom server") ".")
STEP("2", "Address " B("127.0.0.1") ", and the server's game port (shown on the Overview page). Enter any account name and "
          "password, and press " B("PLAY") ". The first sign-in makes the account, with that password.")
STEP("3", "In AC1ModServerTool open " B("Players") ", pick your account and press " B("Make admin") ". Sign out of the game and in "
          "again: now every @ command works for you.")
NOTE("Make an account when someone new signs in is on by default. Turn it off on the Overview page once everyone has an account, "
     "if you want a closed server.")

H2("3.  Let other players in")
P(B("Players on your home network: ") "choose " B("My home network") " on the Internet page. Press " B("Allow through the "
  "firewall") " (Windows asks you once for permission). Players use AC1Mod, " B("World: Join a LAN game") " or " B("Custom server")
  ", with this PC's home address and the port. Both are shown on the Internet page.")
P(B("Players anywhere on the internet: ") "choose " B("The internet") ", then do the three steps on the Internet page:")
STEP("1", B("Windows Firewall.") " Press " B("Allow through the firewall") ". If Windows ever showed its own firewall question "
          "for GDLEnhanced and it was refused, allow GDLEnhanced in Windows Security, under Firewall & network protection.")
STEP("2", B("Your router.") " Press " B("Open the ports (UPnP)") ". Most home routers allow it. If yours says no, open your "
          "router's page in a browser (often 192.168.1.1 or 192.168.0.1). Find " B("Port Forwarding") " and send " B("UDP") " for "
          "the game port and the next one to this PC's home address. While you are there, reserve that address for this PC "
          "(often called DHCP reservation), so the rule keeps working.")
STEP("3", B("Your address.") " Press " B("Find my public address") ". Give your players the address and the port, or press "
          B("Copy") " and paste it to them. In AC1Mod they choose " B("Custom server") ", type both, sign in and press PLAY.")
NOTE("Your public address can change from time to time (your internet provider decides). Check it again before telling friends. "
     "A free dynamic DNS name can stand in for it.")

H2("4.  If friends cannot connect")
DOT("Is the server " B("Online") " (a gold dot)? Look at its Live log on the Overview page for errors.")
DOT("Does " B("Who can join") " say The internet, and did you " B("restart") " the server after changing it?")
DOT("Firewall step shows " B("Allowed") "? Router step shows " B("Open") "? Both ports must be " B("UDP") ".")
DOT("Testing with your own public address from inside your own home often fails, even when everything works. Ask a friend to "
    "try, or test from a phone using mobile data (not your Wi-Fi), with the PC's public address.")
DOT(B("CGNAT.") " If the Internet page says your router's internet address is not your public address, your provider shares "
    "one address between many homes, and opening ports cannot work. Ask your provider for a public IPv4 address (often free "
    "or cheap). Or use a private network app such as Tailscale, ZeroTier or Radmin VPN: you and your players join the same "
    "network, you choose My home network, and players connect to this PC's address in that app.")
DOT("Another program on the same port? Choose another game port on the Overview page, save, and restart.")

H2("5.  While you are at the keyboard")
DOT("The " B("Overview") " page shows the state, the players online, how long it has been up, the address players use and the "
    "server's live log.")
DOT(B("Stop") " asks the server to close properly: players get a warning (Warning before a stop, 15 seconds unless you change "
    "it), their characters are saved, then the server and its database close. " B("Restart") " does the same and starts it again.")
DOT("Change the world name, welcome message, port and other settings on the Overview page and press " B("Save settings") "; "
    "they take effect at the next start.")
DOT("You can play on the same PC that hosts the server. It runs quietly in the background, with no windows of its own.")
DOT("Closing the window keeps everything running, by the clock (the notification area). Double-click the gold icon to come back. "
    "To really quit, right-click it and choose " B("Quit") ".")

H2("6.  While you are away from the keyboard (AFK)")
P("Open the " B("Away mode") " page, then check these once:")
STEP("1", B("Keep this PC awake while a server runs.") " Windows will not go to sleep while a server is running. The screen can "
          "still turn off, which is fine.")
STEP("2", B("Start AC1ModServerTool when I sign in to Windows.") " After a restart, the tool starts quietly by the clock as soon as "
          "you sign in, and starts every server marked " B("Start it when AC1ModServerTool opens") ".")
STEP("3", B("Start it again by itself if it stops") " (Overview page, on by default). If the server or its database ever stops "
          "unexpectedly, it starts again after 10 seconds, then 30 seconds, 1, 5 and 15 minutes if it keeps failing.")
STEP("4", B("Save players and characters every day") " at the hour you choose (4 in the morning by default). The last 7 saves are "
          "kept in the server's backups folder. You can also restart the servers after the daily save, which keeps a long-running "
          "server fresh.")
STEP("5", "Press " B("Go away now") ". The window hides; your servers keep running.")
P(B("Windows settings for a PC that hosts while you are away:"))
DOT(B("Power:") " Settings > System > Power > Screen and sleep: when plugged in, put the device to sleep after " B("Never") ".")
DOT(B("Laptop:") " Control Panel > Power Options > Choose what closing the lid does: " B("Do nothing") " when plugged in. "
    "Keep it plugged in.")
DOT(B("Lock, do not sign out:") " press Windows + L when you leave. Signing out, restarting or shutting down stops your servers.")
DOT(B("Windows Update:") " Settings > Windows Update > Advanced options > " B("Active hours") ", so it does not restart while "
    "people play. Before a long trip you can pause updates for a week or two.")
DOT(B("After a power cut or forced restart,") " the PC waits at the sign-in screen and your servers start as soon as you sign in. "
    "If the PC lives at home where only you can reach it, Windows can sign you in automatically (for example with Microsoft's "
    "free Autologon tool). Only do that on a PC nobody else can touch.")
DOT(B("Checking from far away:") " Windows Remote Desktop or Chrome Remote Desktop lets you look at this window from another "
    "computer or a phone.")
DOT(B("Network:") " a cable is steadier than Wi-Fi for a server.")

H2("7.  Saves and restoring")
DOT(B("Save now") " (Away mode page) saves the picked server's accounts, characters and everything players own, while it runs.")
DOT(B("Restore a save...") " puts a stopped server back to a save. A copy of the world as it is just before is kept first, "
    "named before-restore-..., so a restore can be undone the same way.")
DOT("Saves are plain .sql files in the server's " B("backups") " folder (Open saves folder). Copy them to a USB stick or a cloud "
    "folder now and then. The 1999 world itself never changes, so only the saves matter.")

H2("8.  Where things are")
DOT("Each server lives in its own folder: " B("%LOCALAPPDATA%\\\\AC1ModServerTool\\\\servers\\\\<name>") " (Open folder on the "
    "Overview page). It holds the server program, its database, its logs and its saves.")
DOT("The server program and the 1999 world come from the " B("local-server") " folder beside AC1ModServerTool.exe, in your AC1Mod "
    "folder. Your AC1Mod LAN and online worlds are never touched.")
DOT("Everything the tool does is written to the Activity list on the Away mode page, and kept in activity.log.")
DOT(B("Remove") " (left) sends a stopped server's folder to the Recycle Bin.")

H2("9.  Being a good host")
DOT("Tell your players the rules of your world, and make only people you trust admins.")
DOT("Each server can limit how many players sign in from one address (Players per address).")
DOT("Use " B("Ban") " on the Players page for anyone who spoils the fun.")
NOTE("AC1ModServerTool runs the AC1999 server, an open-source re-creation of the 1999 Asheron's Call server. Players need their own "
     "copy of the 1999 game and AC1Mod.")
"}";

const char *guide_rtf(void)
{
    return rtf;
}
