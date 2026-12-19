// Copyright BugSplat. All Rights Reserved.

#include "../BugSplatEnvironment.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FBugSplatEnvironmentTest,
	"BugSplat.Environment",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FBugSplatEnvironmentTest::RunTest(const FString& Parameters)
{
	const auto Expect = [this](const TCHAR* Label, const TCHAR* SubLabel, const TCHAR* Architecture, const TCHAR* Expected)
	{
		TestTrue(FString::Printf(TEXT("\"%s\" and \"%s\" give \"%s\""), Label, SubLabel, Expected),
			FBugSplatEnvironment::Describe(Label, SubLabel, Architecture).Equals(Expected, ESearchCase::CaseSensitive));
	};

	Expect(TEXT("macOS 27.2.1"), TEXT("26B131"), TEXT("arm64"), TEXT("macOS 27.2.1 (26B131) arm64"));
	Expect(TEXT("Windows 11 (22H2) [10.0.22621.3958]"), TEXT(""), TEXT("x64"), TEXT("Windows 11 (22H2) [10.0.22621.3958] x64"));
	Expect(TEXT("Ubuntu 20.04.6 LTS"), TEXT("5.15.0-118-generic"), TEXT("x64"), TEXT("Ubuntu 20.04.6 LTS (5.15.0-118-generic) x64"));
	Expect(TEXT("IOS"), TEXT("27.0.0"), TEXT("arm64"), TEXT("iOS 27.0.0 arm64"));
	Expect(TEXT("Android"), TEXT("13"), TEXT("arm64-v8a"), TEXT("Android 13 arm64-v8a"));
	Expect(TEXT("GenericOSVersionLabel"), TEXT("GenericOSSubVersionLabel"), TEXT("x64"), TEXT(""));
	TestFalse(TEXT("this device has an environment"), FBugSplatEnvironment::Current().IsEmpty());
	return true;
}

#endif
