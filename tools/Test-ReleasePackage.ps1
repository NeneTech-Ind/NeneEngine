#Requires -Version 5.1
<#
.SYNOPSIS
Checks a Windows NeneEngine release ZIP and its optional symbols ZIP, then runs the smoke and crash tests.

.EXAMPLE
.\tools\Test-ReleasePackage.ps1 -PackagePath .\out\package\NeneEngine-1.2.1-win64.zip -ExpectedVersion 1.2.1

.EXAMPLE
.\tools\Test-ReleasePackage.ps1 -PackagePath .\out\package\NeneEngine-1.2.1-win64.zip `
    -SymbolsPackagePath .\out\package\NeneEngine-1.2.1-win64-symbols.zip -ExpectedVersion 1.2.1
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true, Position = 0)]
    [ValidateNotNullOrEmpty()]
    [string]$PackagePath,

    [ValidateRange(1, 3600)]
    [int]$TimeoutSeconds = 60,

    [ValidatePattern('^[0-9]+\.[0-9]+\.[0-9]+$')]
    [string]$ExpectedVersion,

    [ValidateNotNullOrEmpty()]
    [string]$SymbolsPackagePath,

    [ValidatePattern('\A(?:[0-9a-f]{40}|[0-9a-f]{64})\z')]
    [string]$ExpectedSha,

    [ValidateNotNullOrEmpty()]
    [string]$DiagnosticsDirectory
)

$ErrorActionPreference = 'Stop'

function Read-ZipBuildInfo($Zip, [string]$ArchiveName, [string]$RootFile) {
    $entries = @($Zip.Entries | Where-Object Name -EQ 'build-info.json')
    $rootEntries = @($Zip.Entries | Where-Object Name -EQ $RootFile)
    if ($entries.Count -ne 1 -or $rootEntries.Count -ne 1) {
        throw "Expected one build-info.json and one $RootFile in '$ArchiveName'."
    }

    $rootEntry = $rootEntries[0]
    $rootPath = $rootEntry.FullName.Substring(0, $rootEntry.FullName.Length - $rootEntry.Name.Length)
    if ($entries[0].FullName -cne "${rootPath}build-info.json") {
        throw "Expected build-info.json next to $RootFile in '$ArchiveName'."
    }

    $stream = $entries[0].Open()
    $buffer = [System.IO.MemoryStream]::new()
    try {
        $stream.CopyTo($buffer)
        $bytes = $buffer.ToArray()
        $json = [System.Text.Encoding]::UTF8.GetString($bytes)
        [pscustomobject]@{
            RootPath = $rootPath
            Metadata = ConvertFrom-Json -InputObject $json -ErrorAction Stop
            Base64 = [Convert]::ToBase64String($bytes)
        }
    }
    catch {
        throw "Could not read build-info.json in '${ArchiveName}': $($_.Exception.Message)"
    }
    finally {
        $buffer.Dispose()
        $stream.Dispose()
    }
}

function Invoke-EngineTest([System.IO.FileInfo]$Executable, [string]$Arguments, [string]$LocalAppData, [int]$ExpectedExitCode) {
    $null = New-Item -ItemType Directory -Path $LocalAppData
    $startInfo = [System.Diagnostics.ProcessStartInfo]::new()
    $startInfo.FileName = $Executable.FullName
    $startInfo.WorkingDirectory = $Executable.DirectoryName
    $startInfo.Arguments = $Arguments
    $startInfo.UseShellExecute = $false
    $startInfo.CreateNoWindow = $true
    $startInfo.WindowStyle = 'Hidden'
    $startInfo.RedirectStandardError = $true
    $startInfo.EnvironmentVariables['LOCALAPPDATA'] = $LocalAppData
    $engine = [System.Diagnostics.Process]::Start($startInfo)
    try {
        $stderr = $engine.StandardError.ReadToEndAsync()
        if (-not $engine.WaitForExit($TimeoutSeconds * 1000)) {
            if (-not $engine.HasExited) {
                $engine.Kill()
                $engine.WaitForExit()
            }
            throw "NeneEngine $Arguments timed out after $TimeoutSeconds seconds."
        }
        if ($engine.ExitCode -ne $ExpectedExitCode) {
            $details = $stderr.GetAwaiter().GetResult().Trim()
            throw "NeneEngine $Arguments exited with $($engine.ExitCode), expected $ExpectedExitCode.`n$details"
        }
    }
    finally {
        $engine.Dispose()
    }
}

$archive = Get-Item -LiteralPath $PackagePath
if ($archive -isnot [System.IO.FileInfo] -or $archive.Extension -ne '.zip') {
    throw "Expected a ZIP file at '$PackagePath'."
}
if ($archive.Name -notmatch '^NeneEngine-([0-9]+\.[0-9]+\.[0-9]+)-win64\.zip$') {
    throw "Expected a release archive named NeneEngine-X.Y.Z-win64.zip, found '$($archive.Name)'."
}
$archiveVersion = $Matches[1]
if ($ExpectedVersion -and $archiveVersion -ne $ExpectedVersion) {
    throw "ZIP version '$archiveVersion' does not match expected release version '$ExpectedVersion'."
}

Add-Type -AssemblyName System.IO.Compression.FileSystem
$runtimeZip = [System.IO.Compression.ZipFile]::OpenRead($archive.FullName)
try {
    $runtimeBuildInfo = Read-ZipBuildInfo $runtimeZip $archive.Name 'NeneEngine.exe'
    # Keep the release inventory independent of the build machine's vcpkg directory.
    $requiredDlls = @(
        'GraphicsEngineD3D12_64r.dll', 'assimp.dll', 'enkiTS.dll', 'fmt.dll', 'kubazip.dll'
        'lua.dll', 'minizip.dll', 'poly2tri.dll', 'pugixml.dll', 'spdlog.dll', 'zlib1.dll'
        'msvcp140.dll', 'msvcp140_2.dll', 'vcruntime140.dll', 'vcruntime140_1.dll'
    )
    $optionalDlls = @('TracyClient.dll', 'WinPixEventRuntime.dll')
    $actualDlls = foreach ($entry in $runtimeZip.Entries) {
        if ($entry.Name -notlike '*.dll') { continue }
        if ($entry.FullName -cne ($runtimeBuildInfo.RootPath + $entry.Name) -or $entry.Length -eq 0) {
            throw "Invalid runtime DLL: $($entry.FullName)"
        }
        $entry.Name -replace '^assimp-vc[0-9]+-mt\.dll$', 'assimp.dll'
    }
    $expectedDlls = $requiredDlls + @($optionalDlls | Where-Object { $_ -in $actualDlls })
    $dllChanges = Compare-Object $expectedDlls @($actualDlls)
    if ($dllChanges) {
        $details = foreach ($change in $dllChanges) {
            $reason = if ($change.SideIndicator -eq '<=') { 'Missing' } else { 'Unexpected' }
            "$reason DLL: $($change.InputObject)"
        }
        throw ($details -join "`n")
    }

    $manifest = Join-Path $PSScriptRoot '../packaging/runtime-assets.txt'
    $expectedAssets = Get-Content -LiteralPath $manifest -Encoding UTF8
    $actualAssets = @($runtimeZip.Entries | Where-Object {
        $_.Name -and $_.FullName -match '^[^/]+/assets/'
    } | ForEach-Object { $_.FullName -replace '^[^/]+/', '' })
    $differences = Compare-Object $expectedAssets $actualAssets -CaseSensitive
    if ($differences) {
        $details = foreach ($difference in $differences) {
            $reason = if ($difference.SideIndicator -eq '<=') { 'Missing' } else { 'Unexpected' }
            "$reason asset: $($difference.InputObject)"
        }
        throw "Runtime assets differ from the manifest.`n$($details -join "`n")"
    }
}
finally {
    $runtimeZip.Dispose()
}

$metadata = $runtimeBuildInfo.Metadata
if ($metadata.sha -isnot [string] -or $metadata.sha -cnotmatch '\A(?:[0-9a-f]{40}|[0-9a-f]{64})\z') {
    throw "build-info.json in '$($archive.Name)' must contain a full Git SHA."
}
if ($ExpectedSha -and $metadata.sha -ne $ExpectedSha) {
    throw "Package SHA '$($metadata.sha)' does not match expected Git SHA '$ExpectedSha'."
}
$versionPattern = [regex]::Escape($archiveVersion)
$shortSha = $metadata.sha.Substring(0, 12)
if ($metadata.buildId -isnot [string] -or $metadata.buildId -cnotmatch "\A${versionPattern}-[^\r\n]+-${shortSha}\z") {
    throw "build-info.json in '$($archive.Name)' must contain a buildId with the ZIP version, configuration, and short SHA."
}

if ($SymbolsPackagePath) {
    $symbolsArchive = Get-Item -LiteralPath $SymbolsPackagePath
    $expectedSymbolsName = "NeneEngine-$archiveVersion-win64-symbols.zip"
    if ($symbolsArchive -isnot [System.IO.FileInfo] -or $symbolsArchive.Name -ne $expectedSymbolsName) {
        throw "Expected a symbols archive named '$expectedSymbolsName' for '$($archive.Name)', found '$($symbolsArchive.Name)'."
    }

    $symbolsZip = [System.IO.Compression.ZipFile]::OpenRead($symbolsArchive.FullName)
    try {
        $requiredSymbols = @('NeneEngine.pdb', 'GraphicsEngineD3D12_64r.pdb')
        foreach ($symbol in $requiredSymbols) {
            $entries = @($symbolsZip.Entries | Where-Object Name -EQ $symbol)
            if ($entries.Count -ne 1 -or $entries[0].Length -eq 0) {
                throw "Expected one non-empty '$symbol' in '$($symbolsArchive.Name)'."
            }
        }
        $symbolsBuildInfo = Read-ZipBuildInfo $symbolsZip $symbolsArchive.Name 'NeneEngine.pdb'
        if ($symbolsBuildInfo.Base64 -cne $runtimeBuildInfo.Base64) {
            throw "build-info.json differs between '$($archive.Name)' and '$($symbolsArchive.Name)'."
        }
    }
    finally {
        $symbolsZip.Dispose()
    }
    Write-Output "Symbols package check passed: $($symbolsArchive.Name)"
}

$tempRoot = (Resolve-Path -LiteralPath ([System.IO.Path]::GetTempPath())).ProviderPath
$tempDirectory = Join-Path $tempRoot ('ne-' + [guid]::NewGuid().ToString('N').Substring(0, 16))
$null = New-Item -ItemType Directory -Path $tempDirectory
try {
    Expand-Archive -LiteralPath $archive.FullName -DestinationPath $tempDirectory

    $executables = @(Get-ChildItem -LiteralPath $tempDirectory -Filter 'NeneEngine.exe' -File -Recurse)
    if ($executables.Count -ne 1) {
        throw "Expected one NeneEngine.exe in the ZIP, found $($executables.Count)."
    }

    $executable = $executables[0]
    $executableVersion = $executable.VersionInfo.ProductVersion
    if ($executableVersion -ne $archiveVersion) {
        throw "NeneEngine.exe version '$executableVersion' does not match ZIP version '$archiveVersion'."
    }
    $packageRoot = $executable.DirectoryName
    $requiredFiles = @(
        'README.txt'
        'LICENSE.txt'
        'THIRD_PARTY_NOTICES.txt'
        'assets/config/engine.json'
        'assets/scenes/demo.json'
        'assets/scenes/stress/cube_hierarchy.json'
        'assets/engine/shaders/textured_mesh.shader'
        'assets/scripts/spin_cube.lua'
    )
    $missingFiles = @($requiredFiles | Where-Object {
        -not (Test-Path -LiteralPath (Join-Path $packageRoot $_) -PathType Leaf)
    })
    if ($missingFiles.Count -gt 0) {
        throw "Package is missing required files: $($missingFiles -join ', ')."
    }

    Invoke-EngineTest $executable '--smoke-test' (Join-Path $tempDirectory 'profile') 0
    Write-Output "Package smoke test passed: $($archive.Name)"

    $crashProfile = Join-Path $tempDirectory 'crash-profile'
    Invoke-EngineTest $executable '--crash-test' $crashProfile -1
    $reportDirectory = Join-Path $crashProfile 'NeneEngine/crash-reports'
    if (-not (Test-Path -LiteralPath $reportDirectory -PathType Container)) {
        throw "NeneEngine --crash-test did not create a crash report."
    }
    $reports = @(Get-ChildItem -LiteralPath $reportDirectory -Filter '*.json' -File)
    if ($reports.Count -ne 1) {
        throw "Expected one crash report from NeneEngine --crash-test, found $($reports.Count)."
    }
    $report = Get-Content -LiteralPath $reports[0].FullName -Raw -Encoding UTF8 | ConvertFrom-Json
    if ($report.buildId -isnot [string] -or $report.buildId -cne $metadata.buildId -or
        $report.sha -isnot [string] -or $report.sha -cne $metadata.sha) {
        throw "Crash report buildId or SHA does not match build-info.json in '$($archive.Name)'."
    }
    Write-Output "Package crash test passed: $($archive.Name) (buildId $($metadata.buildId), SHA $($metadata.sha))"
}
catch {
    if ($DiagnosticsDirectory) {
        try {
            $null = New-Item -ItemType Directory -Force -Path $DiagnosticsDirectory
            $_.Exception.Message | Set-Content -LiteralPath (Join-Path $DiagnosticsDirectory 'error.log') -Encoding UTF8
            foreach ($profileName in 'profile', 'crash-profile') {
                $root = Join-Path $tempDirectory "$profileName/NeneEngine"
                $destination = Join-Path $DiagnosticsDirectory $profileName
                foreach ($pattern in 'logs/*.log', 'crash-reports/*.json') {
                    $source = Join-Path $root $pattern
                    if (Test-Path -Path $source -PathType Leaf) {
                        $null = New-Item -ItemType Directory -Force -Path $destination
                        Copy-Item -Path $source -Destination $destination
                    }
                }
            }
        }
        catch {
            Write-Warning "Could not save package diagnostics: $_"
        }
    }
    throw
}
finally {
    $cleanupPath = (Resolve-Path -LiteralPath $tempDirectory).ProviderPath
    if ($cleanupPath -eq [System.IO.Path]::GetFullPath($tempDirectory)) {
        Remove-Item -LiteralPath $cleanupPath -Recurse -Force
    }
}
