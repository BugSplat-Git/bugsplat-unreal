// Copyright BugSplat. All Rights Reserved.

#include "BugSplatEditorSettings.h"
#include "BugSplatReplay.h"
#include "BugSplatReplayModule.h"

#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBugSplatReplayOffByDefaultTest, "BugSplat.Replay.OffByDefault",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FBugSplatReplayOffByDefaultTest::RunTest(const FString& Parameters)
{
	// Stays false when the project's ini doesn't have the key.
	bool bTurnedOn = false;
	GConfig->GetBool(TEXT("/Script/BugSplatRuntime.BugSplatEditorSettings"), TEXT("bEnableReplay"), bTurnedOn, GEngineIni);

	TestEqual(TEXT("Enable Replay setting"), GetDefault<UBugSplatEditorSettings>()->bEnableReplay, bTurnedOn);
	if (bTurnedOn)
	{
		AddInfo(TEXT("This project turns replay on, so the checks for replay being off were skipped"));
		return true;
	}

	FBugSplatReplayModule& Replay = FBugSplatReplayModule::Get();
	TestFalse(TEXT("Replay is enabled"), Replay.IsEnabled());
	TestFalse(TEXT("Replay is recording"), Replay.IsRecording());
	TestNull(TEXT("Replay buffer"), Replay.GetReplayBuffer());
	TestEqual(TEXT("Replay buffer size"), Replay.GetReplayBufferSize(), int64(0));
	TestTrue(TEXT("No replay file is written"), Replay.EnableReplayFile().IsEmpty());

	UBugSplatReplay::Pause();
	UBugSplatReplay::Resume();
	TestFalse(TEXT("Replay is recording after Resume"), UBugSplatReplay::IsRecording());
	return true;
}

#endif
