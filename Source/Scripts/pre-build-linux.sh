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
# To update it, change the version and the SHA-256 of each Linux release archive.
bugsplatCliVersion="0.5.0"
case "$(uname -m)" in
    x86_64|amd64)
        bugsplatCliTarget="x86_64-unknown-linux-musl"
        bugsplatCliSha256="70f69f95829c4cfa8701dc9fba9a9e142206b110b57d3bf28f8d293ca5364dda"
        ;;
    aarch64|arm64)
        bugsplatCliTarget="aarch64-unknown-linux-musl"
        bugsplatCliSha256="78399a67c9e5015b85fdd56db497929ee7b15bd83b0bbc3ffef4ac204b38c6d0"
        ;;
    *)
        echo "BugSplat [ERROR]: Unsupported Linux architecture $(uname -m) for the BugSplat CLI"
        exit 1
        ;;
esac
bugsplatCliAsset="bugsplat-cli-$bugsplatCliTarget.tar.gz"
bugsplatCliUrl="https://github.com/BugSplat-Git/bugsplat-cli/releases/download/v$bugsplatCliVersion/$bugsplatCliAsset"

if ! command -v curl > /dev/null 2>&1; then
    echo "BugSplat [ERROR]: 'curl' is not installed. This script requires curl to download the BugSplat CLI. Please install curl and try again."
    exit 1
fi

# Prints, for example, "bugsplat 0.5.0 (x86_64-unknown-linux-musl)"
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

if command -v sha256sum > /dev/null 2>&1; then
    actualSha256=$(sha256sum "$archivePath" | awk '{print $1}')
else
    actualSha256=$(shasum -a 256 "$archivePath" | awk '{print $1}')
fi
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
