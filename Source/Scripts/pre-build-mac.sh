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
bugsplatCliVersion="0.4.0"
case "$(uname -m)" in
    arm64|aarch64)
        bugsplatCliTarget="aarch64-apple-darwin"
        bugsplatCliSha256="8ac1771df42cb7d86cbe616f4be4ccecc366498b9acab388188a88c63fac6e76"
        ;;
    x86_64)
        bugsplatCliTarget="x86_64-apple-darwin"
        bugsplatCliSha256="f5d79ccba4ea64799b1ee60fe2ec1d451987ebe85283755cb0ae54a2f972089e"
        ;;
    *)
        echo "BugSplat [ERROR]: Unsupported macOS architecture $(uname -m) for the BugSplat CLI"
        exit 1
        ;;
esac
bugsplatCliAsset="bugsplat-cli-$bugsplatCliTarget.tar.gz"
bugsplatCliUrl="https://github.com/BugSplat-Git/bugsplat-cli/releases/download/v$bugsplatCliVersion/$bugsplatCliAsset"

# Prints, for example, "bugsplat 0.4.0 (aarch64-apple-darwin)"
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
