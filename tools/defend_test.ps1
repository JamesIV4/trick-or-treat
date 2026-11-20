param(
    [string[]]$Tests = @('plumbing', 'siege'),   # --defend-test=<name> for each
    [int]$Seed = 101,
    [switch]$Build,                              # build the native extension first (a locked DLL is moved aside)
    [string[]]$Extra = @(),
    [string]$Godot = 'C:\GameDev\Godot_v4.7-stable_win64\Godot_v4.7-stable_win64_console.exe'
)
# Defend Town Hall headless checks (docs/design/defend-town-hall.md, section 13), under the shared Godot lock.
#   tools\defend_test.ps1 -Build -Tests plumbing,siege
# Exits 1 if any check fails or a test does not finish. Full logs: native\defend_<test>.log
$ErrorActionPreference = 'Continue'
$root = (Resolve-Path "$PSScriptRoot\..").Path
. "$root\tools\godot_lock.ps1"
$lock = Enter-GodotLock
$bad = 0
try {
    if ($Build) {
        $env:PATH = "C:\msys64\mingw64\bin;$env:PATH"
        $dll = "$root\game\native\totnative.windows.template_debug.x86_64.dll"
        if (Test-Path $dll) {
            try { $s = [IO.File]::Open($dll, 'Open', 'ReadWrite', 'None'); $s.Dispose() }
            catch { Rename-Item $dll ("totnative.windows.template_debug.x86_64.dll.old{0}.dll" -f (Get-Date -Format 'HHmmss')) }
        }
        Push-Location "$root\native"
        & scons platform=windows use_mingw=yes mingw_prefix= target=template_debug custom_api_file=extension_api.json -j8 *> build_defend.log
        $code = $LASTEXITCODE
        Pop-Location
        if ($code -ne 0) {
            Select-String -Path "$root\native\build_defend.log" -Pattern 'error' | Select-Object -First 30 | ForEach-Object { $_.Line }
            throw 'native build failed'
        }
        Write-Output 'build ok'
    }
    foreach ($t in $Tests) {
        $log = "$root\native\defend_$t.log"
        $t0 = Get-Date
        & $Godot --headless --path "$root\game" -- "--seed=$Seed" "--defend-test=$t" '--stream-fps=60' '--no-lightning' @Extra *> $log
        $exit = $LASTEXITCODE
        Write-Output ("== {0}: godot exit {1} in {2:N1} s" -f $t, $exit, ((Get-Date) - $t0).TotalSeconds)
        Select-String -LiteralPath $log -Pattern 'DEFEND_TEST|SCRIPT ERROR' | ForEach-Object { $_.Line }
        $fails = @(Select-String -LiteralPath $log -Pattern 'DEFEND_TEST check FAIL|SCRIPT ERROR').Count
        $done = @(Select-String -LiteralPath $log -Pattern 'DEFEND_TEST \S+ done').Count
        if ($fails -gt 0 -or $done -eq 0 -or $exit -ne 0) { $bad++ }
    }
} finally {
    Exit-GodotLock $lock
}
if ($bad -gt 0) { Write-Output "DEFEND TESTS: $bad test(s) failed"; exit 1 } else { Write-Output 'DEFEND TESTS: all passed' }
