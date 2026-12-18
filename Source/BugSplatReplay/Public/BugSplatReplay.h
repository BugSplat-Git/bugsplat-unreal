// Copyright BugSplat. All Rights Reserved.

#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "BugSplatReplay.generated.h"

UCLASS()
class BUGSPLATREPLAY_API UBugSplatReplay : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Stop capturing replay frames, e.g. while a screen shows chat, account or payment details. Frames already captured are kept. Replay is experimental and off by default. */
	UFUNCTION(BlueprintCallable, Category = "BugSplat", Meta = (DisplayName = "Pause BugSplat Replay"))
	static void Pause();

	/** Start capturing replay frames again after a pause. Replay is experimental and off by default. */
	UFUNCTION(BlueprintCallable, Category = "BugSplat", Meta = (DisplayName = "Resume BugSplat Replay"))
	static void Resume();

	UFUNCTION(BlueprintPure, Category = "BugSplat", Meta = (DisplayName = "Is BugSplat Replay Paused"))
	static bool IsPaused();

	UFUNCTION(BlueprintPure, Category = "BugSplat", Meta = (DisplayName = "Is BugSplat Replay Recording"))
	static bool IsRecording();
};
