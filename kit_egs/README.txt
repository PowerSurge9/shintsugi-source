Shintsugi EGS - Shatterline mod for the Epic Games version
==========================================================

For Shatterline installed from the Epic Games Store (game build 98.0.27). The Steam version has its own mod
(Shintsugi); the two are separate downloads and do not share files.

IMPORTANT: the Epic version has NO PvP maps, and this mod doesn't contain them. Co-op Missions and Expeditions work
right away. For PvP and FFA servers you need the PvP map pack: the folder game01\levels\pvp from the Steam version of
Shatterline or from an older Epic Games copy. "PvP maps" below tells how to get it and install it.

Install
  1. Install Shatterline with the Epic Games Launcher (any folder) and close the game.
  2. Unpack this archive anywhere. If you have the PvP map pack (the pvp folder, or a .zip with it), put it into
     the unpacked shintsugi_egs folder, next to Install.cmd, so it is installed together with the mod.
  3. Double-click Install.cmd.
     It finds the game through the Epic Games Launcher. If it can't, it asks for the folder: in the launcher,
     Library > Shatterline > ... > Manage > the folder icon next to "Installation"; drag that folder into the
     window. Or drop the Shatterline folder onto Install.cmd.
  4. Start Shatterline from the Epic Games Launcher as usual. No launch options are needed.
  After an Epic update of the game, run Install.cmd again (it checks that the new build is supported).

What Install.cmd adds to the game folder (no file of the game is changed):
  Bin\version.dll             the mod itself
  game01\shintsugi_egs.pak    the mod's screens and scripts
  game01\levels\pvp\          the PvP maps, from the map pack (see "PvP maps")
On the first install (no saved skins and loadouts yet) it also sets the agents to their default skins; saved
choices that already exist are never changed. It writes install.log next to itself.

PvP maps
  The Epic version ships every co-op map but no PvP maps. Without them, joining a PvP or FFA server shows "map not
  installed" and takes you back to the main screen. The maps are files of the game, so the mod can't include them:
  you bring them as the PvP map pack, which is simply the game's pvp folder (29 maps, about 20 MB: folders like cqb,
  highpick, island, each with a level.pak).

  Where the pvp folder is
  - Steam version of Shatterline: in Steam, Library > right-click Shatterline > Manage > Browse local files. Open
    game01\levels: the folder pvp is there (usually
    C:\Program Files (x86)\Steam\steamapps\common\Shatterline\game01\levels\pvp).
  - An older Epic Games copy of Shatterline that still has PvP maps (a backup from before the update that removed
    them): <that Shatterline folder>\game01\levels\pvp.
  The current Epic version (98.0.27) has no pvp folder: it can't be the source.

  Prepare the map pack
  - Copy the pvp folder somewhere, or zip it: right-click pvp > Send to > Compressed (zipped) folder. The zip is the
    easy way to move it to another PC (a friend with the Steam version can make it for you).
  - Check: the pvp folder (or the zip) has the folder cqb with level.pak in it. Extra folders above it are fine.

  Install the map pack
  - Together with the mod: put the pvp folder or the .zip into the shintsugi_egs folder before you run
    Install.cmd.
  - Later: double-click InstallMaps.cmd and drag the pvp folder or the .zip into its window, or drop it onto
    InstallMaps.cmd. With the folder or zip already in the shintsugi_egs folder, InstallMaps.cmd finds it there.
  - By hand: copy the pvp folder to <Epic Shatterline>\game01\levels\pvp, so that
    ...\game01\levels\pvp\cqb\level.pak exists.
  Maps that are already in the game and were not added by this mod are never overwritten.

Uninstall
  Double-click Uninstall.cmd: it removes those files again (the maps only if Install.cmd or InstallMaps.cmd
  added them).
  Your progress stays in %LOCALAPPDATA%\Shatterline\EGS.

What the mod does
  - SERVER LIST: Play > SERVER LIST shows the community servers; join PvP, co-op and expedition servers.
  - Classic lobby with the agent line-up, perks, skins and armory, Esc/Options in a match, leaving matches.
  - Saved progress: materials, perk levels and carried gear are kept between sessions, in
    %LOCALAPPDATA%\Shatterline\EGS (separate from the Steam version's progress).
  - Your player name in matches (the Epic display name).
  - PvP HUD: scoreboard, respawn and spot keys, and the "killed by" card (who killed you, the head-to-head score).

Settings (optional): Bin\egs_mod.ini
  [player]
  nickname=YourName        the name other players see (default: your Epic display name)
  [ui]
  classic_lobby=0          the game's own lobby instead of the classic one

Problems
  - Double-click CollectLogs.cmd: it copies the logs below and your saved equipment into logs\<PC name>\<date>
    next to it. Zip that folder and send it with a report.
  - Logs: %LOCALAPPDATA%\Shatterline\EGS\egs_mod.log (the mod) and
    %USERPROFILE%\Saved Games\Shatterline\EGS\game\user\log\Game.log (the game). Send both with a report.
  - "Could not change the files": right-click Install.cmd > Run as administrator.

The package contains files of the game (Frag Lab): for people who own Shatterline.
