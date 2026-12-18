// Copyright BugSplat. All Rights Reserved.

#include "BugSplatReplayRecorder.h"

#include "HAL/PlatformFileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBugSplatReplayFileHoldTest, "BugSplat.Replay.FileHold",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FBugSplatReplayFileHoldTest::RunTest(const FString& Parameters)
{
	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("BugSplat"), TEXT("Automation")));
	const FString Path = FPaths::Combine(Directory, TEXT("file-hold-test.bsr"));
	PlatformFile.CreateDirectoryTree(*Directory);

	FBugSplatReplayConfig Config;
	Config.FrameCount = 4;
	Config.SlotCapacity = 1024;
	{
		FBugSplatReplayRecorder Recorder(Config, TEXT("test"));
		const bool bFileEnabled = Recorder.EnableFile(Path, 0.0f);
		TestTrue(TEXT("The replay file is written"), bFileEnabled);
		if (!bFileEnabled)
		{
			return false;
		}

		uint8 Fill = 0;
		const auto AddFrame = [&Recorder, &Fill]()
		{
			TArray64<uint8> Frame;
			Frame.Init(++Fill, 200);
			Recorder.StoreFrame(Frame, FIntPoint(16, 16), int64(Fill) * 1000);
		};
		const auto IsFileCurrent = [&Recorder, &Path]()
		{
			TArray<uint8> Bytes;
			return FFileHelper::LoadFileToArray(Bytes, *Path)
				&& int64(Bytes.Num()) == Recorder.GetBufferSize()
				&& FMemory::Memcmp(Bytes.GetData(), Recorder.GetBuffer(), Bytes.Num()) == 0;
		};

		AddFrame();
		TestTrue(TEXT("A frame reaches the file"), IsFileCurrent());

		// The engine announces an ensure report, then moves the file into it.
		Recorder.OnSystemEnsure();
		AddFrame();
		TestFalse(TEXT("A frame reaches the file while the engine collects it"), IsFileCurrent());
		PlatformFile.DeleteFile(*Path);
		AddFrame();
		TestTrue(TEXT("The file is written in full once the engine has taken it"), IsFileCurrent());
		AddFrame();
		TestTrue(TEXT("Frames reach the file again after the engine has taken it"), IsFileCurrent());

		// The engine announces an ensure report and never takes the file.
		Recorder.OnSystemEnsure();
		AddFrame();
		TestFalse(TEXT("A frame reaches the file during the wait"), IsFileCurrent());
		Recorder.FileHoldUntil = 0.0;
		AddFrame();
		TestTrue(TEXT("The file is written in full once the wait is over"), IsFileCurrent());

		// A second ensure report during the wait, then a third after the engine took the file and no frame followed.
		Recorder.OnSystemEnsure();
		AddFrame();
		TestFalse(TEXT("A frame reaches the file before the second report"), IsFileCurrent());
		Recorder.OnSystemEnsure();
		TestTrue(TEXT("The second report gets the frame that waited"), IsFileCurrent());
		PlatformFile.DeleteFile(*Path);
		Recorder.OnSystemEnsure();
		TestTrue(TEXT("The third report gets a file"), IsFileCurrent());

		// A crash during the wait.
		Recorder.OnSystemEnsure();
		AddFrame();
		TestFalse(TEXT("A frame reaches the file before the crash"), IsFileCurrent());
		Recorder.RestoreMovedFile();
		TestTrue(TEXT("The file is written in full when a crash is handled"), IsFileCurrent());
	}

	PlatformFile.DeleteFile(*Path);
	return true;
}

#endif
