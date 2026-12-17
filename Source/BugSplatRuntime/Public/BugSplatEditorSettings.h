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

	UPROPERTY(Config, EditAnywhere, Category = "Replay (Experimental)",
		Meta = (DisplayName = "Enable Replay", ToolTip = "Experimental: settings, API and file format may change. Keep the last few low frame rate screenshots in memory and add them to crash reports as one bugsplat-replay.bsr attachment. The screenshots show everything on screen, including personal data, so pause replay on sensitive screens. Nothing is uploaded unless a crash report is sent. See the README for the platforms and engine versions that attach it."))
	bool bEnableReplay;

	UPROPERTY(Config, EditAnywhere, Category = "Replay (Experimental)",
		Meta = (DisplayName = "Include On Ensures", ToolTip = "Also add the replay to non-fatal ensure reports, at most once every 30 seconds. Writing the replay into a report briefly blocks the thread that hit the ensure. Unreal Engine 5.8 and newer.", EditCondition = "bEnableReplay"))
	bool bReplayOnEnsures;

	UPROPERTY(Config, EditAnywhere, Category = "Replay (Experimental)",
		Meta = (DisplayName = "Frame Interval (ms)", ToolTip = "Milliseconds between replay frames", ClampMin = "100", UIMin = "100", EditCondition = "bEnableReplay"))
	int32 ReplayIntervalMs;

	UPROPERTY(Config, EditAnywhere, Category = "Replay (Experimental)",
		Meta = (DisplayName = "Frames Kept", ToolTip = "Number of frames in the replay buffer. The buffer is capped at 16 MiB, so fewer frames are kept if Frames Kept times Frame Slot Size is larger.", ClampMin = "1", ClampMax = "120", UIMin = "1", UIMax = "120", EditCondition = "bEnableReplay"))
	int32 ReplayFrameCount;

	UPROPERTY(Config, EditAnywhere, Category = "Replay (Experimental)",
		Meta = (DisplayName = "Frame Slot Size (KiB)", ToolTip = "Space reserved for each JPEG frame. A frame that doesn't fit is re-encoded once at lower quality and dropped if it still doesn't fit.", ClampMin = "4", ClampMax = "1024", UIMin = "4", UIMax = "1024", EditCondition = "bEnableReplay"))
	int32 ReplaySlotCapacityKiB;

	UPROPERTY(Config, EditAnywhere, Category = "Replay (Experimental)",
		Meta = (DisplayName = "Max Frame Size (px)", ToolTip = "Frames are scaled down so their long edge is at most this many pixels", ClampMin = "64", ClampMax = "4096", UIMin = "64", UIMax = "4096", EditCondition = "bEnableReplay"))
	int32 ReplayMaxSize;

	UPROPERTY(Config, EditAnywhere, Category = "Replay (Experimental)",
		Meta = (DisplayName = "JPEG Quality", ToolTip = "JPEG quality of replay frames", ClampMin = "1", ClampMax = "100", UIMin = "1", UIMax = "100", EditCondition = "bEnableReplay"))
	int32 ReplayJpegQuality;
};