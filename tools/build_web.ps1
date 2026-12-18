param(
    [string]$Godot = 'C:\GameDev\Godot_v4.7-stable_win64\Godot_v4.7-stable_win64_console.exe',
    [string]$Emsdk = "$PSScriptRoot\..\builds\tools\emsdk",
    [string]$SCons = "$env:LOCALAPPDATA\Programs\Python\Python313\Scripts\scons.exe",
    [string]$OutputDirectory = "$PSScriptRoot\..\builds\web\export",
    [int]$Jobs = [Environment]::ProcessorCount,
    [switch]$Pages,
    # The threaded template: Godot mixes audio on its own thread (a long frame no longer cuts the
    # music) and WorkerThreadPool runs in parallel. Needs a cross-origin isolated page (COOP/COEP),
    # which OpenGame gives a release it sees using threads.
    [switch]$Threads
)
# Web (browser) build for OpenGame: opengame.json runs this as its build command.
#
# The desktop project is never touched. game\ is mirrored to builds\web\project, the native
# extension is built for wasm32 (Emscripten) from a mirror of native\src, and the copy is patched
# for the browser before Godot exports it with the dlink (GDExtension) no-threads web template:
#   - `instance uniform` becomes `uniform`, and the native code's set_instance_shader_parameter
#     calls are skipped: the Compatibility renderer that browsers get keeps instance uniforms in
#     one uniform buffer that WebGL caps far below what this neighbourhood needs (the toon
#     material renders white and every frame stalls otherwise). Per-instance tweaks (hit flash,
#     rim, wind, gloss, soft-body bends, fades) use the shader defaults on the web as a result.
#   - the window starts windowed: the page, not the game, goes fullscreen.
# Everything else that differs in a browser is in the game itself, behind OS.has_feature("web")
# (settings.gd's defaults and display options, hud.gd's menus, post_fx.gd's picture).
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot\..").Path
$work = Join-Path $root 'builds\web'
$stage = Join-Path $work 'project'
$log = Join-Path $work 'build.log'
if ($Threads) {
    # Its own object tree: SCons would otherwise rebuild everything on each switch of variant.
    $nativeWork = Join-Path $work 'native-threads'
    $template = Join-Path $env:APPDATA 'Godot\export_templates\4.7.stable\web_dlink_release.zip'
    $wasmName = 'totnative.web.template_release.wasm32.wasm'
} else {
    $nativeWork = Join-Path $work 'native'
    $template = Join-Path $env:APPDATA 'Godot\export_templates\4.7.stable\web_dlink_nothreads_release.zip'
    $wasmName = 'totnative.web.template_release.wasm32.nothreads.wasm'
}

foreach ($required in @($Godot, $SCons, (Join-Path $Emsdk 'emsdk_env.bat'), $template)) {
    if (-not (Test-Path -LiteralPath $required -PathType Leaf)) { throw "Required tool not found: $required" }
}
$version = & $Godot --version
if ($LASTEXITCODE -ne 0 -or $version -notmatch '^4\.7\.' -or $version -match '\.mono\.') {
    throw "Use the Godot 4.7 standard build for the web export (found: $version)."
}
New-Item -ItemType Directory -Force -Path $work, $nativeWork, $stage | Out-Null
[IO.File]::WriteAllText($log, "Web build $(Get-Date -Format s)`r`n")

function Invoke-Mirror([string]$From, [string]$To, [string[]]$Extra) {
    & robocopy $From $To /MIR /R:2 /W:1 /NFL /NDL /NJH /NJS /NP @Extra | Out-Null
    if ($LASTEXITCODE -ge 8) { throw "Copy failed ($LASTEXITCODE): $From -> $To" }
    $global:LASTEXITCODE = 0
}

# cmd does the redirecting, so a tool's stderr never reaches Windows PowerShell as an error record.
# The command line goes to cmd verbatim (Windows PowerShell mangles embedded quotes in arguments).
function Invoke-Logged([string]$CommandLine, [string]$Failure) {
    $info = New-Object Diagnostics.ProcessStartInfo
    $info.FileName = Join-Path $env:SystemRoot 'System32\cmd.exe'
    $info.Arguments = "/d /s /c `"$CommandLine >> `"$log`" 2>&1`""
    $info.UseShellExecute = $false
    $info.WorkingDirectory = (Get-Location).ProviderPath
    $process = [Diagnostics.Process]::Start($info)
    $process.WaitForExit()
    if ($process.ExitCode -ne 0) { Get-Content -LiteralPath $log -Tail 40 | Write-Host; throw "$Failure (exit $($process.ExitCode), see $log)" }
}

function Set-Patch([string]$Path, [string]$Old, [string]$New, [int]$Expected) {
    $text = [IO.File]::ReadAllText($Path)
    $count = ([regex]::Matches($text, [regex]::Escape($Old))).Count
    if ($count -ne $Expected) { throw "Web patch for $Path expected $Expected match(es) of '$Old', found $count. Update tools\build_web.ps1." }
    [IO.File]::WriteAllText($Path, $text.Replace($Old, $New), (New-Object Text.UTF8Encoding($false)))
}

$lock = $null
try {
    . "$PSScriptRoot\godot_lock.ps1"
    $lock = Enter-GodotLock

    Write-Host 'Staging a copy of the project for the web...'
    # Editor state stays behind; the wasm build below lands here. The Windows DLLs come along only
    # so the headless editor knows the native classes while it exports (they are not packed).
    $editorDll = Join-Path $root 'game\native\totnative.windows.template_debug.x86_64.dll'
    if (-not (Test-Path -LiteralPath $editorDll -PathType Leaf)) { throw "Build the desktop native extension first (native\BuildNative.ps1): $editorDll is missing." }
    Invoke-Mirror (Join-Path $root 'game') $stage @(
        '/XD', (Join-Path $root 'game\.godot\editor'), (Join-Path $root 'game\.godot\shader_cache'),
        (Join-Path $root 'game\.godot\mono'), (Join-Path $root 'game\.godot\exported'),
        '/XF', '*.a', '*.exp', '*.lib', '*.so', '*.old*', 'export_credentials.cfg', $wasmName)

    $shaderCount = 0
    foreach ($shader in Get-ChildItem -LiteralPath (Join-Path $stage 'shaders') -Filter '*.gdshader') {
        $text = [IO.File]::ReadAllText($shader.FullName)
        $found = [regex]::Matches($text, '(?m)^(\s*)instance uniform ')
        if ($found.Count -gt 0) {
            $shaderCount += $found.Count
            $text = [regex]::Replace($text, '(?m)^(\s*)instance uniform ', '$1uniform ')
            [IO.File]::WriteAllText($shader.FullName, $text, (New-Object Text.UTF8Encoding($false)))
        }
    }
    if ($shaderCount -eq 0) { throw 'Expected instance uniforms to convert for the web; found none. Update tools\build_web.ps1.' }
    $projectFile = Join-Path $stage 'project.godot'
    $projectText = [IO.File]::ReadAllText($projectFile)
    foreach ($section in @('rendering', 'display')) {
        if (([regex]::Matches($projectText, "(?m)^\[$section\]\r?$")).Count -ne 1) { throw "Unexpected $projectFile layout ([$section])." }
    }
    # The Compatibility renderer, and a windowed start: the desktop's fullscreen start would make the
    # page go fullscreen on the player's first click (the page has its own Fullscreen button).
    # Include ETC2 alongside S3TC for phones without desktop texture compression.
    # No MSAA in the browser (its anti-aliasing is post_fx.gd's FXAA): not even before the Options
    # apply, on the loading screen, or in scripted runs that skip them.
    $projectText = [regex]::Replace($projectText, '(?m)^\[rendering\]\r?$', "[rendering]`n`nrenderer/rendering_method.web=`"gl_compatibility`"`ntextures/vram_compression/import_etc2_astc=true`nanti_aliasing/quality/msaa_3d.web=0")
    $projectText = [regex]::Replace($projectText, '(?m)^\[display\]\r?$', "[display]`n`nwindow/size/mode.web=0")
    if ($Threads) {
        # The threaded build mixes audio on its own thread, so the big buffer that carries the
        # single-threaded mixer over long frames would only make the music's fades late.
        if (([regex]::Matches($projectText, '(?m)^driver/output_latency\.web=300\r?$')).Count -ne 1) { throw "Expected audio/driver/output_latency.web=300 in $projectFile." }
        $projectText = [regex]::Replace($projectText, '(?m)^driver/output_latency\.web=300(\r?)$', 'driver/output_latency.web=50$1')
    }
    [IO.File]::WriteAllText($projectFile, $projectText, (New-Object Text.UTF8Encoding($false)))
    $extension = Join-Path $stage 'native\totnative.gdextension'
    $extensionText = [IO.File]::ReadAllText($extension).TrimEnd()
    if ($extensionText -notmatch '(?m)^\[libraries\]' -or $extensionText -match 'web\.release') { throw "Unexpected $extension layout." }
    [IO.File]::WriteAllText($extension, "$extensionText`nweb.release.wasm32 = `"res://native/$wasmName`"`n", (New-Object Text.UTF8Encoding($false)))
    $presets = @'
[preset.0]

name="Web"
platform="Web"
runnable=true
dedicated_server=false
custom_features=""
export_filter="all_resources"
include_filter="*.json"
exclude_filter="assets/music/neighborhood.wav"
export_path=""
patches=PackedStringArray()
encryption_include_filters=""
encryption_exclude_filters=""
seed=0
encrypt_pck=false
encrypt_directory=false
script_export_mode=2

[preset.0.options]

custom_template/debug=""
custom_template/release=""
variant/extensions_support=true
variant/thread_support=false
vram_texture_compression/for_desktop=true
vram_texture_compression/for_mobile=true
html/export_icon=true
html/custom_html_shell=""
html/head_include=""
html/canvas_resize_policy=2
html/focus_canvas_on_start=true
html/experimental_virtual_keyboard=false
progressive_web_app/enabled=false
'@
    if ($Threads) { $presets = $presets.Replace('variant/thread_support=false', 'variant/thread_support=true') }
    [IO.File]::WriteAllText((Join-Path $stage 'export_presets.cfg'), $presets.Replace("`r`n", "`n"), (New-Object Text.UTF8Encoding($false)))

    Write-Host 'Building the native extension for wasm32...'
    # A separate tree: SCons writes objects beside the sources, so a shared tree would trade the
    # Windows objects for wasm ones on every build.
    Invoke-Mirror (Join-Path $root 'native\src') (Join-Path $nativeWork 'src') @('/XF', '*.o')
    # Setting an instance shader parameter reserves 16 slots in that same WebGL-capped buffer (4096
    # slots: 256 instances), even with no instance uniforms left to read them. The wind on the
    # neighbourhood's plants alone overflows it, which floods the console and stalls every frame.
    # The web build skips those calls; the shaders already use the uniforms' defaults.
    [IO.File]::WriteAllText((Join-Path $nativeWork 'src\web_compat.h'),
        "#pragma once`n// Web build only (tools\build_web.ps1): stands in for set_instance_shader_parameter.`ntemplate <typename... A> inline void tot_web_skip_instance_param(A &&...) {}`n")
    $callCount = 0
    foreach ($source in Get-ChildItem -LiteralPath (Join-Path $nativeWork 'src') -Recurse -Filter '*.cpp') {
        $text = [IO.File]::ReadAllText($source.FullName)
        $found = [regex]::Matches($text, '\b([A-Za-z_][\w\.\[\]]*)->set_instance_shader_parameter\(')
        if ($found.Count -gt 0) {
            $callCount += $found.Count
            $text = "#include `"web_compat.h`"`n" + [regex]::Replace($text, '\b([A-Za-z_][\w\.\[\]]*)->set_instance_shader_parameter\(', 'tot_web_skip_instance_param($1, ')
            if ($text.Contains('set_instance_shader_parameter(')) { throw "An instance shader parameter call in $($source.Name) has a form tools\build_web.ps1 does not rewrite." }
            [IO.File]::WriteAllText($source.FullName, $text, (New-Object Text.UTF8Encoding($false)))
        }
    }
    if ($callCount -eq 0) { throw 'Expected instance shader parameter calls to skip on the web; found none. Update tools\build_web.ps1.' }
    Copy-Item -LiteralPath (Join-Path $root 'native\SConstruct'), (Join-Path $root 'native\extension_api.json') -Destination $nativeWork -Force
    $bindings = Join-Path $nativeWork 'third_party\godot-cpp'
    if (-not (Test-Path -LiteralPath (Join-Path $bindings 'SConstruct'))) {
        Invoke-Mirror (Join-Path $root 'native\third_party\godot-cpp') $bindings @('/XF', '*.o', '*.a', '/XD', (Join-Path $root 'native\third_party\godot-cpp\bin'))
    }
    $revision = & git -C $bindings rev-parse HEAD
    if ($revision -ne '507ed9d840c01a3c5b2a39af8bb4000bfac30bf5') { throw "Unexpected godot-cpp revision in $bindings`: $revision" }
    $sconsLine = "`"$SCons`" platform=web arch=wasm32 threads=$(if ($Threads) { 'yes' } else { 'no' }) target=template_release custom_api_file=extension_api.json `"project_dir=$stage`" -j$Jobs"
    Push-Location $nativeWork
    try {
        Invoke-Logged "call `"$(Join-Path $Emsdk 'emsdk_env.bat')`" >nul 2>&1 && $sconsLine" 'Native wasm build failed.'
    } finally {
        Pop-Location
    }
    if (-not (Test-Path -LiteralPath (Join-Path $stage "native\$wasmName") -PathType Leaf)) { throw "The native build did not produce $wasmName." }

    Write-Host 'Importing assets and exporting the web build...'
    Invoke-Logged "`"$Godot`" --headless --path `"$stage`" --import" 'Godot asset import failed.'
    $export = Join-Path $work ('.export-tmp-' + [guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $export | Out-Null
    Invoke-Logged "`"$Godot`" --headless --path `"$stage`" --export-release Web `"$(Join-Path $export 'index.html')`"" 'Godot web export failed.'
    foreach ($name in @('index.html', 'index.js', 'index.wasm', 'index.side.wasm', 'index.pck', $wasmName)) {
        if (-not (Test-Path -LiteralPath (Join-Path $export $name) -PathType Leaf)) { throw "The web export is missing $name." }
    }

    # Show the same logo as startup.gd while the engine and game data download.
    # Keep this in the HTML so it paints even before the engine script loads.
    $html = Join-Path $export 'index.html'
    Copy-Item -LiteralPath (Join-Path $stage 'assets\ui\logo.png') -Destination (Join-Path $export 'index.png') -Force
    Set-Patch $html 'class="show-image--false' 'class="show-image--true' 1
    Set-Patch $html 'src="index.png" alt=""' 'src="index.png" alt="Halloween: Trick or Treat!" fetchpriority="high"' 1
    Set-Patch $html '</style>' @'
#status { visibility: visible; }
#status-splash.fullsize--true { width: min(86vw, 70.37vh); height: auto; }
#status-progress { width: min(62vw, 46vh); accent-color: #ffae52; }
</style>
'@ 1

    if ($Pages) {
        # The phone test page's measuring aids (tools\web_page_probe.js): frame timing for the scene
        # probe and a pixel-ratio trial. Nothing of it runs unless the address has ?probe or ?dpr=.
        $pageProbe = [IO.File]::ReadAllText((Join-Path $PSScriptRoot 'web_page_probe.js'))
        Set-Patch $html '</head>' "<script>`n$pageProbe</script>`n</head>" 1

        # Pages caches each URL independently. Keep the loader, game pack and native
        # module on one version even after a player refreshes an older installation.
        $files = Get-ChildItem -LiteralPath $export -File | Sort-Object Name
        $hashes = ($files | Get-FileHash -Algorithm SHA256).Hash -join ''
        $sha = [Security.Cryptography.SHA256]::Create()
        try {
            $version = [BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::ASCII.GetBytes($hashes))).Replace('-', '').Substring(0, 16).ToLowerInvariant()
        } finally {
            $sha.Dispose()
        }
        $bundle = Join-Path $export "game-$version"
        New-Item -ItemType Directory -Path $bundle | Out-Null
        foreach ($file in $files) {
            if ($file.Name -ne 'index.html') { Move-Item -LiteralPath $file.FullName -Destination $bundle }
        }
        Set-Patch $html '<head>' "<head><base href=`"game-$version/`">" 1
        New-Item -ItemType File -Path (Join-Path $export '.nojekyll') | Out-Null
    }

    $output = [IO.Path]::GetFullPath($OutputDirectory)
    if (Test-Path -LiteralPath $output) { Remove-Item -LiteralPath $output -Recurse -Force }
    Move-Item -LiteralPath $export -Destination $output
    $size = (Get-ChildItem -LiteralPath $output -File -Recurse | Measure-Object -Sum Length).Sum / 1MB
    Write-Host ('Web build ready: {0} ({1:N0} MB)' -f $output, $size)
} finally {
    if ($lock) { Exit-GodotLock $lock }
    Get-ChildItem -LiteralPath $work -Directory -Force -Filter '.export-tmp-*' -ErrorAction SilentlyContinue | Remove-Item -Recurse -Force
}
