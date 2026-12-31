#Requires -Version 7.2
<#
.SYNOPSIS
Measures Windows editor builds in a new Ninja tree under out/performance.
.EXAMPLE
./tools/Measure-BuildPerformance.ps1 -Configuration Release -Jobs 12
.EXAMPLE
./tools/Measure-BuildPerformance.ps1 -Sccache C:/tools/sccache.exe
.EXAMPLE
./tools/Measure-BuildPerformance.ps1 -Configuration Release -PchPairs 3
#>
[CmdletBinding(DefaultParameterSetName = 'Cache')]
param(
    [ValidateSet('Debug', 'Release', 'RelWithDebInfo')]
    [string]$Configuration = 'Release',
    [ValidateRange(1, 256)]
    [int]$Jobs = 12,
    [Parameter(ParameterSetName = 'Cache')]
    [string]$Sccache,
    [Parameter(ParameterSetName = 'Compare', Mandatory)]
    [ValidateRange(1, 100)]
    [int]$PchPairs
)

$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$preset = 'x64-' + $Configuration.ToLowerInvariant()
$run = Join-Path $root "out/performance/$preset-$(Get-Date -Format yyyyMMdd-HHmmss-fff)"
$build = Join-Path $run 'build'
$null = Get-Command cmake, cl.exe, ninja -CommandType Application
if ($Sccache) {
    $Sccache = (Get-Command $Sccache -CommandType Application).Source
    # An inherited endpoint can redirect requests or reset another server's counters.
    $external = Get-ChildItem Env:SCCACHE_* | Where-Object Name -NotIn 'SCCACHE_DIR', 'SCCACHE_SERVER_PORT', 'SCCACHE_CONF'
    if ($external) {
        throw "Use a clean shell for cache measurements. Found $($external.Name -join ', ')."
    }
}

function Read-NinjaLog {
    $outputs = @{}
    $path = Join-Path $build '.ninja_log'
    if (Test-Path -LiteralPath $path) {
        foreach ($line in [IO.File]::ReadLines($path)) {
            $fields = $line.Split("`t")
            if ($fields.Count -ge 5 -and ($fields[3] -match '\.(obj|lib|exe|dll)$' -or
                $fields[3] -eq 'src/CMakeFiles/NeneEngineRuntime')) {
                $outputs[$fields[3]] = $line
            }
        }
    }
    return $outputs
}

function Invoke-Measurement([string]$Name, [string[]]$Arguments) {
    $before = Read-NinjaLog
    $log = Join-Path $run "$Name.log"
    Write-Host "Running $Name"
    $timer = [Diagnostics.Stopwatch]::StartNew()
    cmake @Arguments *> $log
    $timer.Stop()
    if ($LASTEXITCODE) { throw "$Name failed. See $log" }

    # Compare by output instead of line number because Ninja can compact its log.
    $after = Read-NinjaLog
    $edges = @(foreach ($output in $after.Keys) {
        if ($before[$output] -eq $after[$output]) { continue }
        $parts = $after[$output].Split("`t")
        [pscustomobject]@{ Output = $output; Milliseconds = [long]$parts[1] - [long]$parts[0] }
    })
    $edges | Sort-Object Milliseconds -Descending | Export-Csv "$run/$Name.csv"
    $row = [pscustomobject]@{
        Scenario = $Name
        Seconds = $timer.Elapsed.TotalSeconds.ToString('F3', [cultureinfo]::InvariantCulture)
        Objects = @($edges | Where-Object Output -Like '*.obj').Count
        TestObjects = @($edges | Where-Object Output -Like 'tests/*.obj').Count
        EditorLinkMs = [long]($edges | Where-Object Output -EQ 'src/NeneEngine.exe').Milliseconds
        EditorRuntimeMs = [long]($edges | Where-Object Output -EQ 'src/CMakeFiles/NeneEngineRuntime').Milliseconds
    }
    $row | Export-Csv "$run/summary.csv" -Append
    Write-Host "$Name $($row.Seconds) s, $($row.Objects) objects"
    if ($Name -match '(^|-)(source|header)$' -and !$row.Objects) {
        throw "No objects rebuilt for $Name. Check dependency tracking in $log"
    }
}

function Measure-Invalidation([string]$Name, [string]$Source) {
    $file = Get-Item -LiteralPath $Source
    $original = $file.LastWriteTimeUtc
    try {
        $file.LastWriteTimeUtc = [datetime]::UtcNow
        $probe = $file.LastWriteTimeUtc
        Invoke-Measurement $Name $editor
    }
    finally {
        # Do not revert the timestamp of a concurrent edit.
        if ([IO.File]::GetLastWriteTimeUtc($file.FullName) -eq $probe) {
            $file.LastWriteTimeUtc = $original
        }
    }
}

function Compare-PrecompiledHeaders {
    for ($pair = 1; $pair -le $PchPairs; $pair++) {
        $order = if ($pair % 2) { 'on', 'off' } else { 'off', 'on' }
        foreach ($mode in $order) {
            $prefix = "$pair-$mode"
            $disable = if ($mode -eq 'on') { 'OFF' } else { 'ON' }
            Invoke-Measurement "$prefix-configure" ($configure + @(
                "-DCMAKE_DISABLE_PRECOMPILE_HEADERS=$disable", '-DCMAKE_CXX_COMPILER_LAUNCHER='))
            Invoke-Measurement "$prefix-clean" ($editor + '--clean-first')
            $pch = @(Import-Csv "$run/$prefix-clean.csv" | Where-Object Output -Like '*/cmake_pch.cxx.obj')
            if (($pch.Count -gt 0) -ne ($mode -eq 'on')) { throw "Unexpected PCH state for $prefix" }
            Measure-Invalidation "$prefix-source" 'src/Scene/SceneSerializer.cpp'
            Measure-Invalidation "$prefix-header" 'include/ECS/World.h'
            Measure-Invalidation "$prefix-sol-header" "$build/vcpkg_installed/x64-windows/include/sol/sol.hpp"
            Invoke-Measurement "$prefix-tests" ($compile + 'check-tests')
        }
    }

    Import-Csv "$run/summary.csv" | Group-Object { $_.Scenario -replace '^\d+-', '' } | ForEach-Object {
        $values = @($_.Group.Seconds | ForEach-Object { [double]$_ } | Sort-Object)
        $middle = $values.Count -shr 1
        $median = ($values[$middle] + $values[$values.Count - 1 - $middle]) / 2
        [pscustomobject]@{ Scenario = $_.Name; MedianSeconds = $median.ToString('F3', [cultureinfo]::InvariantCulture) }
    } | Export-Csv "$run/medians.csv"
}

function Test-NinjaIncludes([string]$Name) {
    # GameTimer is built without PCH. A successful link can hide missing /showIncludes data.
    $object = Import-Csv "$run/$Name.csv" | Where-Object Output -Like '*/GameTimer.cpp.obj'
    if (!$object) { throw "GameTimer.cpp missing from $Name build" }
    $deps = ninja -C $build -t deps $object.Output
    if ($LASTEXITCODE) { throw "Could not inspect dependencies for $Name" }
    $deps | Set-Content "$run/$Name-deps.txt"
    if (!($deps -match '[\\/]Core[\\/]GameTimer\.h$')) {
        Write-Warning "$Name lost the GameTimer.h dependency. Do not reuse this build for incremental work."
    }
}

function Measure-Cache {
    $saved = @{}
    foreach ($key in 'SCCACHE_DIR', 'SCCACHE_SERVER_PORT', 'SCCACHE_CONF') {
        $saved[$key] = [Environment]::GetEnvironmentVariable($key)
    }
    $started = $false
    try {
        $env:SCCACHE_DIR = "$run/cache"
        $env:SCCACHE_CONF = "$run/sccache.toml"
        Set-Content $env:SCCACHE_CONF '' -Encoding utf8NoBOM
        $env:SCCACHE_SERVER_PORT = Get-Random -Minimum 49152 -Maximum 65536
        & $Sccache --version | Add-Content "$run/environment.txt"
        & $Sccache --start-server
        if ($LASTEXITCODE) { throw 'Could not start a dedicated sccache server.' }
        $started = $true
        Invoke-Measurement 'configure-cache' ($configure + @('-DCMAKE_DISABLE_PRECOMPILE_HEADERS=OFF', "-DCMAKE_CXX_COMPILER_LAUNCHER=$Sccache"))
        foreach ($phase in 'cold', 'warm') {
            & $Sccache --zero-stats | Out-Null
            if ($LASTEXITCODE) { throw 'Could not reset sccache counters.' }
            Invoke-Measurement "cache-$phase" ($editor + '--clean-first')
            & $Sccache --show-stats --stats-format=json > "$run/cache-$phase.json"
            if ($LASTEXITCODE) { throw 'Could not read sccache counters.' }
            Test-NinjaIncludes "cache-$phase"
        }
    }
    finally {
        if ($started) { & $Sccache --stop-server | Out-Null }
        foreach ($key in $saved.Keys) { [Environment]::SetEnvironmentVariable($key, $saved[$key]) }
    }
}

$originalLanguage = $env:VSLANG
Push-Location $root
try {
    # Building by directory skips the preset environment used for /showIncludes detection.
    $env:VSLANG = '1033'
    $null = New-Item -ItemType Directory -Path $run
    Write-Host "Results in $run"
    @(
        git rev-parse HEAD
        cmake --version
        ninja --version
        (Get-Command cl.exe).Source
        "Preset: $preset, jobs: $Jobs"
    ) | Set-Content "$run/environment.txt"

    $configure = @('--preset', $preset, '-B', $build)
    $compile = @('--build', $build, '--parallel', $Jobs, '--target')
    $editor = $compile + 'NeneEngine'
    if ($PchPairs) {
        Compare-PrecompiledHeaders
        return
    }
    Invoke-Measurement 'configure' ($configure + @('-DCMAKE_DISABLE_PRECOMPILE_HEADERS=OFF', '-DCMAKE_CXX_COMPILER_LAUNCHER='))
    Invoke-Measurement 'clean' $editor
    Test-NinjaIncludes 'clean'
    Invoke-Measurement 'unchanged' $editor
    Measure-Invalidation 'source' 'src/Core/GameTimer.cpp'
    Measure-Invalidation 'header' 'include/ECS/World.h'
    Invoke-Measurement 'tests' ($compile + 'check-tests')
    Invoke-Measurement 'editor-return' $editor
    Invoke-Measurement 'configure-no-pch' ($configure + '-DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON')
    Invoke-Measurement 'no-pch' ($editor + '--clean-first')
    if ($Sccache) { Measure-Cache }
}
finally {
    [Environment]::SetEnvironmentVariable('VSLANG', $originalLanguage)
    Pop-Location
}
