// Copyright BugSplat. All Rights Reserved.

#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "BugSplatSessionReplay.generated.h"

UCLASS()
class BUGSPLATSESSIONREPLAY_API UBugSplatSessionReplay : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Stop capturing session replay frames, e.g. while a screen shows chat, account or payment details. Frames already captured are kept. */
	UFUNCTION(BlueprintCallable, Category = "BugSplat", Meta = (DisplayName = "Pause Session Replay"))
	static void Pause();

	UFUNCTION(BlueprintCallable, Category = "BugSplat", Meta = (DisplayName = "Resume Session Replay"))
	static void Resume();

	UFUNCTION(BlueprintPure, Category = "BugSplat", Meta = (DisplayName = "Is Session Replay Paused"))
	static bool IsPaused();

	UFUNCTION(BlueprintPure, Category = "BugSplat", Meta = (DisplayName = "Is Session Replay Recording"))
	static bool IsRecording();

	/** Absolute paths of the session replay manifest and the frames it lists, oldest frame first. */
	UFUNCTION(BlueprintPure, Category = "BugSplat", Meta = (DisplayName = "Get Session Replay Files"))
	static TArray<FString> GetReplayFiles();
};
