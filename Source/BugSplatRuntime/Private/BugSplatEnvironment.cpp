// Copyright BugSplat. All Rights Reserved.

#include "BugSplatEnvironment.h"
#include "HAL/PlatformMisc.h"

namespace
{
#if PLATFORM_CPU_ARM_FAMILY
	const TCHAR* const ArchitectureName = PLATFORM_ANDROID ? TEXT("arm64-v8a") : TEXT("arm64");
#elif PLATFORM_CPU_X86_FAMILY
	const TCHAR* const ArchitectureName = PLATFORM_ANDROID ? TEXT("x86_64") : TEXT("x64");
#else
	const TCHAR* const ArchitectureName = TEXT("");
#endif
}

FString FBugSplatEnvironment::Current()
{
	FString OSVersionLabel;
	FString OSSubVersionLabel;
	FPlatformMisc::GetOSVersions(OSVersionLabel, OSSubVersionLabel);
	return Describe(OSVersionLabel, OSSubVersionLabel, ArchitectureName);
}

FString FBugSplatEnvironment::Describe(const FString& OSVersionLabel, const FString& OSSubVersionLabel, const FString& Architecture)
{
	// The engine's placeholders on platforms that don't implement GetOSVersions
	const FString Label = OSVersionLabel.StartsWith(TEXT("GenericOS")) ? FString() : OSVersionLabel.TrimStartAndEnd();
	const FString SubLabel = OSSubVersionLabel.StartsWith(TEXT("GenericOS")) ? FString() : OSSubVersionLabel.TrimStartAndEnd();
	if (Label.IsEmpty())
	{
		return FString();
	}

	// On mobile the first label is only the OS name and the second is its version. FString's == ignores case.
	static const TCHAR* const MobileNames[] = { TEXT("Android"), TEXT("iOS"), TEXT("tvOS"), TEXT("visionOS") };
	FString Environment = Label;
	bool bIsMobile = false;
	for (const TCHAR* MobileName : MobileNames)
	{
		if (Label == MobileName)
		{
			Environment = MobileName;
			bIsMobile = true;
		}
	}

	if (!SubLabel.IsEmpty())
	{
		Environment += bIsMobile ? TEXT(" ") + SubLabel : FString::Printf(TEXT(" (%s)"), *SubLabel);
	}
	if (!Architecture.IsEmpty())
	{
		Environment += TEXT(" ") + Architecture;
	}
	return Environment;
}
