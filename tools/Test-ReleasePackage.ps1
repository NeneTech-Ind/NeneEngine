#Requires -Version 5.1
<#
.SYNOPSIS
Checks a Windows NeneEngine release ZIP, optionally checks its symbols ZIP, and runs the smoke test.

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
    [string]$SymbolsPackagePath
)

$ErrorActionPreference = 'Stop'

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

if ($SymbolsPackagePath) {
    $symbolsArchive = Get-Item -LiteralPath $SymbolsPackagePath
    $expectedSymbolsName = "NeneEngine-$archiveVersion-win64-symbols.zip"
    if ($symbolsArchive -isnot [System.IO.FileInfo] -or $symbolsArchive.Name -ne $expectedSymbolsName) {
        throw "Expected a symbols archive named '$expectedSymbolsName' for '$($archive.Name)', found '$($symbolsArchive.Name)'."
    }

    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $symbolsZip = [System.IO.Compression.ZipFile]::OpenRead($symbolsArchive.FullName)
    try {
        $requiredSymbols = @('NeneEngine.pdb', 'GraphicsEngineD3D12_64r.pdb')
        foreach ($symbol in $requiredSymbols) {
            $entries = @($symbolsZip.Entries | Where-Object Name -EQ $symbol)
            if ($entries.Count -ne 1 -or $entries[0].Length -eq 0) {
                throw "Expected one non-empty '$symbol' in '$($symbolsArchive.Name)'."
            }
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
$engine = $null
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
        'msvcp140.dll'
        'msvcp140_2.dll'
        'vcruntime140.dll'
        'vcruntime140_1.dll'
        'assets/config/engine.json'
        'assets/scenes/demo_scene.json'
        'assets/engine/shaders/textured_mesh.shader'
        'assets/scripts/spin_cube.lua'
    )
    $missingFiles = @($requiredFiles | Where-Object {
        -not (Test-Path -LiteralPath (Join-Path $packageRoot $_) -PathType Leaf)
    })
    if ($missingFiles.Count -gt 0) {
        throw "Package is missing required files: $($missingFiles -join ', ')."
    }

    $localAppData = Join-Path $tempDirectory 'profile'
    $null = New-Item -ItemType Directory -Path $localAppData
    $startInfo = [System.Diagnostics.ProcessStartInfo]::new()
    $startInfo.FileName = $executable.FullName
    $startInfo.WorkingDirectory = $packageRoot
    $startInfo.Arguments = '--smoke-test'
    $startInfo.UseShellExecute = $false
    $startInfo.CreateNoWindow = $true
    $startInfo.WindowStyle = 'Hidden'
    $startInfo.RedirectStandardError = $true
    $startInfo.EnvironmentVariables['LOCALAPPDATA'] = $localAppData
    $engine = [System.Diagnostics.Process]::Start($startInfo)
    $stderr = $engine.StandardError.ReadToEndAsync()

    if (-not $engine.WaitForExit($TimeoutSeconds * 1000)) {
        if (-not $engine.HasExited) {
            $engine.Kill()
            $engine.WaitForExit()
        }
        throw "NeneEngine smoke test timed out after $TimeoutSeconds seconds."
    }
    if ($engine.ExitCode -ne 0) {
        $details = $stderr.GetAwaiter().GetResult().Trim()
        throw "NeneEngine smoke test failed with exit code $($engine.ExitCode).`n$details"
    }

    Write-Output "Package smoke test passed: $($archive.Name)"
}
finally {
    if ($null -ne $engine) {
        $engine.Dispose()
    }

    $cleanupPath = (Resolve-Path -LiteralPath $tempDirectory).ProviderPath
    if ($cleanupPath -eq [System.IO.Path]::GetFullPath($tempDirectory)) {
        Remove-Item -LiteralPath $cleanupPath -Recurse -Force
    }
}
