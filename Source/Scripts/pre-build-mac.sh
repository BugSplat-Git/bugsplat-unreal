#!/bin/bash
# Copyright (C) BugSplat. All Rights Reserved.

export targetName=$1
export pluginPath=$2

export uploaderFolderPath=$pluginPath/Source/ThirdParty/SymUploader
export uploaderPath=$uploaderFolderPath/bugsplat

echo "BugSplat [INFO]: Input target name: $targetName"
echo "BugSplat [INFO]: Symbol uploader path: $uploaderPath"

case "$targetName" in
    *Editor*)
        echo "BugSplat [INFO]: Editor build detected, skipping pre-build step..."
        exit
        ;;
esac

# The BugSplat CLI (https://github.com/BugSplat-Git/bugsplat-cli) uploads symbols.
# To update it, change the version and the SHA-256 of each macOS release archive.
bugsplatCliVersion="0.5.0"
case "$(uname -m)" in
    arm64|aarch64)
        bugsplatCliTarget="aarch64-apple-darwin"
        bugsplatCliSha256="1f71d9046e627442a79b9ba76716ba9e08547dcc717bb377443acc32b43a93e5"
        ;;
    x86_64)
        bugsplatCliTarget="x86_64-apple-darwin"
        bugsplatCliSha256="2723a46e56b0db2d9c3c759210202e36acf2f403fac0881877e3dac3cebad1b1"
        ;;
    *)
        echo "BugSplat [ERROR]: Unsupported macOS architecture $(uname -m) for the BugSplat CLI"
        exit 1
        ;;
esac
bugsplatCliAsset="bugsplat-cli-$bugsplatCliTarget.tar.gz"
bugsplatCliUrl="https://github.com/BugSplat-Git/bugsplat-cli/releases/download/v$bugsplatCliVersion/$bugsplatCliAsset"

# Prints, for example, "bugsplat 0.5.0 (aarch64-apple-darwin)"
if [ -x "$uploaderPath" ] && [ "$("$uploaderPath" --version 2>/dev/null | awk '{print $2}')" = "$bugsplatCliVersion" ]; then
    echo "BugSplat [INFO]: BugSplat CLI $bugsplatCliVersion found at $uploaderPath"
    exit 0
fi

echo "BugSplat [INFO]: BugSplat CLI $bugsplatCliVersion not found at $uploaderPath - downloading $bugsplatCliUrl..."

downloadFolderPath="$uploaderFolderPath/download"
archivePath="$downloadFolderPath/$bugsplatCliAsset"

fail() {
    echo "BugSplat [ERROR]: Could not install the BugSplat CLI: $1"
    rm -rf "$downloadFolderPath"
    exit 1
}

rm -rf "$downloadFolderPath"
mkdir -p "$downloadFolderPath" || fail "could not create $downloadFolderPath"

curl -fsSL "$bugsplatCliUrl" -o "$archivePath" || fail "download of $bugsplatCliUrl failed"

actualSha256=$(shasum -a 256 "$archivePath" | awk '{print $1}')
if [ "$actualSha256" != "$bugsplatCliSha256" ]; then
    fail "SHA-256 of $bugsplatCliAsset is $actualSha256, expected $bugsplatCliSha256"
fi

tar -xzf "$archivePath" -C "$downloadFolderPath" || fail "could not extract $bugsplatCliAsset"
extractedCliPath="$downloadFolderPath/bugsplat-cli-$bugsplatCliTarget/bugsplat"
[ -f "$extractedCliPath" ] || fail "bugsplat not found in $bugsplatCliAsset"

cp -f "$extractedCliPath" "$uploaderPath" || fail "could not copy bugsplat to $uploaderPath"
chmod +x "$uploaderPath"
rm -rf "$downloadFolderPath"

echo "BugSplat [INFO]: Installed BugSplat CLI $bugsplatCliVersion at $uploaderPath"
