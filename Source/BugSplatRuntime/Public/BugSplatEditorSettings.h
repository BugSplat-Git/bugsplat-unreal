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

	UPROPERTY(Config, EditAnywhere, Category = "Breadcrumbs",
		Meta = (DisplayName = "Enable Breadcrumbs", ToolTip = "Keep the latest breadcrumbs and log lines in memory and add them to crash reports as one bugsplat-breadcrumbs.bsb attachment. Nothing is uploaded unless a crash report is sent. Independent of session replay."))
	bool bEnableBreadcrumbs;

	UPROPERTY(Config, EditAnywhere, Category = "Breadcrumbs",
		Meta = (DisplayName = "Include On Ensures", ToolTip = "Also add breadcrumbs to non-fatal ensure reports, at most once every 30 seconds. Unreal Engine 5.8 and newer.", EditCondition = "bEnableBreadcrumbs"))
	bool bBreadcrumbsOnEnsures;

	UPROPERTY(Config, EditAnywhere, Category = "Breadcrumbs",
		Meta = (DisplayName = "Map Changes", ToolTip = "Add a breadcrumb when a map starts and finishes loading, a streaming level is added or removed, or the game state class changes", EditCondition = "bEnableBreadcrumbs"))
	bool bBreadcrumbsNavigation;

	UPROPERTY(Config, EditAnywhere, Category = "Breadcrumbs",
		Meta = (DisplayName = "Application Lifecycle", ToolTip = "Add a breadcrumb when the application is activated, deactivated, or enters the background or foreground", EditCondition = "bEnableBreadcrumbs"))
	bool bBreadcrumbsLifecycle;

	UPROPERTY(Config, EditAnywhere, Category = "Breadcrumbs",
		Meta = (DisplayName = "Memory Warnings", ToolTip = "Add a breadcrumb when the operating system warns that memory is low (iOS and Android)", EditCondition = "bEnableBreadcrumbs"))
	bool bBreadcrumbsMemory;

	UPROPERTY(Config, EditAnywhere, Category = "Breadcrumbs",
		Meta = (DisplayName = "Long Frames", ToolTip = "Add a breadcrumb when a frame takes longer than Long Frame Threshold, at most once every 10 seconds", EditCondition = "bEnableBreadcrumbs"))
	bool bBreadcrumbsPerformance;

	UPROPERTY(Config, EditAnywhere, Category = "Breadcrumbs",
		Meta = (DisplayName = "Long Frame Threshold (ms)", ToolTip = "Frames longer than this add a Long Frames breadcrumb", ClampMin = "50", UIMin = "50", EditCondition = "bEnableBreadcrumbs && bBreadcrumbsPerformance"))
	int32 BreadcrumbsLongFrameMs;

	UPROPERTY(Config, EditAnywhere, Category = "Breadcrumbs",
		Meta = (DisplayName = "Network Failures", ToolTip = "Add a breadcrumb for network and travel failures", EditCondition = "bEnableBreadcrumbs"))
	bool bBreadcrumbsNetwork;

	UPROPERTY(Config, EditAnywhere, Category = "Breadcrumbs",
		Meta = (DisplayName = "Ensures", ToolTip = "Add a breadcrumb for every failed ensure", EditCondition = "bEnableBreadcrumbs"))
	bool bBreadcrumbsEnsures;

	UPROPERTY(Config, EditAnywhere, Category = "Breadcrumbs",
		Meta = (DisplayName = "Console Commands", ToolTip = "Add a breadcrumb for each command entered in the in-game console. Commands can contain personal data, so this is off by default.", EditCondition = "bEnableBreadcrumbs"))
	bool bBreadcrumbsConsoleCommands;

	UPROPERTY(Config, EditAnywhere, Category = "Breadcrumbs",
		Meta = (DisplayName = "Log Lines", ToolTip = "Keep recent log lines at or above Minimum Log Level. A line repeated back to back is kept once with a repeat count.", EditCondition = "bEnableBreadcrumbs"))
	bool bBreadcrumbsLog;

	UPROPERTY(Config, EditAnywhere, Category = "Breadcrumbs",
		Meta = (DisplayName = "Minimum Log Level", ToolTip = "Least severe log lines kept. Info keeps Display and Log lines, Debug also keeps Verbose ones.", EditCondition = "bEnableBreadcrumbs && bBreadcrumbsLog"))
	EBugSplatBreadcrumbLevel BreadcrumbsLogLevel;
};
