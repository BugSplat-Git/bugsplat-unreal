#!/bin/bash
# Copyright (C) BugSplat. All Rights Reserved.

export targetPlatform=$1
export targetName=$2
export projectPath=$3
export pluginPath=$4

export binariesPath=$projectPath/Binaries/Linux
export configPath=$projectPath/Config
export scriptsPath=$pluginPath/Source/Scripts

export uploaderFolderPath=$pluginPath/Source/ThirdParty/SymUploader
export uploaderPath=$uploaderFolderPath/bugsplat

echo "BugSplat [INFO]: Input target platform: $targetPlatform" 
echo "BugSplat [INFO]: Input target name: $targetName" 
echo "BugSplat [INFO]: Input binaries path: $binariesPath"
echo "BugSplat [INFO]: Input config path: $configPath"
echo "BugSplat [INFO]: Input scripts path: $scriptsPath"
echo "BugSplat [INFO]: Symbol uploader path: $uploaderPath"

if echo "$targetName" | grep -q "Editor"; then
    echo "BugSplat [INFO]: Editor build detected, skipping symbol upload..."
    exit
fi

if [ "$targetPlatform" != "Linux" ]; then
    echo "BugSplat [WARN]: Unexpected platform ${targetPlatform}, skipping symbol upload..." 
    exit
fi

# Scripts written by plugin versions before the BugSplat CLI call symbol-upload-linux,
# which the pre-build step no longer downloads. Match the old uploader invocation, not any argument.
if [ -f "$scriptsPath/upload-symbols-linux.sh" ] && grep -qF 'symbol-upload-linux" -i ' "$scriptsPath/upload-symbols-linux.sh"; then
    echo "BugSplat [WARN]: $scriptsPath/upload-symbols-linux.sh was written for the old symbol-upload tool. Change any BugSplat setting in Project Settings so the plugin rewrites it for the BugSplat CLI - skipping symbol upload..."
elif [ -f "$scriptsPath/upload-symbols-linux.sh" ]; then
    echo "BugSplat [INFO]: Running upload-symbols-linux.sh"
    sh "$scriptsPath/upload-symbols-linux.sh" "$targetPlatform" "$targetName"
else
    echo "BugSplat [WARN]: Symbol uploads not configured via plugin - skipping..."
fi
