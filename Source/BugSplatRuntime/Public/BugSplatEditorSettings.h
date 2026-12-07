// Copyright BugSplat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "BugSplatEditorSettings.generated.h"

UCLASS(Config = Engine, defaultconfig)
class BUGSPLATRUNTIME_API UBugSplatEditorSettings : public UObject
{
	GENERATED_UCLASS_BODY()

public:
#if WITH_EDITOR
	virtual bool CanEditChange(const FProperty* InProperty) const override;
#endif

	bool HasValidCrashReporterSettings(void) const;
	bool HasValidSymbolUploadSettings(void) const;

	UPROPERTY(Config, EditAnywhere, Category = "Settings", Meta = (DisplayName = "Database", ToolTip = "Database name"))
	FString BugSplatDatabase;

	UPROPERTY(Config, EditAnywhere, Category = "Settings", Meta = (DisplayName = "Application", ToolTip = "Application name"))
	FString BugSplatApp;

	UPROPERTY(Config, EditAnywhere, Category = "Settings", Meta = (DisplayName = "Version", ToolTip = "Application version number"))
	FString BugSplatVersion;

	UPROPERTY(Config, EditAnywhere, Category = "Settings", Meta = (DisplayName = "Client Id", ToolTip = "OAuth Client ID (required for debug symbol uploads)"))
	FString BugSplatClientId;

	UPROPERTY(Config, EditAnywhere, Category = "Settings", Meta = (DisplayName = "Client Secret", ToolTip = "OAuth Client Secret (required for debug symbol uploads)"))
	FString BugSplatClientSecret;

	UPROPERTY(Config, EditAnywhere, Category = "Settings",
		Meta = (DisplayName = "Update Engine DataRouterUrl", ToolTip = "Automatically update engine's DefaultEngine.ini when Database, Application, or Version chages"))
	bool bUpdateEngineDataRouterUrl;

	UPROPERTY(Config, EditAnywhere, Category = "Settings",
		Meta = (DisplayName = "Enable Automatic Symbol Uploads", ToolTip = "Flag indicating whether to upload debug symbols automatically"))
	bool bUploadDebugSymbols;

	UPROPERTY(Config, EditAnywhere, Category = "Settings",
		Meta = (DisplayName = "Enable Android Crash Reporting", ToolTip = "Flag indicating whether to capture crashes on Android"))
		bool bEnableCrashReportingAndroid;

	UPROPERTY(Config, EditAnywhere, Category = "Settings",
		Meta = (DisplayName = "Enable iOS Crash Reporting", ToolTip = "Flag indicating whether to capture crashes on iOS"))
	bool bEnableCrashReportingIos;

	UPROPERTY(Config, EditAnywhere, Category = "Session Replay",
		Meta = (DisplayName = "Enable Session Replay", ToolTip = "Keep the last few low frame rate screenshots in memory and add them to crash reports as one bugsplat-replay.bsr attachment. Nothing is uploaded unless a crash report is sent. See the README for the platforms and engine versions that attach it."))
	bool bEnableSessionReplay;

	UPROPERTY(Config, EditAnywhere, Category = "Session Replay",
		Meta = (DisplayName = "Include On Ensures", ToolTip = "Also add session replay to non-fatal ensure reports, at most once every 30 seconds. Writing the replay into a report briefly blocks the thread that hit the ensure. Unreal Engine 5.8 and newer.", EditCondition = "bEnableSessionReplay"))
	bool bSessionReplayOnEnsures;

	UPROPERTY(Config, EditAnywhere, Category = "Session Replay",
		Meta = (DisplayName = "Frame Interval (ms)", ToolTip = "Milliseconds between session replay frames", ClampMin = "100", UIMin = "100", EditCondition = "bEnableSessionReplay"))
	int32 SessionReplayIntervalMs;

	UPROPERTY(Config, EditAnywhere, Category = "Session Replay",
		Meta = (DisplayName = "Frames Kept", ToolTip = "Number of frames in the replay buffer. The buffer is capped at 16 MiB, so fewer frames are kept if Frames Kept times Frame Slot Size is larger.", ClampMin = "1", ClampMax = "120", UIMin = "1", UIMax = "120", EditCondition = "bEnableSessionReplay"))
	int32 SessionReplayFrameCount;

	UPROPERTY(Config, EditAnywhere, Category = "Session Replay",
		Meta = (DisplayName = "Frame Slot Size (KiB)", ToolTip = "Space reserved for each JPEG frame. A frame that doesn't fit is re-encoded once at lower quality and dropped if it still doesn't fit.", ClampMin = "4", ClampMax = "1024", UIMin = "4", UIMax = "1024", EditCondition = "bEnableSessionReplay"))
	int32 SessionReplaySlotCapacityKiB;

	UPROPERTY(Config, EditAnywhere, Category = "Session Replay",
		Meta = (DisplayName = "Max Frame Size (px)", ToolTip = "Frames are scaled down so their long edge is at most this many pixels", ClampMin = "64", ClampMax = "4096", UIMin = "64", UIMax = "4096", EditCondition = "bEnableSessionReplay"))
	int32 SessionReplayMaxSize;

	UPROPERTY(Config, EditAnywhere, Category = "Session Replay",
		Meta = (DisplayName = "JPEG Quality", ToolTip = "JPEG quality of session replay frames", ClampMin = "1", ClampMax = "100", UIMin = "1", UIMax = "100", EditCondition = "bEnableSessionReplay"))
	int32 SessionReplayJpegQuality;
};