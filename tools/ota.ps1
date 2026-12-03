# OTA posodobitev figure prek WiFi.
#   .\tools\ota.ps1                       # build\claude_limit_display.bin -> clawd-display.local
#   .\tools\ota.ps1 -Target 192.168.1.50  # če .local ne deluje
param(
    [string]$Target = "clawd-display.local",
    [string]$Bin = ""
)
$root = Split-Path $PSScriptRoot -Parent
if (-not $Bin) { $Bin = Join-Path $root "build\claude_limit_display.bin" }
if (-not (Test-Path $Bin)) { throw "Ni firmware: $Bin (najprej idf.py build)" }
$m = Select-String -Path (Join-Path $root "sdkconfig") -Pattern '^CONFIG_CLAWD_OTA_TOKEN="(.+)"'
if (-not $m) { throw "CONFIG_CLAWD_OTA_TOKEN ni nastavljen v sdkconfig" }
$tok = $m.Matches[0].Groups[1].Value
Write-Host "Nalagam $Bin ($((Get-Item $Bin).Length) B) na $Target ..."
curl.exe --fail-with-body --max-time 120 -H "X-OTA-Token: $tok" --data-binary "@$Bin" "http://$Target/ota"
if ($LASTEXITCODE -ne 0) { throw "OTA ni uspel (curl $LASTEXITCODE)" }
