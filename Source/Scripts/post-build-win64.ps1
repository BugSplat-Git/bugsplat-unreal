# Copyright (C) BugSplat. All Rights Reserved.

$targetPlatform = $args[0]
$targetName = $args[1]
$projectDir = $args[2]
$pluginPath = $args[3]

$uploadScriptPath = Join-Path $pluginPath "Source\Scripts\upload-symbols-win64.ps1"
$symbolUploaderFolderPath = Join-Path $pluginPath "Source\ThirdParty\SymUploader"
$symbolUploaderPath = Join-Path $symbolUploaderFolderPath "bugsplat.exe"

Write-Host "BugSplat [INFO]: Post-build step invoked with parameters: $targetPlatform, $targetName"

if ($targetName -like '*Editor*') {
    Write-Host 'BugSplat [INFO]: Skipping symbol upload for Editor build...'
    exit 0
}

if (-not (Test-Path $uploadScriptPath)) {
    Write-Host "BugSplat [WARN]: Symbol uploads not configured via plugin - skipping..."
    exit
}

# Scripts written by plugin versions before the BugSplat CLI call symbol-upload-windows.exe,
# which the pre-build step no longer downloads. Match the old uploader invocation, not any argument.
if (Select-String -Path $uploadScriptPath -Pattern 'symbol-upload-windows.exe" -i ' -SimpleMatch -Quiet) {
    Write-Host "BugSplat [WARN]: $uploadScriptPath was written for the old symbol-upload tool. Change any BugSplat setting in Project Settings so the plugin rewrites it for the BugSplat CLI - skipping symbol upload..."
    exit
}

Write-Host "BugSplat [INFO]: Invoking symbol upload script at $uploadScriptPath"

& "$uploadScriptPath" $targetPlatform $targetName
