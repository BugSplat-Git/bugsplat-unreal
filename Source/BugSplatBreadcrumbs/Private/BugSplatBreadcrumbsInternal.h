// Copyright BugSplat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "BugSplatBreadcrumbs.h"
#include "Runtime/Launch/Resources/Version.h"

#ifndef BUGSPLAT_UE_AT_LEAST
#define BUGSPLAT_UE_AT_LEAST(Major, Minor) (ENGINE_MAJOR_VERSION > Major || (ENGINE_MAJOR_VERSION == Major && ENGINE_MINOR_VERSION >= Minor))
#endif

namespace BugSplatBreadcrumbs
{
	void SetEnabled(bool bEnabled);
	bool ReadEnabledSetting();
	void AddBreadcrumb(FStringView Message, FStringView Category, EBugSplatBreadcrumbLevel Level, const TMap<FString, FString>* Data);
	void AddLogLine(FName Category, EBugSplatBreadcrumbLevel Level, const TCHAR* Message);
	void StopFile();
}
