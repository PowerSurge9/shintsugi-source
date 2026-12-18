# Used by server_loop.cmd before every server start: makes a one-mission copy of a server config.
# Why: with one mission and rotate_missions false the server quits by itself after the match (the game's own
# behaviour), and the loop starts it again. With a full list and rotate_missions true one process runs for days, and
# after about 3 days of uptime players get short freezes (found 2026-12-15).
# The order is kept between starts in run\<config>.state: randomize_missions true = every mission once in random
# order, then a new order; false = the order of the config.
# Prints the config to use, relative to the current folder: run\<config>, or the config itself if anything fails.
# Before that it waits for the internet (wait_internet.ps1): a server that starts without it hangs without a map.
param([Parameter(Mandatory = $true)][string]$Config)
$ErrorActionPreference = 'Stop'
try { & (Join-Path $PSScriptRoot 'wait_internet.ps1') | Out-Null } catch { [Console]::Error.WriteLine("wait_internet: $($_.Exception.Message)") }
try {
    $dir = (Get-Location).ProviderPath
    $utf8 = New-Object Text.UTF8Encoding($false)
    $cfg = [IO.File]::ReadAllText((Join-Path $dir $Config), $utf8) | ConvertFrom-Json
    $missions = @($cfg.missions)
    if (-not $missions.Count) { throw 'no missions in the config' }
    $list = ($missions | ForEach-Object { $_.mission }) -join ','

    $run = Join-Path $dir 'run'
    New-Item -ItemType Directory -Force -Path $run | Out-Null
    $stateFile = Join-Path $run ($Config + '.state')

    # state: line 1 = mission list it belongs to, line 2 = indexes still to play, line 3 = index played last
    $left = @(); $last = -1
    if (Test-Path -LiteralPath $stateFile) {
        $s = @([IO.File]::ReadAllLines($stateFile))
        if ($s.Count -ge 3 -and $s[0] -eq $list) {
            $left = @($s[1] -split ',' | Where-Object { $_ -match '^\d+$' } | ForEach-Object { [int]$_ } | Where-Object { $_ -lt $missions.Count })
            $last = [int]$s[2]
        }
    }
    if (-not $left.Count) {
        $left = @(0..($missions.Count - 1))
        if ($cfg.randomize_missions -and $left.Count -gt 1) {
            $left = @($left | Get-Random -Count $left.Count)
            if ($left[0] -eq $last) { $left = @($left[1..($left.Count - 1)]) + $last }   # not the same map twice in a row
        }
    }
    $pick = $left[0]
    $rest = @($left | Select-Object -Skip 1)

    $cfg.missions = @($missions[$pick])
    $cfg.rotate_missions = $false
    # ConvertTo-Json writes < > ' & as \u003c etc., which the server does not decode (broken names in the server list)
    $json = [regex]::Replace(($cfg | ConvertTo-Json -Depth 10), '\\u00(3c|3e|27|26)', { param($m) [string][char][Convert]::ToInt32($m.Groups[1].Value, 16) })
    [IO.File]::WriteAllText((Join-Path $run $Config), $json, $utf8)
    [IO.File]::WriteAllLines($stateFile, [string[]]@($list, ($rest -join ','), "$pick"), $utf8)
    "run\$Config"
} catch {
    [Console]::Error.WriteLine("pick_mission: $($_.Exception.Message) - using $Config as it is (no restart after a match)")
    $Config
}
