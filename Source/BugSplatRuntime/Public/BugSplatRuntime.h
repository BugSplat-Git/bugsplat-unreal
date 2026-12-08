// Copyright BugSplat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Modules/ModuleManager.h"

class UBugSplatEditorSettings;

class BUGSPLATRUNTIME_API FBugSplatRuntimeModule : public IModuleInterface
{
public:

	/** IModuleInterface implementation */
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

	static FBugSplatRuntimeModule& Get();

	UBugSplatEditorSettings* GetSettings() const;

	/** Gets a map of crash attributes to include in crash reports */
	TMap<FString, FString> GetCrashAttributes() const;

private:
	void SetupCrashReportingIos();
	void SetupCrashReportingAndroid();
	void SetupCrashReportingDesktop();
	void AddAttachmentsToCrashContext();

	FDelegateHandle PostEngineInitHandle;
	FDelegateHandle CrashContextHandle;
	FString ReplayCrashPath;
	FString BreadcrumbsCrashPath;
	bool bReplayOnEnsures = false;
	bool bBreadcrumbsOnEnsures = false;
	double LastEnsureReplaySeconds = -1.0e9;
	double LastEnsureBreadcrumbsSeconds = -1.0e9;

	UBugSplatEditorSettings* BugSplatEditorSettings;
	FTSTicker::FDelegateHandle HeartbeatTicker;
};
