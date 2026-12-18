// Copyright BugSplat. All Rights Reserved.

#include "BugSplatEditorSettings.h"

UBugSplatEditorSettings::UBugSplatEditorSettings(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	BugSplatDatabase = TEXT("");
	BugSplatApp = TEXT("");
	BugSplatVersion = TEXT("");
	BugSplatClientId = TEXT("");
	BugSplatClientSecret = TEXT("");
	bUpdateEngineDataRouterUrl = true;
	bUploadDebugSymbols = false;
	bEnableCrashReportingIos = true;
	bEnableCrashReportingAndroid = true;
	bEnableReplay = false;
	bReplayOnEnsures = false;
	ReplayIntervalMs = 1000;
	ReplayFrameCount = 20;
	ReplaySlotCapacityKiB = 96;
	ReplayMaxSize = 640;
	ReplayJpegQuality = 60;
	bEnableBreadcrumbs = false;
	BreadcrumbSlots = 256;
	// These apply only once breadcrumbs are on.
	bBreadcrumbsOnEnsures = true;
	bBreadcrumbsNavigation = true;
	bBreadcrumbsLifecycle = true;
	bBreadcrumbsMemory = true;
	bBreadcrumbsPerformance = true;
	BreadcrumbsLongFrameMs = 500;
	bBreadcrumbsNetwork = true;
	bBreadcrumbsEnsures = true;
	bBreadcrumbsConsoleCommands = false;
	bBreadcrumbsLog = true;
	BreadcrumbsLogLevel = EBugSplatBreadcrumbLevel::Warning;
}

bool UBugSplatEditorSettings::HasValidCrashReporterSettings() const
{
	return !BugSplatDatabase.IsEmpty() && !BugSplatApp.IsEmpty() && !BugSplatVersion.IsEmpty();
}

bool UBugSplatEditorSettings::HasValidSymbolUploadSettings() const
{
	return !BugSplatDatabase.IsEmpty() && !BugSplatApp.IsEmpty() && !BugSplatVersion.IsEmpty() && !BugSplatClientId.IsEmpty() && !BugSplatClientSecret.IsEmpty();
}

#if WITH_EDITOR
bool UBugSplatEditorSettings::CanEditChange(const FProperty* InProperty) const
{
	const bool ParentVal = Super::CanEditChange(InProperty);

	if (InProperty->GetFName() == GET_MEMBER_NAME_CHECKED(UBugSplatEditorSettings, bUploadDebugSymbols))
	{
		return ParentVal && HasValidSymbolUploadSettings();
	}

	return ParentVal;
}
#endif