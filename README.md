# Shintsugi – source code

Source of the compiled code and the scripts in **Shintsugi**, a fan-made mod that restores Shatterline after its online
services were shut down: https://www.nexusmods.com/shatterline/mods/2

Shintsugi 新継ぎ = Shatterline + kintsugi: the broken game joined together again.

This repository contains everything in the downloads that is code: the DLL, the `.cmd` scripts and the asset
catalog updater (a PowerShell script with two C# files). The other files are game data in the game's own resource
format, `.pak` (Lumberyard pak, zip-based): UI layouts, Lua scripts, item definitions, skins, textures and texts.
They are not part of this repository.

Current versions: **2026.12.16** (Steam), **Shintsugi EGS 2026.12.02** (Epic Games Store, see
[Shintsugi EGS](#shintsugi-egs-epic-games-store-version)).

## The downloads and their code

| Download (Nexus file) | Code in it | Data in it |
|---|---|---|
| `Shintsugi_2026.12.16.zip` (main file) | `Bin\version.dll` ([offline_profile](offline_profile)), `Install.cmd`, `Uninstall.cmd`, `CollectLogs.cmd` ([kit](kit)), `catalog\` ([catalog](catalog)) | `game01\shintsugi.pak` |
| `Shintsugi_Server_2026.12.16.zip` (Shintsugi Server Mod) | `InstallServer.cmd`, `UninstallServer.cmd`, `restart\server_loop.cmd`, `restart\pick_mission.ps1`, `restart\wait_internet.ps1` ([kit_server](kit_server)), `catalog\` ([catalog](catalog)) | `game01\shintsugi_server.pak` |
| `Shintsugi_Skins_<pack>_<version>.zip` (skin packs: 2026.12.16 for the four new or updated ones, 2026.11.11 for the others; the same Install/Uninstall scripts, the 2026.11.11 ones hold the earlier catalog updater of commit 716f36a) | `Install.cmd`, `Uninstall.cmd` ([kit_skin_pack](kit_skin_pack)), `server\InstallServer.cmd`, `server\UninstallServer.cmd` ([kit_server](kit_server)), `catalog\` and `server\catalog\` ([catalog](catalog)) | `game01\shintsugi_skins_<pack>.pak`, `server\game01\shintsugi_skins_<pack>_server.pak` |
| `Shintsugi_Lite_2026.12.16.zip` (Shintsugi Lite) | none | `game01\shintsugi.pak` |
| `Shintsugi_EGS_2026.12.02.zip` (Shintsugi EGS, Epic Games Store version) | `Bin\version.dll` ([egs_mod](egs_mod)), `Install.cmd`, `InstallMaps.cmd`, `Uninstall.cmd`, `CollectLogs.cmd`, `tools\egs_kit.ps1` ([kit_egs](kit_egs)) | `game01\shintsugi_egs.pak` |

Every download also has a `README.txt` and a `SHA256SUMS.txt` (the checksums of its files). The skin packs hold no
DLL: they need the main file's `version.dll`.

## What's here

| Path | In the downloads as | What it is |
|---|---|---|
| `offline_profile/offline_profile.cpp` | `Bin\version.dll` | The mod's DLL (see below) |
| `offline_profile/version.def` | | Export list: the 17 functions of Windows' `version.dll`, forwarded to the real one |
| `offline_profile/badges.inc` | | The game's badge ids (icons, backgrounds) the DLL knows |
| `offline_profile/build.ps1` | | Build script |
| `scripts/private_keys.ps1`, `custom/private_items.txt` | | Used by `build.ps1 -Public`: badges the public build shows but doesn't own |
| `kit/Install.cmd`, `kit/Uninstall.cmd` | same names (main file) | Copy / remove `Bin\version.dll` and `game01\shintsugi.pak` in the game folder; Uninstall also removes the skin packs. Both first copy the saves (`%LOCALAPPDATA%\Shatterline`) to a new folder in `%LOCALAPPDATA%\Shatterline_backups` and change nothing if that copy fails |
| `kit/CollectLogs.cmd` | same name (main file) | Zips the mod's and the game's log files for bug reports |
| `kit/README.txt`, `kit/CHANGELOG.txt` | same names (main file) | The player README and changelog |
| `kit_server/InstallServer.cmd`, `kit_server/UninstallServer.cmd` | same names (Server Mod; `server\` in each skin pack) | Copy / remove the server pak(s) in a Shatterline Dedicated Server's `game01` folder; refuse while a server runs |
| `kit_server/restart/server_loop.cmd`, `kit_server/restart/pick_mission.ps1`, `kit_server/restart/wait_internet.ps1` | `restart\` (Server Mod) | Optional start script for server hosts: restarts the server after every match (`pick_mission.ps1` picks the next mission of the config); before each start `wait_internet.ps1` waits until the internet is reachable |
| `kit_server/README.txt` | `README.txt` (Server Mod) | The server README |
| `kit_skin_pack/Install.cmd`, `kit_skin_pack/Uninstall.cmd` | same names (skin packs) | Copy / remove one `game01\shintsugi_skins_<pack>.pak`; Install refuses without the main mod |
| `kit_skin_pack/README.txt` | `README.txt` (skin packs) | Template: `{TITLE}`, `{PACK}` and the contents are filled in per pack |
| `catalog/UpdateCatalog.ps1`, `catalog/AssetCatalog.cs`, `catalog/ObjectStream.cs` | `catalog\` (main file, Server Mod, skin packs) | The asset catalog updater (see below) |

## What the DLL does (Steam)

`version.dll` is a proxy DLL. `Shatterline.exe` loads it from its `Bin` folder instead of the Windows one. Every
`version.dll` export jumps to the same function in `%SystemRoot%\System32\version.dll`. On load (only inside
`Shatterline.exe`, and only for the exact game build it was made for; any other build is left untouched):

- adds the game's own launch options for the classic lobby and server browser (`AddLaunchOptions`)
- hooks game functions in memory to keep progression in `%LOCALAPPDATA%\Shatterline\offline_profile.json`:
  wallet, bought perks, carried expedition gear, chosen badge
- shows the after-match screens the offline game skips
- skin packs: makes the items of the installed `shintsugi_skins_*.pak` files owned, adds their icon lists, and
  for a player without a pack shows the hero's default outfit or part in place of the pack's one
- squads with Steam friends through the Steam API (`steam_api64.dll`) the game already loads
- PvP pre-match screen: fills the original team list (teammates, chosen operative, Ready) from the game's own data
- equipment guard: an equipped item that is not installed (e.g. a removed skin pack) affects only that item, not
  the saved equipment of every agent; keeps `selected_items.savedata.bak` (a copy from the start of each session) and,
  when the game emptied the saved equipment (it was started without the mod), puts it back from that copy
- leaves out unfinished and test items of the game files (not owned)

The public build has no network code of its own. The source also holds the author's unfinished code for a stats
server (`SHINTSUGI_WEB`, `SHINTSUGI_AUTH`); `build.ps1 -Public` (`PUBLIC_RELEASE`) leaves all of it out, and the
shipped DLL has none of it. It writes files only in `%LOCALAPPDATA%\Shatterline` (profile, its backup, its log,
`selected_items.savedata.bak` and its restore, and generated copies of two game config files in `generated\`), reads the mod's own paks and the game's files
through the game's file system, and touches nothing outside the game process.

## What the asset catalog updater does

`game01\assetcatalog.pak` is the game's index of its models (path -> asset id). The game finds a model only when it
is listed there, so the installers add the models of the Shintsugi paks to it, the way the game's developers
listed their own. `UpdateCatalog.ps1 -Game01 <game01 folder>`:

1. loads `ObjectStream.cs` and `AssetCatalog.cs` with `Add-Type` (they read and write the catalog's binary format,
   AzFramework AssetRegistry in an ObjectStream);
2. keeps the game's own catalog once as `assetcatalog.pak.orig`;
3. writes a new `assetcatalog.pak`: the game's own entries plus one per `.dynamicslice` / `.cgf` / `.motion` / `.spawner` in
   `game01\shintsugi*.pak`, and a marker file `shintsugi_catalog.txt` listing them;
4. with no Shintsugi model left (after uninstalling), puts the game's own catalog back.

It only reads and writes files in the `game01` folder it is given. No network access, no other files.

## Building the DLL

1. Download the llvm-mingw toolchain **llvm-mingw-20261020-ucrt-x86_64** (zip) from
   https://github.com/mstorsjo/llvm-mingw/releases and unpack it into `tools\llvm-mingw\` next to `offline_profile`,
   so that `tools\llvm-mingw\llvm-mingw-20261020-ucrt-x86_64\bin\x86_64-w64-mingw32-clang++.exe` exists.
2. In PowerShell, in this folder:
   ```powershell
   .\offline_profile\build.ps1 -Public
   ```
   This builds `offline_profile\out\public\version.dll`, the file shipped in the download.
   Without `-Public` it builds the author's own variant (it also owns the two badges listed in
   `custom\private_items.txt`).

**Comparing with the shipped DLL:** the rebuild has the same size (515,584 bytes for 2026.12.16) and differs only
in a few bytes (8 for 2026.12.16), both build times: the PE header's TimeDateStamp (offset 0x80) and the time in the log line
`Shatterline Offline Profile starting (built <date> <time>)` (`__DATE__ __TIME__`). Checked 2026-12-18.
Shipped `Bin\version.dll` of 2026.12.16: SHA-256 `cfbf7cb676f3a002284f9fff06fc919e9f87eb675cc2506e1437c004483d5fb7`.

The `.cmd` and `.ps1` scripts and the `.cs` files are plain text and run as they are (the `.cs` files are compiled
by PowerShell's `Add-Type` when the updater runs).

## Shintsugi EGS (Epic Games Store version)

The Epic Games Store build of Shatterline (98.0.27) is a different executable from the Steam one, so it has its own
DLL and installer. Download: `Shintsugi_EGS_2026.12.02.zip`, one folder `shintsugi_egs\`.

| Path | In the download as | What it is |
|---|---|---|
| `egs_mod/egs_mod.cpp` | `Bin\version.dll` | The Epic DLL (see below) |
| `egs_mod/version.def` | | Export list: the 17 functions of Windows' `version.dll`, forwarded to the real one |
| `egs_mod/build.ps1` | | Build script |
| `kit_egs/Install.cmd`, `kit_egs/Uninstall.cmd`, `kit_egs/InstallMaps.cmd` | same names | Run `tools\egs_kit.ps1` with `-Mode Install`, `Uninstall` or `Maps` |
| `kit_egs/tools/egs_kit.ps1` | `tools\egs_kit.ps1` | The installer (see below) |
| `kit_egs/CollectLogs.cmd` | same name | Copies the mod's and the game's log files into `logs\` next to it, for bug reports |
| `kit_egs/README.txt`, `kit_egs/CHANGELOG.txt` | same names | The player README and changelog |

Every file of `kit_egs` is stored byte for byte as shipped: its SHA-256 matches the download's `SHA256SUMS.txt`.

### What the Epic DLL does

Same proxy design as the Steam DLL: every `version.dll` export jumps to `%SystemRoot%\System32\version.dll`. On load,
only inside `Shatterline.exe` and only for the Epic build it was made for (PE TimeDateStamp `0x68E77A43` and image
size checked; any other build is left untouched), it patches and hooks the game in memory to:

- show the community server list: it searches the EOS sessions the community servers publish, through the EOS SDK
  (`EOSSDK-Win64-Shipping.dll`) the game itself has loaded, with the game's own EOS platform; the game then joins the
  chosen server itself;
- turn on the classic lobby (the game's own launch options, as the Steam DLL does) and the console;
- keep progression in `%LOCALAPPDATA%\Shatterline\EGS\offline_profile.json` (wallet, bought perks, mission materials,
  carried expedition gear), a copy of the Steam DLL's offline profile with the Epic addresses;
- keep the Epic game's saved data apart from the Steam version's (`Shatterline\EGS\` save folders);
- use the Epic display name as the player name;
- when a server plays a map that is not installed, leave the server and show a message box instead of crashing;
- write a log, `%LOCALAPPDATA%\Shatterline\EGS\egs_mod.log` (also the call stacks of a crash or of a freeze).

It has no network code of its own (the server list and joining use the game's EOS SDK and the game's own
networking), starts no programs, does not touch the registry, and writes files only in
`%LOCALAPPDATA%\Shatterline\EGS`. An optional `Bin\egs_mod.ini` is read for three settings (a player name of one's own,
classic lobby off, a debug auto-join).

### What the installer does

`tools\egs_kit.ps1`, started by the `.cmd` files with `powershell -ExecutionPolicy Bypass -File`:

- finds the game folder in the Epic Games Launcher's list of installed games
  (`%ProgramData%\Epic\UnrealEngineLauncher\LauncherInstalled.dat`), or takes the folder it is given;
- refuses while Shatterline runs; warns (and asks) when `Shatterline.exe` is not the build the mod was made for;
- **Install:** copies `Bin\version.dll` and `game01\shintsugi_egs.pak` into the game folder (another mod's
  `version.dll` is kept as `version.dll.other`); on a first install writes the agents' default skins as the saved
  choice; installs a PvP map pack when the player put one next to it;
- **Maps:** copies the PvP map pack the player brings (the `game01\levels\pvp` folder of their own Steam or older Epic
  copy, or a zip of it) into `game01\levels\pvp`. The mod ships no maps;
- **Uninstall:** removes the mod's files (and maps it installed), puts back another mod's `version.dll`, keeps the
  player's progress.

No network access; it reads and writes only the game folder, the map pack it is given, a temporary folder for an
unzipped map pack, and `%LOCALAPPDATA%\Shatterline\EGS`.

### Building the Epic DLL

Toolchain as above (`tools\llvm-mingw\llvm-mingw-20261020-ucrt-x86_64`), then in PowerShell, in this folder:

```powershell
.\egs_mod\build.ps1
```

This builds `egs_mod\out\version.dll`. The rebuild has the same size as the shipped one (385,024 bytes for
2026.12.02) and differs only in its two build times: the PE header's TimeDateStamp (offset 0x80) and the time in the
log line `Shatterline EGS mod starting (built <date> <time>)`. Checked 2026-12-04.
Shipped `Bin\version.dll` of Shintsugi EGS 2026.12.02: SHA-256
`47aca8b384c45f7c79442504a4f35f9940e3c76d5c740efbca9aaa33271a4fa5`.

## Not affiliated

A fan-made project, not affiliated with or endorsed by Frag Lab.
