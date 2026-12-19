// Copyright BugSplat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** The OS and architecture a report came from, such as "macOS 27.2.1 (26B131) arm64". */
struct FBugSplatEnvironment
{
	/** For this device. Empty on platforms where the engine doesn't name the OS. */
	static FString Current();

	/** From the two labels FPlatformMisc::GetOSVersions returns. */
	static FString Describe(const FString& OSVersionLabel, const FString& OSSubVersionLabel, const FString& Architecture);
};
