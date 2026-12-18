# Used by pick_mission.ps1 before every server start: waits until Epic's server answers (messages go to the server's
# window, not into pick_mission's answer).
# Why: a server registers with Epic once at its start. Without internet that fails, the game never tries again and the
# server hangs without a map (Escort on LB, 2026-12-16, started during a blackout). Gives up after -MaxMinutes, so a
# change at Epic can't keep the servers off for good.
param([string]$HostName = 'api.epicgames.dev', [int]$Port = 443, [double]$MaxMinutes = 60)
$t0 = Get-Date; $said = $false
while ($true) {
    $c = New-Object Net.Sockets.TcpClient
    try { $ok = $c.ConnectAsync($HostName, $Port).Wait(4000) -and $c.Connected } catch { $ok = $false } finally { $c.Close() }
    if ($ok) { if ($said) { [Console]::Error.WriteLine("$(Get-Date -Format 'HH:mm:ss') internet is back, starting the server") }; return }
    if (((Get-Date) - $t0).TotalMinutes -ge $MaxMinutes) { [Console]::Error.WriteLine("no answer from $HostName for $MaxMinutes minutes, starting the server anyway"); return }
    if (-not $said) { $said = $true; [Console]::Error.WriteLine("$(Get-Date -Format 'HH:mm:ss') no internet ($HostName does not answer): the server starts when it is back...") }
    Start-Sleep -Seconds 5
}
