// Copyright BugSplat. All Rights Reserved.

#include "BugSplatBreadcrumbs.h"
#include "BugSplatEditorSettings.h"

#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/OutputDeviceRedirector.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "HAL/PlatformFileManager.h"
#include "HAL/PlatformProcess.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace BugSplatBreadcrumbsTest
{
	// Stays false when the project's ini doesn't have the key.
	static bool IsTurnedOn()
	{
		bool bValue = false;
		GConfig->GetBool(TEXT("/Script/BugSplatRuntime.BugSplatEditorSettings"), TEXT("bEnableBreadcrumbs"), bValue, GEngineIni);
		return bValue;
	}

	static bool BufferContains(const ANSICHAR* Text)
	{
		const uint8* Buffer = static_cast<const uint8*>(FBugSplatBreadcrumbs::GetBuffer());
		const int64 Length = FCStringAnsi::Strlen(Text);
		const int64 Last = FBugSplatBreadcrumbs::GetBufferSize() - Length;
		for (int64 Offset = 0; Buffer && Offset <= Last; ++Offset)
		{
			if (FMemory::Memcmp(Buffer + Offset, Text, Length) == 0)
			{
				return true;
			}
		}
		return false;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBugSplatBreadcrumbsOffByDefaultTest, "BugSplat.Breadcrumbs.OffByDefault",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FBugSplatBreadcrumbsOffByDefaultTest::RunTest(const FString& Parameters)
{
	const bool bTurnedOn = BugSplatBreadcrumbsTest::IsTurnedOn();

	TestEqual(TEXT("Enable Breadcrumbs setting"), GetDefault<UBugSplatEditorSettings>()->bEnableBreadcrumbs, bTurnedOn);
	TestEqual(TEXT("Breadcrumbs are enabled"), FBugSplatBreadcrumbs::IsEnabled(), bTurnedOn);
	if (bTurnedOn)
	{
		AddInfo(TEXT("This project turns breadcrumbs on, so the checks for breadcrumbs being off were skipped"));
		return true;
	}

	FBugSplatBreadcrumbs::Add(TEXT("Added while off"));
	UBugSplatBreadcrumbs::AddBreadcrumb(TEXT("Added while off from Blueprint"), TEXT("default"), EBugSplatBreadcrumbLevel::Info, {});
	TestFalse(TEXT("Anything was recorded"), FBugSplatBreadcrumbs::HasEntries());
	TestNull(TEXT("Breadcrumb buffer"), FBugSplatBreadcrumbs::GetBuffer());
	TestEqual(TEXT("Breadcrumb buffer size"), FBugSplatBreadcrumbs::GetBufferSize(), int64(0));

	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("BugSplat"), TEXT("BreadcrumbsTest"));
	TestFalse(TEXT("The breadcrumb directory can be changed"), FBugSplatBreadcrumbs::SetDirectory(Directory));
	TestFalse(TEXT("A directory was created"), FPaths::DirectoryExists(Directory));
	TestTrue(TEXT("No breadcrumb file is written"), FBugSplatBreadcrumbs::EnableFile().IsEmpty());
	FBugSplatBreadcrumbs::FlushFile();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBugSplatBreadcrumbsLogMessagesTest, "BugSplat.Breadcrumbs.LogMessages",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FBugSplatBreadcrumbsLogMessagesTest::RunTest(const FString& Parameters)
{
	const UBugSplatEditorSettings* Settings = GetDefault<UBugSplatEditorSettings>();
	const bool bBreadcrumbs = BugSplatBreadcrumbsTest::IsTurnedOn();
	const bool bLogMessages = bBreadcrumbs && Settings->bBreadcrumbsLog && Settings->BreadcrumbsLogLevel <= EBugSplatBreadcrumbLevel::Error;

	FBugSplatBreadcrumbs::Add(TEXT("BugSplatTestBreadcrumb"));
	TestEqual(TEXT("The breadcrumb is in the buffer"), BugSplatBreadcrumbsTest::BufferContains("BugSplatTestBreadcrumb"), bBreadcrumbs);

	{
		// Logged directly, because the framework lowers expected UE_LOG errors to Verbose, below the level that is kept.
		TGuardValue<bool> SuppressLogs(bSuppressLogs, true);
		GLog->Log(LogTemp.GetCategoryName(), ELogVerbosity::Error, TEXT("BugSplatTestLogMessage"));
		GLog->Flush();
	}
	TestEqual(TEXT("The log message is a breadcrumb in the buffer"), BugSplatBreadcrumbsTest::BufferContains("logBugSplatTestLogMessage{\"channel\":\"LogTemp\"}"), bLogMessages);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBugSplatBreadcrumbsFailedFlushTest, "BugSplat.Breadcrumbs.FailedFlush",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// A flush that can't write the file must not keep the background writer away from it.
bool FBugSplatBreadcrumbsFailedFlushTest::RunTest(const FString& Parameters)
{
	const FString Path = FBugSplatBreadcrumbs::EnableFile();
	if (Path.IsEmpty())
	{
		AddInfo(TEXT("Breadcrumbs are off or have no file, so the check was skipped"));
		return true;
	}

	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
	if (!PlatformFile.SetReadOnly(*Path, true))
	{
		AddInfo(TEXT("The breadcrumb file can't be made read-only, so the check was skipped"));
		return true;
	}
	FBugSplatBreadcrumbs::FlushFile();
	PlatformFile.SetReadOnly(*Path, false);

	FBugSplatBreadcrumbs::Add(TEXT("BugSplatTestAfterFailedFlush"));
	bool bWritten = false;
	const double WaitUntil = FPlatformTime::Seconds() + 5.0;
	while (!bWritten && FPlatformTime::Seconds() < WaitUntil)
	{
		FPlatformProcess::Sleep(0.05f);
		TArray<uint8> Bytes;
		if (FFileHelper::LoadFileToArray(Bytes, *Path))
		{
			const ANSICHAR* Text = "BugSplatTestAfterFailedFlush";
			const int32 Length = FCStringAnsi::Strlen(Text);
			for (int32 Offset = 0; !bWritten && Offset + Length <= Bytes.Num(); ++Offset)
			{
				bWritten = FMemory::Memcmp(Bytes.GetData() + Offset, Text, Length) == 0;
			}
		}
	}
	TestTrue(TEXT("The writer updated the file after the failed flush"), bWritten);
	return true;
}

#endif
