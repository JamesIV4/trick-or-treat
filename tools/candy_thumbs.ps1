param(
    [switch]$Force, # re-render every candy, not only the ones without a thumbnail
    [string]$Godot = 'C:\GameDev\Godot_v4.7-stable_win64\Godot_v4.7-stable_win64_console.exe'
)
# Thumbnails of every candy model in the game catalog for the candy picker (tools\candy_picker.py):
# each one rendered in the engine on its own (--preview --icon: the real toon shader, night light,
# black background), then cropped square around the candy and saved to art\candy_thumbs\<id>.png.
# Off-screen and muted (tools\godot_bg.ps1); serialised with other Godot runs by the Godot lock.
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot\..").Path
$out = Join-Path $root 'art\candy_thumbs'
$raw = Join-Path $root 'builds\candy_thumbs_raw'
New-Item -ItemType Directory -Force $out, $raw | Out-Null
$catalog = Get-Content (Join-Path $root 'game\assets\catalog.json') -Raw | ConvertFrom-Json
$candies = @($catalog.assets | Where-Object { $_.id -like 'candy_*' -and $_.published -ne $false })
. "$PSScriptRoot\godot_bg.ps1"
. "$PSScriptRoot\godot_lock.ps1"
$done = 0
foreach ($c in $candies) {
    $thumb = Join-Path $out "$($c.id).png"
    if ((Test-Path $thumb) -and -not $Force) { continue }
    $model = Join-Path $root "game\assets\models\$($c.path).gltf"
    if (-not (Test-Path $model)) { Write-Warning "No model for $($c.id)"; continue }
    $shot = Join-Path $raw "$($c.id).png"
    $lock = Enter-GodotLock
    try {
        [void](Start-GodotBackground -Godot $Godot -Log "$shot.log" -TimeoutSec 120 -Arguments @(
            '--path', (Join-Path $root 'game'), '--', "--preview=res://assets/models/$($c.path).gltf", '--icon', "--capture=$shot"))
    } finally {
        Exit-GodotLock $lock
    }
    if (-not (Test-Path $shot)) { Write-Warning "Render failed for $($c.id) (see $shot.log)"; continue }
    & py -3.13 -I (Join-Path $PSScriptRoot 'candy_thumbs.py') $shot $thumb
    if ($LASTEXITCODE -ne 0) { throw "Cropping $($c.id) failed." }
    $done++
}
Write-Host "Candy thumbnails: $done rendered, $(@(Get-ChildItem $out -Filter '*.png').Count) in $out"
