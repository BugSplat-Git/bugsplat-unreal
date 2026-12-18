// Copyright BugSplat. All Rights Reserved.

#include "BugSplatReplayPauseGate.h"

#include "Async/Async.h"
#include "HAL/PlatformProcess.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBugSplatReplayPauseGateTest, "BugSplat.Replay.PauseGate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FBugSplatReplayPauseGateTest::RunTest(const FString& Parameters)
{
	{
		FBugSplatReplayPauseGate Gate;
		TestFalse(TEXT("A new gate is paused"), Gate.IsPaused());
		TestFalse(TEXT("A new gate blocks capture"), Gate.IsBlocked());

		Gate.Pause();
		TestTrue(TEXT("Paused after Pause"), Gate.IsPaused());
		TestTrue(TEXT("Blocked after Pause"), Gate.IsBlocked());

		const uint32 Ticket = Gate.BeginResume();
		TestFalse(TEXT("Paused after BeginResume"), Gate.IsPaused());
		TestTrue(TEXT("Blocked until the resume finishes"), Gate.IsBlocked());
		TestTrue(TEXT("The latest resume finishes"), Gate.FinishResume(Ticket));
		TestFalse(TEXT("Blocked after the resume finished"), Gate.IsBlocked());
		TestFalse(TEXT("The same resume finishes twice"), Gate.FinishResume(Ticket));
	}

	// A resume that finishes after a newer pause must leave capture blocked.
	{
		FBugSplatReplayPauseGate Gate;
		Gate.Pause();
		const uint32 Stale = Gate.BeginResume();
		Gate.Pause();
		TestFalse(TEXT("A resume from before the latest pause finishes"), Gate.FinishResume(Stale));
		TestTrue(TEXT("Paused after a stale resume"), Gate.IsPaused());
		TestTrue(TEXT("Blocked after a stale resume"), Gate.IsBlocked());

		// Only the latest resume unblocks, whichever of the two finishes first.
		const uint32 Latest = Gate.BeginResume();
		TestFalse(TEXT("The older of two resumes finishes"), Gate.FinishResume(Stale));
		TestTrue(TEXT("Blocked until the latest resume finishes"), Gate.IsBlocked());
		TestTrue(TEXT("The latest of two resumes finishes"), Gate.FinishResume(Latest));
		TestFalse(TEXT("Blocked after the latest resume finished"), Gate.IsBlocked());
	}

	// The same on two threads. The other thread stands in for the render thread and finishes each resume while this
	// one pauses again. Whichever of the two gets there first, capture must be blocked once both are done.
	if (FPlatformProcess::SupportsMultithreading())
	{
		FBugSplatReplayPauseGate Gate;
		std::atomic<uint32> Pending{ 0 };
		std::atomic<int32> Finished{ 0 };
		std::atomic<bool> bDone{ false };
		TFuture<void> Finisher = Async(EAsyncExecution::Thread, [&Gate, &Pending, &Finished, &bDone]()
		{
			while (!bDone)
			{
				const uint32 Ticket = Pending.exchange(0);
				if (Ticket == 0)
				{
					FPlatformProcess::YieldThread();
					continue;
				}
				Gate.FinishResume(Ticket);
				++Finished;
			}
		});

		constexpr int32 Rounds = 100000;
		int32 Unblocked = 0;
		for (int32 Round = 1; Round <= Rounds; ++Round)
		{
			Pending = Gate.BeginResume();
			// The other thread gets a head start that changes every round, so the two meet at different points.
			for (int32 Spin = Round % 64; Spin > 0 && Finished != Round; --Spin)
			{
			}
			Gate.Pause();
			while (Finished != Round)
			{
				FPlatformProcess::YieldThread();
			}
			if (!Gate.IsBlocked() || !Gate.IsPaused())
			{
				++Unblocked;
			}
		}
		bDone = true;
		Finisher.Wait();
		TestEqual(TEXT("Pauses undone by a resume that finished late"), Unblocked, 0);
	}

	return true;
}

#endif
