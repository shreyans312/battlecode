param(
    [string]$Baseline = '0114cd8', [string]$Map = '*.map', [int]$GamesPerMap = 2,
    [string]$BaselineRepo = $PSScriptRoot
)

if ($GamesPerMap -lt 2 -or $GamesPerMap % 2) { throw 'GamesPerMap must be a positive even number' }

$bot = Split-Path -Parent $MyInvocation.MyCommand.Path
$maps = Join-Path (Split-Path -Parent $bot) 'maps'
$old = Join-Path ([System.IO.Path]::GetTempPath()) "battlecode-$Baseline-$([guid]::NewGuid().ToString('N'))"

Remove-Item -Recurse -Force -ErrorAction Ignore $old
New-Item -ItemType Directory $old | Out-Null
git -C $BaselineRepo archive $Baseline | tar -xf - -C $old
if ($LASTEXITCODE) { throw "Could not export baseline $Baseline" }

$wins = 0
$losses = 0
$draws = 0
try {
    Get-ChildItem $maps -Filter $Map | Sort-Object Name | ForEach-Object {
        for ($round = 1; $round -le $GamesPerMap / 2; $round++) {
            foreach ($currentIsA in $true, $false) {
                $bots = if ($currentIsA) { @($bot, $old) } else { @($old, $bot) }
                $output = & unswbc run --no-replay --no-debug $_.FullName @bots 2>&1 | Out-String
                if ($LASTEXITCODE) { throw "Match failed on $($_.Name)" }

                $winner = if ($output -match 'team A wins') { 'A' } elseif ($output -match 'team B wins') { 'B' } else { 'draw' }
                $current = if ($currentIsA) { 'A' } else { 'B' }
                if ($winner -eq 'draw') { $draws++ }
                elseif ($winner -eq $current) { $wins++ }
                else { $losses++ }
                Write-Host "$($_.Name) game=$round current=$current winner=$winner"
            }
        }
    }
} finally {
    Remove-Item -Recurse -Force -ErrorAction Ignore $old
}

Write-Host "current vs $Baseline`: $wins wins, $losses losses, $draws draws"
if ($losses -gt $wins) { exit 1 }
