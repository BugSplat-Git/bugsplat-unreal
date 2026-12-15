# Copyright (C) BugSplat. All Rights Reserved.

$targetName = $args[0]
$pluginPath = $args[1]

# The BugSplat CLI (https://github.com/BugSplat-Git/bugsplat-cli) uploads symbols.
# To update it, change the version and the SHA-256 of the release's Windows zip.
# There is no Windows on Arm build; the x64 build runs under emulation there.
$bugsplatCliVersion = "0.4.0"
$bugsplatCliAsset = "bugsplat-cli-x86_64-pc-windows-msvc.zip"
$bugsplatCliSha256 = "7c73f67c95ceba357097d28d4599c8b5054c74e7c11128e4c2de30d44e319cc8"
$bugsplatCliUrl = "https://github.com/BugSplat-Git/bugsplat-cli/releases/download/v$bugsplatCliVersion/$bugsplatCliAsset"

$symbolUploaderFolderPath = Join-Path $pluginPath "Source\ThirdParty\SymUploader"
$symbolUploaderPath = Join-Path $symbolUploaderFolderPath "bugsplat.exe"

Write-Host "BugSplat [INFO]: Pre-build step invoked with parameters: $targetName"

if ($targetName -like '*Editor*') {
    Write-Host 'BugSplat [INFO]: Skipping pre-build step for Editor build...'
    exit 0
}

function Get-BugSplatCliVersion {
    if (-not (Test-Path $symbolUploaderPath)) {
        return $null
    }
    try {
        # Prints, for example, "bugsplat 0.4.0 (x86_64-pc-windows-msvc)"
        $output = & $symbolUploaderPath --version 2>$null
        if ("$output" -match '^bugsplat (\S+)') {
            return $Matches[1]
        }
    } catch {
    }
    return $null
}

if ((Get-BugSplatCliVersion) -eq $bugsplatCliVersion) {
    Write-Host "BugSplat [INFO]: BugSplat CLI $bugsplatCliVersion found at $symbolUploaderPath"
    Write-Host "BugSplat [INFO]: Pre-build step completed successfully"
    exit 0
}

Write-Host "BugSplat [INFO]: BugSplat CLI $bugsplatCliVersion not found at $symbolUploaderPath - downloading $bugsplatCliUrl..."

$downloadFolderPath = Join-Path $symbolUploaderFolderPath "download"
$archivePath = Join-Path $downloadFolderPath $bugsplatCliAsset
$extractFolderPath = Join-Path $downloadFolderPath "extracted"

try {
    if (Test-Path $downloadFolderPath) {
        Remove-Item -Recurse -Force $downloadFolderPath
    }
    New-Item -ItemType Directory -Force -Path $extractFolderPath | Out-Null

    # Windows PowerShell 5.1 does not always offer TLS 1.2, and its progress bar slows downloads.
    [Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
    $ProgressPreference = 'SilentlyContinue'
    Invoke-WebRequest -Uri $bugsplatCliUrl -OutFile $archivePath -UseBasicParsing

    $actualSha256 = (Get-FileHash -Algorithm SHA256 -Path $archivePath).Hash.ToLowerInvariant()
    if ($actualSha256 -ne $bugsplatCliSha256.ToLowerInvariant()) {
        throw "SHA-256 of $bugsplatCliAsset is $actualSha256, expected $bugsplatCliSha256"
    }

    Expand-Archive -Path $archivePath -DestinationPath $extractFolderPath -Force
    $extractedCliPath = Join-Path $extractFolderPath "bugsplat.exe"
    if (-not (Test-Path $extractedCliPath)) {
        throw "bugsplat.exe not found in $bugsplatCliAsset"
    }

    Copy-Item -Force $extractedCliPath $symbolUploaderPath -ErrorAction Stop
} catch {
    Write-Host "BugSplat [ERROR]: Could not install the BugSplat CLI: $_"
    exit 1
} finally {
    if (Test-Path $downloadFolderPath) {
        Remove-Item -Recurse -Force $downloadFolderPath -ErrorAction SilentlyContinue
    }
}

Write-Host "BugSplat [INFO]: Installed BugSplat CLI $bugsplatCliVersion at $symbolUploaderPath"
Write-Host "BugSplat [INFO]: Pre-build step completed successfully"
