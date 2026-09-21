$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$maps = Join-Path (Split-Path -Parent $root) 'maps'

Get-ChildItem -LiteralPath $maps -Filter '*.map' | Sort-Object Name | ForEach-Object {
    Write-Host "Testing $($_.Name)"
    & unswbc run --no-replay --no-debug $_.FullName $root $root
    if ($LASTEXITCODE) { throw "Match failed on $($_.Name)" }
}
