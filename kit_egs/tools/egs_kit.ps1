# Shintsugi EGS (Shatterline mod for the Epic Games version) - install / uninstall.
# Run through Install.cmd / Uninstall.cmd. Finds Shatterline in the Epic Games Launcher's install list (any folder,
# not only the default one), checks the game build, and ADDS the mod's files; no file of the game is changed:
#   Bin\version.dll             the mod (server list, joining, saved progress, classic lobby, player name)
#   game01\shintsugi_egs.pak    the mod's UI and scripts (server list screen, lobby, HUD, kill card)
#   game01\levels\pvp\...       the PvP maps (the Epic game ships without them). The mod doesn't contain them: the
#                               player brings a map pack, the pvp folder (game01\levels\pvp of a Steam or older Epic
#                               install) as a folder or a .zip. Install takes it when it lies in the mod's folder;
#                               InstallMaps.cmd (Mode Maps) takes it from anywhere (dropped, dragged or put there)
# Writes install.log next to Install.cmd (or to %TEMP% when that folder is read-only).
param(
    [ValidateSet('Install', 'Uninstall', 'Maps')] [string]$Mode = 'Install',
    # The Shatterline folder (contains Bin\Shatterline.exe); found from the Epic Games Launcher when empty
    [string]$Game = '',
    # Mode Maps: the map pack (a pvp folder or a .zip with it, at any depth); empty = one in the mod's folder,
    # else asked
    [string]$From = '',
    # Install even when the game build is not the one this mod was made for
    [switch]$Force
)
$ErrorActionPreference = 'Stop'
$kit = Split-Path $PSScriptRoot                  # the folder with Install.cmd, Bin, game01
$EpicAppName = 'b0a22af4cd3247a8b2a036db6534f89a'  # Shatterline in the Epic Games Store
# Bin\Shatterline.exe of the Epic build the DLL was made for (98.0.27, Epic "315.publisher.rel098")
$KnownExe = @{ 'c1af7bab10bde8e291b2461e316ed2fe41602fab1c149db5e3b04b718b3f5fdf' = '98.0.27 (Epic rel098)' }
$DllMarker = 'EGS mod starting'                  # a text only our version.dll contains
$MapsMarker = 'shintsugi_egs_maps.txt'           # in game01\levels\pvp when this kit put the maps there

$log = Join-Path $kit "$($Mode.ToLower()).log"
try { [IO.File]::WriteAllText($log, '') } catch { $log = Join-Path $env:TEMP "shintsugi_egs_$($Mode.ToLower()).log" }
function Say([string]$text) { Write-Host $text; Add-Content -Path $log -Value $text -Encoding UTF8 }
Say "Shintsugi EGS $Mode  $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')"

function Test-GameFolder([string]$dir) { $dir -and (Test-Path -LiteralPath (Join-Path $dir 'Bin\Shatterline.exe')) -and (Test-Path -LiteralPath (Join-Path $dir 'game01')) }

# The Epic Games Launcher lists every installed game with its folder in LauncherInstalled.dat, and keeps one
# manifest per game (*.item) in Data\Manifests; both are JSON
function Find-EpicGame {
    $pd = $env:ProgramData
    $dat = Join-Path $pd 'Epic\UnrealEngineLauncher\LauncherInstalled.dat'
    if (Test-Path -LiteralPath $dat) {
        try {
            $list = (Get-Content -LiteralPath $dat -Raw | ConvertFrom-Json).InstallationList
            foreach ($e in $list) {
                if ($e.AppName -eq $EpicAppName -and (Test-GameFolder $e.InstallLocation)) { Say "Found in the Epic Games Launcher list: $($e.InstallLocation)"; return $e.InstallLocation }
            }
        } catch { Say "Could not read ${dat}: $($_.Exception.Message)" }
    }
    $man = Join-Path $pd 'Epic\EpicGamesLauncher\Data\Manifests'
    if (Test-Path -LiteralPath $man) {
        foreach ($f in Get-ChildItem -LiteralPath $man -Filter '*.item' -ErrorAction SilentlyContinue) {
            try {
                $m = Get-Content -LiteralPath $f.FullName -Raw | ConvertFrom-Json
                if (($m.AppName -eq $EpicAppName -or $m.MainGameAppName -eq $EpicAppName -or $m.DisplayName -eq 'Shatterline') -and (Test-GameFolder $m.InstallLocation)) {
                    Say "Found in the Epic Games Launcher manifests: $($m.InstallLocation)"; return $m.InstallLocation
                }
            } catch { }
        }
    }
    return ''
}

# A levels\pvp folder: one folder per map with its level.pak (cqb is in every build)
function Test-MapsFolder([string]$dir) { $dir -and (Test-Path -LiteralPath (Join-Path $dir 'cqb\level.pak')) }

# Does the zip hold a map pack (an entry .../cqb/level.pak)? Checked before unpacking anything
function Test-MapsZip([string]$zip) {
    try {
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        $a = [IO.Compression.ZipFile]::OpenRead($zip)
        try { return [bool]($a.Entries | Where-Object { ('/' + $_.FullName.Replace('\', '/')) -match '/cqb/level\.pak$' } | Select-Object -First 1) }
        finally { $a.Dispose() }
    } catch { return $false }
}

# The pvp folder inside what the player gave: the pvp folder itself (any name), a folder or .zip that holds it at
# any depth (pvp\, levels\pvp\, game01\levels\pvp\, a root folder above those). A zip is unpacked to $script:mapsTemp
$script:mapsTemp = ''
function Resolve-MapsSource([string]$from) {
    $from = ($from -replace '"', '').Trim().TrimEnd('\')
    if (-not $from -or -not (Test-Path -LiteralPath $from)) { return '' }
    if (-not (Get-Item -LiteralPath $from).PSIsContainer) {
        if ($from -notmatch '\.zip$' -or -not (Test-MapsZip $from)) { return '' }
        $script:mapsTemp = Join-Path $env:TEMP ('shintsugi_egs_maps_' + [guid]::NewGuid().ToString('N'))
        [IO.Compression.ZipFile]::ExtractToDirectory($from, $script:mapsTemp)
        $from = $script:mapsTemp
    }
    if (Test-MapsFolder $from) { return $from }
    $hit = Get-ChildItem -LiteralPath $from -Recurse -Depth 5 -Filter 'level.pak' -File -ErrorAction SilentlyContinue |
        Where-Object { $_.Directory.Name -eq 'cqb' } | Select-Object -First 1
    if ($hit) { return $hit.Directory.Parent.FullName }
    return ''
}

# A map pack the player put into the mod's folder (next to Install.cmd): a folder or a .zip
function Find-KitMaps {
    foreach ($d in Get-ChildItem -LiteralPath $kit -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -notin 'Bin', 'game01', 'tools', 'logs' }) {
        $p = Resolve-MapsSource $d.FullName
        if ($p) { return $p }
    }
    foreach ($z in Get-ChildItem -LiteralPath $kit -Filter '*.zip' -File -ErrorAction SilentlyContinue) {
        if (Test-MapsZip $z.FullName) { Say "Map pack found: $($z.Name)"; return (Resolve-MapsSource $z.FullName) }
    }
    return ''
}

function Remove-MapsTemp { if ($script:mapsTemp) { Remove-Item -LiteralPath $script:mapsTemp -Recurse -Force -ErrorAction SilentlyContinue; $script:mapsTemp = '' } }

# Copies the maps into the game's game01\levels\pvp. Only when the game has none, or when this kit put them there
# (marker); maps that came from somewhere else are left alone
function Install-Maps([string]$src) {
    if ((Resolve-Path -LiteralPath $src).Path.TrimEnd('\') -eq [IO.Path]::GetFullPath($pvp).TrimEnd('\')) { Say 'Those are the maps this game already has: nothing to copy'; return }
    $ours = Test-Path -LiteralPath (Join-Path $pvp $MapsMarker)
    if ((Test-MapsFolder $pvp) -and -not $ours) { Say 'The game already has PvP maps (not added by this mod): left as they are'; return }
    New-Item -ItemType Directory -Force -Path $pvp | Out-Null
    $n = 0
    foreach ($f in Get-ChildItem -LiteralPath $src -Recurse -File) {
        $dst = Join-Path $pvp $f.FullName.Substring($src.Length + 1)
        New-Item -ItemType Directory -Force -Path (Split-Path $dst) | Out-Null
        Copy-Item -LiteralPath $f.FullName -Destination $dst -Force
        $n++
    }
    Set-Content -LiteralPath (Join-Path $pvp $MapsMarker) -Encoding ASCII -Value "The PvP maps in this folder were added by the Shintsugi EGS mod from $src (Uninstall.cmd removes the folder)."
    Say "Installed the PvP maps: $n files from $src"
}

function Say-NoMaps {
    Say 'PvP maps: not installed. The Epic version has no PvP maps, so PvP and FFA servers can''t be played yet;'
    Say 'Co-op Missions and Expeditions work. To add the maps, get the PvP map pack and run InstallMaps.cmd'
    Say '(README.txt, "PvP maps").'
}

if (-not $Game) { $Game = Find-EpicGame }
if (-not $Game) {
    Say 'Shatterline was not found in the Epic Games Launcher.'
    Say 'In the Epic Games Launcher: Library, Shatterline, the three dots, Manage, the folder icon next to "Installation".'
    $Game = Read-Host 'Drag that folder into this window and press Enter (or just Enter to stop)'
}
$Game = ($Game -replace '"', '').Trim().TrimEnd('\')
if (-not (Test-GameFolder $Game)) {
    Say "That is not the Shatterline folder (it must contain Bin\Shatterline.exe and game01): '$Game'"
    exit 1
}
Say "Game folder: $Game"
if (Get-Process -Name Shatterline -ErrorAction SilentlyContinue) {
    Say "Shatterline is running. Close the game, then run $Mode.cmd again."
    exit 1
}
$bin = Join-Path $Game 'Bin'
$g01 = Join-Path $Game 'game01'
$pvp = Join-Path $g01 'levels\pvp'
$dll = Join-Path $bin 'version.dll'
function Test-OurDll([string]$path) { (Test-Path -LiteralPath $path) -and ((Select-String -LiteralPath $path -Pattern $DllMarker -SimpleMatch -Quiet -Encoding Default) -eq $true) }

# Copies that earlier test builds of this mod left in the game folder (backups of the DLL and pak, a swapped map)
function Remove-Leftovers {
    foreach ($f in @(Get-ChildItem -LiteralPath $bin -Filter 'version.dll.v*' -ErrorAction SilentlyContinue) +
                   @(Get-ChildItem -LiteralPath $g01 -Filter 'shintsugi_egs.pak.*' -ErrorAction SilentlyContinue | Where-Object { $_.Name -ne 'shintsugi_egs.pak' }) +
                   @(Get-ChildItem -LiteralPath $pvp -Recurse -Filter 'level.pak.steam*' -ErrorAction SilentlyContinue)) {
        Remove-Item -LiteralPath $f.FullName -Force
        Say "Removed old test copy $($f.FullName.Substring($Game.Length + 1))"
    }
}

try {
    if ($Mode -eq 'Install') {
        $hash = (Get-FileHash -LiteralPath (Join-Path $bin 'Shatterline.exe') -Algorithm SHA256).Hash.ToLower()
        if ($KnownExe.ContainsKey($hash)) {
            Say "Game build: $($KnownExe[$hash])"
        } else {
            Say "This game build is not the one the mod was made for (Shatterline.exe SHA256 $hash)."
            Say 'The mod changes the game in memory at fixed places; on another build it can crash the game.'
            if (-not $Force) {
                $a = Read-Host 'Install anyway? (y/N)'
                if ($a -notmatch '^[yY]') { Say 'Not installed.'; exit 1 }
            }
            Say 'Installing anyway.'
        }
        Remove-Leftovers
        # Only one version.dll can be loaded: another mod's one is kept under another name
        if ((Test-Path -LiteralPath $dll) -and -not (Test-OurDll $dll)) {
            Move-Item -LiteralPath $dll -Destination "$dll.other" -Force
            Say 'Another mod''s Bin\version.dll was kept as Bin\version.dll.other'
        }
        Copy-Item -LiteralPath (Join-Path $kit 'Bin\version.dll') -Destination $dll -Force
        Say 'Installed Bin\version.dll'
        Copy-Item -LiteralPath (Join-Path $kit 'game01\shintsugi_egs.pak') -Destination (Join-Path $g01 'shintsugi_egs.pak') -Force
        Say 'Installed game01\shintsugi_egs.pak'
        # PvP maps: from a map pack in the mod's folder; else the game's own stay as they are
        $packed = Find-KitMaps
        if ($packed) {
            try { Install-Maps $packed } finally { Remove-MapsTemp }
        } elseif (Test-MapsFolder $pvp) {
            Say 'PvP maps: installed'
        } else {
            Say-NoMaps
        }
        # Agents' default skins: the mod's offline inventory gives most agents a non-default outfit (Malva outfit04,
        # Kite outfit07, ...); the game's own default is outfit01 (assets/items/operatives/<agent>.item, Epic 98.0.27).
        # The first install writes them as the saved choice. An existing save (the player's own choices) is never
        # changed. The game saves only the slots that were changed, one entry per agent, in this format.
        $save = Join-Path $env:LOCALAPPDATA 'Shatterline\EGS\game\selected_items.savedata'
        if (Test-Path -LiteralPath $save) {
            Say 'Saved skins and loadouts found: kept as they are'
        } else {
            $agents = 'a_mongoose', 'a_orbit', 'h_ram', 'h_strix', 'm_malva', 'm_pill', 's_brisa', 's_kite'
            $entries = foreach ($a in $agents) {
                "        {`n            `"item_name`": `"$a`",`n            `"slots`": [`n" +
                "                { `"slot_name`": `"outfit`", `"item_name`": `"${a}_outfit01`" }`n            ]`n        }"
            }
            $text = "{`n    `"item_links`": [`n" + ($entries -join ",`n") + "`n    ]`n}`n"
            New-Item -ItemType Directory -Force -Path (Split-Path $save) | Out-Null
            [IO.File]::WriteAllText($save, $text, (New-Object Text.UTF8Encoding $false))
            Say "Agents set to their default skins (first install): $save"
        }
        Say ''
        Say 'Done. Start Shatterline from the Epic Games Launcher as usual and open Play to pick a server.'
        Say 'No launch options are needed. After an Epic update of the game, run Install.cmd again.'
    } elseif ($Mode -eq 'Maps') {
        $src = ''
        if ($From) {
            $src = Resolve-MapsSource $From
            if (-not $src) { Say "No PvP maps found in '$From'"; exit 1 }
        } else {
            $src = Find-KitMaps
        }
        while (-not $src) {
            Say 'Where is the PvP map pack? The pvp folder, or a .zip with it (README.txt, "PvP maps", tells how to get it).'
            $a = Read-Host 'Drag it into this window and press Enter (or just Enter to stop)'
            if (-not $a) { Say 'PvP maps not installed.'; exit 1 }
            $src = Resolve-MapsSource $a
            if (-not $src) { Say "No PvP maps found there (the pvp folder has a folder cqb with level.pak in it): '$a'" }
        }
        try { Install-Maps $src } finally { Remove-MapsTemp }
        Say ''
        Say 'Done. PvP and FFA servers can be played now.'
    } else {
        Remove-Leftovers
        $g = Join-Path $g01 'shintsugi_egs.pak'
        if (Test-Path -LiteralPath $g) { Remove-Item -LiteralPath $g -Force; Say 'Removed game01\shintsugi_egs.pak' }
        if (Test-OurDll $dll) { Remove-Item -LiteralPath $dll -Force; Say 'Removed Bin\version.dll' }
        if ((Test-Path -LiteralPath "$dll.other") -and -not (Test-Path -LiteralPath $dll)) {
            Move-Item -LiteralPath "$dll.other" -Destination $dll -Force; Say 'Put back the other mod''s Bin\version.dll'
        }
        if (Test-Path -LiteralPath (Join-Path $pvp $MapsMarker)) {
            Remove-Item -LiteralPath $pvp -Recurse -Force; Say 'Removed the PvP maps (game01\levels\pvp)'
        }
        Say ''
        Say 'Done. The game is back to how the Epic Games Launcher installed it.'
        Say "Your progress is kept in $env:LOCALAPPDATA\Shatterline\EGS (delete that folder to start over)."
    }
} catch {
    Say ''
    Say "Could not change the files in the game folder: $($_.Exception.Message)"
    Say "Right-click $Mode.cmd and choose ""Run as administrator""."
    exit 1
}
exit 0
