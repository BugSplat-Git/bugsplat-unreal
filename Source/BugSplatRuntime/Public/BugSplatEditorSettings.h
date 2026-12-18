// Copyright BugSplat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "BugSplatBreadcrumbs.h"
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
		Meta = (DisplayName = "Enable Replay", ToolTip = "Experimental: settings, API and file format may change. Keep the last few low frame rate screenshots in memory and add them to crash reports as one replay.bsr attachment. The screenshots show everything on screen, including personal data, so pause replay on sensitive screens. Nothing is uploaded unless a crash report is sent. See the README for the platforms and engine versions that attach it."))
	bool bEnableReplay;

	UPROPERTY(Config, EditAnywhere, Category = "Replay (Experimental)",
		Meta = (DisplayName = "Include On Ensures", ToolTip = "Also add the replay to non-fatal ensure reports, at most once every 30 seconds. Writing the replay into a report briefly blocks the thread that hit the ensure. Unreal Engine 5.8 and newer.", EditCondition = "bEnableReplay"))
	bool bReplayOnEnsures;

	UPROPERTY(Config, EditAnywhere, Category = "Replay (Experimental)",
		Meta = (DisplayName = "Frame Interval (ms)", ToolTip = "Milliseconds between replay frames", ClampMin = "100", ClampMax = "60000", UIMin = "100", UIMax = "60000", EditCondition = "bEnableReplay"))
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

	UPROPERTY(Config, EditAnywhere, Category = "Breadcrumbs (Experimental)",
		Meta = (DisplayName = "Enable Breadcrumbs", ToolTip = "Experimental: settings, API and file format may change. Keep one timeline in memory of what happened before a crash: events the plugin records on its own, the game's log warnings and errors (added with category log), and breadcrumbs your code adds. It is added to crash reports as one breadcrumbs.bsb attachment and can contain personal data, log messages especially. Nothing is uploaded unless a crash report is sent. Independent of replay."))
	bool bEnableBreadcrumbs;

	UPROPERTY(Config, EditAnywhere, Category = "Breadcrumbs (Experimental)",
		Meta = (DisplayName = "Breadcrumb Slots", ToolTip = "How many of the latest breadcrumbs are kept, 2 KiB each. The default of 256 uses 512 KiB.", ClampMin = "1", ClampMax = "2047", UIMin = "1", UIMax = "2047", EditCondition = "bEnableBreadcrumbs"))
	int32 BreadcrumbSlots;

	UPROPERTY(Config, EditAnywhere, Category = "Breadcrumbs (Experimental)",
		Meta = (DisplayName = "Include On Ensures", ToolTip = "Also add breadcrumbs to non-fatal ensure reports, at most once every 30 seconds. Unreal Engine 5.8 and newer.", EditCondition = "bEnableBreadcrumbs"))
	bool bBreadcrumbsOnEnsures;

	UPROPERTY(Config, EditAnywhere, Category = "Breadcrumbs (Experimental)",
		Meta = (DisplayName = "Map Changes", ToolTip = "Add a breadcrumb when a map starts and finishes loading, a streaming level is added or removed, or the game state class changes", EditCondition = "bEnableBreadcrumbs"))
	bool bBreadcrumbsNavigation;

	UPROPERTY(Config, EditAnywhere, Category = "Breadcrumbs (Experimental)",
		Meta = (DisplayName = "Application Lifecycle", ToolTip = "Add a breadcrumb when the application is activated, deactivated, or enters the background or foreground", EditCondition = "bEnableBreadcrumbs"))
	bool bBreadcrumbsLifecycle;

	UPROPERTY(Config, EditAnywhere, Category = "Breadcrumbs (Experimental)",
		Meta = (DisplayName = "Memory Warnings", ToolTip = "Add a breadcrumb when the operating system warns that memory is low (iOS and Android)", EditCondition = "bEnableBreadcrumbs"))
	bool bBreadcrumbsMemory;

	UPROPERTY(Config, EditAnywhere, Category = "Breadcrumbs (Experimental)",
		Meta = (DisplayName = "Long Frames", ToolTip = "Add a breadcrumb when a frame takes longer than Long Frame Threshold, at most once every 10 seconds", EditCondition = "bEnableBreadcrumbs"))
	bool bBreadcrumbsPerformance;

	UPROPERTY(Config, EditAnywhere, Category = "Breadcrumbs (Experimental)",
		Meta = (DisplayName = "Long Frame Threshold (ms)", ToolTip = "Frames longer than this add a Long Frames breadcrumb", ClampMin = "50", ClampMax = "60000", UIMin = "50", UIMax = "60000", EditCondition = "bEnableBreadcrumbs && bBreadcrumbsPerformance"))
	int32 BreadcrumbsLongFrameMs;

	UPROPERTY(Config, EditAnywhere, Category = "Breadcrumbs (Experimental)",
		Meta = (DisplayName = "Network Failures", ToolTip = "Add a breadcrumb for network and travel failures", EditCondition = "bEnableBreadcrumbs"))
	bool bBreadcrumbsNetwork;

	UPROPERTY(Config, EditAnywhere, Category = "Breadcrumbs (Experimental)",
		Meta = (DisplayName = "Ensures", ToolTip = "Add a breadcrumb for every failed ensure", EditCondition = "bEnableBreadcrumbs"))
	bool bBreadcrumbsEnsures;

	UPROPERTY(Config, EditAnywhere, Category = "Breadcrumbs (Experimental)",
		Meta = (DisplayName = "Console Commands", ToolTip = "Add a breadcrumb for each command entered in the in-game console. Commands can contain personal data, so this is off by default.", EditCondition = "bEnableBreadcrumbs"))
	bool bBreadcrumbsConsoleCommands;

	UPROPERTY(Config, EditAnywhere, Category = "Breadcrumbs (Experimental)",
		Meta = (DisplayName = "Log Lines", ToolTip = "Add log messages at or above Minimum Log Level as breadcrumbs in category log, with the log category in their data. Log messages can contain personal data; clear this to keep none. A message repeated back to back is kept once with a repeat count.", EditCondition = "bEnableBreadcrumbs"))
	bool bBreadcrumbsLog;

	UPROPERTY(Config, EditAnywhere, Category = "Breadcrumbs (Experimental)",
		Meta = (DisplayName = "Minimum Log Level", ToolTip = "Least severe log messages kept. Info keeps Display and Log lines, Debug also keeps Verbose ones.", EditCondition = "bEnableBreadcrumbs && bBreadcrumbsLog"))
	EBugSplatBreadcrumbLevel BreadcrumbsLogLevel;
};
