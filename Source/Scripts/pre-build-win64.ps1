# Copyright (C) BugSplat. All Rights Reserved.

$targetName = $args[0]
$pluginPath = $args[1]
$targetPlatform = $args[2]

# A build started from PowerShell 7 passes on its module path, and Windows PowerShell then can't load Get-FileHash.
$env:PSModulePath = Join-Path $PSHOME "Modules"

# The BugSplat CLI (https://github.com/BugSplat-Git/bugsplat-cli) uploads symbols.
# To update it, change the version and the SHA-256 of the release's Windows zip.
# There is no Windows on Arm build; the x64 build runs under emulation there.
$bugsplatCliVersion = "0.5.0"
$bugsplatCliAsset = "bugsplat-cli-x86_64-pc-windows-msvc.zip"
$bugsplatCliSha256 = "de773028de720dc98b47f64b9b3902af6a99f35223d4f2231d1efdbe18eb1d71"
$bugsplatCliUrl = "https://github.com/BugSplat-Git/bugsplat-cli/releases/download/v$bugsplatCliVersion/$bugsplatCliAsset"

$symbolUploaderFolderPath = Join-Path $pluginPath "Source\ThirdParty\SymUploader"
$symbolUploaderPath = Join-Path $symbolUploaderFolderPath "bugsplat.exe"

Write-Host "BugSplat [INFO]: Pre-build step invoked with parameters: $targetName"

if ($targetName -like '*Editor*') {
    Write-Host 'BugSplat [INFO]: Skipping pre-build step for Editor build...'
    exit 0
}

# Android and iOS uploads are set up in their UPL files, not in this script.
$uploadScriptPath = Join-Path $pluginPath "Source\Scripts\upload-symbols-win64.ps1"
if ($targetPlatform -notin 'Android', 'IOS' -and
    -not ((Test-Path $uploadScriptPath) -and (Select-String -Path $uploadScriptPath -Pattern 'symbols upload ' -SimpleMatch -Quiet))) {
    Write-Host 'BugSplat [INFO]: Symbol uploads are off, skipping the BugSplat CLI download...'
    exit 0
}

function Get-BugSplatCliVersion {
    if (-not (Test-Path $symbolUploaderPath)) {
        return $null
    }
    try {
        # Prints, for example, "bugsplat 0.5.0 (x86_64-pc-windows-msvc)"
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
