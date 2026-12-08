// Copyright BugSplat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "BugSplatNative.h"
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

	// ---- Desktop: bugsplat-native (Windows, macOS, Linux) -------------------------------------
	// Engine crashes keep going through Unreal's own handler and CrashReportClient (DataRouterUrl).
	// bugsplat-native adds what CrashReportClient cannot do: hang detection driven by a game-thread
	// heartbeat, live captures, feedback and structured reports through BugSplat's presigned
	// uploader, and attributes / attachments that change at any time. Off by default because it
	// needs the runtime shipped in Source/ThirdParty/BugSplatNative/<Platform>.

	UPROPERTY(Config, EditAnywhere, Category = "Desktop (bugsplat-native)",
		Meta = (DisplayName = "Enable bugsplat-native on Desktop", ToolTip = "Start BugSplat's native SDK in Windows, macOS and Linux games: hang detection, live captures (CaptureReport), feedback and structured reports through the presigned uploader, runtime attributes and attachments. Engine crashes still go through CrashReportClient. Requires the runtime in Source/ThirdParty/BugSplatNative/<Platform>."))
	bool bEnableNativeDesktop;

	UPROPERTY(Config, EditAnywhere, Category = "Desktop (bugsplat-native)",
		Meta = (DisplayName = "Upload Policy", ToolTip = "Dialog: BugSplatReporter shows the BugSplat dialog before uploading a native report. Quiet: upload silently. Manual: leave reports on disk for Post Pending Reports.", EditCondition = "bEnableNativeDesktop"))
	EBugSplatUploadPolicy DesktopUploadPolicy;

	UPROPERTY(Config, EditAnywhere, Category = "Desktop (bugsplat-native)",
		Meta = (DisplayName = "Dump Type", ToolTip = "How much process memory a native dump carries. Heap adds private writable memory; Full is every readable region. Enforced against your database's size limit at upload.", EditCondition = "bEnableNativeDesktop"))
	EBugSplatDumpType DesktopDumpType;

	UPROPERTY(Config, EditAnywhere, Category = "Desktop (bugsplat-native)",
		Meta = (DisplayName = "Hang Detection Timeout (ms)", ToolTip = "0 disables hang detection. The plugin sends a heartbeat from the game thread every tick; when it stops for longer than this, bugsplat-native dumps the live process and uploads a hang report. Choose a value longer than your longest expected frame (loading screens, shader compilation).", EditCondition = "bEnableNativeDesktop", ClampMin = "0"))
	int32 DesktopHangDetectionTimeoutMs;

	UPROPERTY(Config, EditAnywhere, Category = "Desktop (bugsplat-native)",
		Meta = (DisplayName = "Hang Policy", ToolTip = "Report: dump, upload and let the game continue. Report And Terminate: also offer the user Wait / Close and end the game on Close.", EditCondition = "bEnableNativeDesktop"))
	EBugSplatHangPolicy DesktopHangPolicy;

	UPROPERTY(Config, EditAnywhere, Category = "Desktop (bugsplat-native)",
		Meta = (DisplayName = "Open Support URL", ToolTip = "Open the support-response URL in the browser after an interactive upload.", EditCondition = "bEnableNativeDesktop"))
	bool bDesktopOpenSupportUrl;

	UPROPERTY(Config, EditAnywhere, Category = "Replay",
		Meta = (DisplayName = "Enable Replay", ToolTip = "Keep the last few low frame rate screenshots in memory and add them to crash reports as one bugsplat-replay.bsr attachment. Nothing is uploaded unless a crash report is sent. See the README for the platforms and engine versions that attach it."))
	bool bEnableReplay;

	UPROPERTY(Config, EditAnywhere, Category = "Replay",
		Meta = (DisplayName = "Include On Ensures", ToolTip = "Also add the replay to non-fatal ensure reports, at most once every 30 seconds. Writing the replay into a report briefly blocks the thread that hit the ensure. Unreal Engine 5.8 and newer.", EditCondition = "bEnableReplay"))
	bool bReplayOnEnsures;

	UPROPERTY(Config, EditAnywhere, Category = "Replay",
		Meta = (DisplayName = "Frame Interval (ms)", ToolTip = "Milliseconds between replay frames", ClampMin = "100", UIMin = "100", EditCondition = "bEnableReplay"))
	int32 ReplayIntervalMs;

	UPROPERTY(Config, EditAnywhere, Category = "Replay",
		Meta = (DisplayName = "Frames Kept", ToolTip = "Number of frames in the replay buffer. The buffer is capped at 16 MiB, so fewer frames are kept if Frames Kept times Frame Slot Size is larger.", ClampMin = "1", ClampMax = "120", UIMin = "1", UIMax = "120", EditCondition = "bEnableReplay"))
	int32 ReplayFrameCount;

	UPROPERTY(Config, EditAnywhere, Category = "Replay",
		Meta = (DisplayName = "Frame Slot Size (KiB)", ToolTip = "Space reserved for each JPEG frame. A frame that doesn't fit is re-encoded once at lower quality and dropped if it still doesn't fit.", ClampMin = "4", ClampMax = "1024", UIMin = "4", UIMax = "1024", EditCondition = "bEnableReplay"))
	int32 ReplaySlotCapacityKiB;

	UPROPERTY(Config, EditAnywhere, Category = "Replay",
		Meta = (DisplayName = "Max Frame Size (px)", ToolTip = "Frames are scaled down so their long edge is at most this many pixels", ClampMin = "64", ClampMax = "4096", UIMin = "64", UIMax = "4096", EditCondition = "bEnableReplay"))
	int32 ReplayMaxSize;

	UPROPERTY(Config, EditAnywhere, Category = "Replay",
		Meta = (DisplayName = "JPEG Quality", ToolTip = "JPEG quality of replay frames", ClampMin = "1", ClampMax = "100", UIMin = "1", UIMax = "100", EditCondition = "bEnableReplay"))
	int32 ReplayJpegQuality;

	UPROPERTY(Config, EditAnywhere, Category = "Breadcrumbs",
		Meta = (DisplayName = "Enable Breadcrumbs", ToolTip = "Keep the latest breadcrumbs and log lines in memory and add them to crash reports as one bugsplat-breadcrumbs.bsb attachment. Nothing is uploaded unless a crash report is sent. Independent of replay."))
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
