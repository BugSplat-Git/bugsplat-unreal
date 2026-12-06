// Copyright BugSplat. All Rights Reserved.

#include "BugSplatSessionReplayModule.h"
#include "BugSplatSessionReplay.h"
#include "BugSplatSessionReplayRecorder.h"

#include "Misc/ConfigCacheIni.h"
#include "Misc/CoreDelegates.h"
#include "Misc/Paths.h"

namespace BugSplatSessionReplay
{
	static const TCHAR* SettingsSection = TEXT("/Script/BugSplatRuntime.BugSplatEditorSettings");

	static int32 ReadSetting(const TCHAR* Key, int32 Default, int32 Min, int32 Max)
	{
		int32 Value = Default;
		GConfig->GetInt(SettingsSection, Key, Value, GEngineIni);
		return FMath::Clamp(Value, Min, Max);
	}

	static bool ReadEnabled()
	{
		bool bEnabled = false;
		return GConfig && GConfig->GetBool(SettingsSection, TEXT("bEnableSessionReplay"), bEnabled, GEngineIni) && bEnabled;
	}

	static FBugSplatSessionReplayConfig ReadConfig()
	{
		FBugSplatSessionReplayConfig Config;
		Config.IntervalMs = ReadSetting(TEXT("SessionReplayIntervalMs"), Config.IntervalMs, 100, 60000);
		Config.FrameCount = ReadSetting(TEXT("SessionReplayFrameCount"), Config.FrameCount, 1, 100);
		Config.MaxSize = ReadSetting(TEXT("SessionReplayMaxSize"), Config.MaxSize, 64, 4096);
		Config.JpegQuality = ReadSetting(TEXT("SessionReplayJpegQuality"), Config.JpegQuality, 1, 100);
		return Config;
	}

	static FSimpleMulticastDelegate& OnPostEngineInit()
	{
#if BUGSPLAT_UE_AT_LEAST(5, 8)
		return FCoreDelegates::GetOnPostEngineInit();
#else
		return FCoreDelegates::OnPostEngineInit;
#endif
	}

	static FString DefaultDirectory()
	{
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("BugSplat"), TEXT("SessionReplay"));
	}
}

void FBugSplatSessionReplayModule::StartupModule()
{
	if (GIsEditor || IsRunningCommandlet() || !BugSplatSessionReplay::ReadEnabled())
	{
		return;
	}

	SetDirectory(BugSplatSessionReplay::DefaultDirectory());
	PostEngineInitHandle = BugSplatSessionReplay::OnPostEngineInit().AddRaw(this, &FBugSplatSessionReplayModule::OnPostEngineInit);
	PreExitHandle = FCoreDelegates::OnPreExit.AddRaw(this, &FBugSplatSessionReplayModule::OnPreExit);
}

void FBugSplatSessionReplayModule::ShutdownModule()
{
	BugSplatSessionReplay::OnPostEngineInit().Remove(PostEngineInitHandle);
	FCoreDelegates::OnPreExit.Remove(PreExitHandle);
	Recorder.Reset();
}

FBugSplatSessionReplayModule& FBugSplatSessionReplayModule::Get()
{
	return FModuleManager::LoadModuleChecked<FBugSplatSessionReplayModule>("BugSplatSessionReplay");
}

bool FBugSplatSessionReplayModule::IsAvailable()
{
	return FModuleManager::Get().IsModuleLoaded("BugSplatSessionReplay");
}

void FBugSplatSessionReplayModule::OnPostEngineInit()
{
	if (Recorder)
	{
		Recorder->Start();
	}
}

void FBugSplatSessionReplayModule::OnPreExit()
{
	if (Recorder)
	{
		Recorder->Stop();
	}
}

bool FBugSplatSessionReplayModule::IsEnabled() const
{
	return Recorder.IsValid();
}

bool FBugSplatSessionReplayModule::IsRecording() const
{
	return Recorder && Recorder->IsRecording();
}

void FBugSplatSessionReplayModule::Pause()
{
	if (Recorder)
	{
		Recorder->SetPaused(true);
	}
}

void FBugSplatSessionReplayModule::Resume()
{
	if (Recorder)
	{
		Recorder->SetPaused(false);
	}
}

void FBugSplatSessionReplayModule::StopForCrash()
{
	if (Recorder)
	{
		Recorder->StopForCrash();
	}
}

bool FBugSplatSessionReplayModule::IsPaused() const
{
	return Recorder && Recorder->IsPaused();
}

FString FBugSplatSessionReplayModule::GetDirectory() const
{
	return Recorder ? Recorder->GetDirectory() : FString();
}

bool FBugSplatSessionReplayModule::SetDirectory(const FString& Directory)
{
	if (GIsEditor || IsRunningCommandlet() || !BugSplatSessionReplay::ReadEnabled() || (Recorder && Recorder->IsRecording()))
	{
		return false;
	}

	const bool bPaused = Recorder && Recorder->IsPaused();
	TUniquePtr<FBugSplatSessionReplayRecorder> NewRecorder = MakeUnique<FBugSplatSessionReplayRecorder>(BugSplatSessionReplay::ReadConfig(), Directory);
	if (!NewRecorder->Prepare())
	{
		UE_LOG(LogBugSplatSessionReplay, Log, TEXT("Session replay is not recording: can't write to %s"), *NewRecorder->GetDirectory());
		return false;
	}

	NewRecorder->SetPaused(bPaused);
	Recorder = MoveTemp(NewRecorder);
	return true;
}

TArray<FString> FBugSplatSessionReplayModule::GetReplayFiles() const
{
	return Recorder ? Recorder->GetReplayFiles() : TArray<FString>();
}

TArray<FString> FBugSplatSessionReplayModule::GetReplayFilePaths() const
{
	return Recorder ? Recorder->GetReplayFilePaths() : TArray<FString>();
}

void UBugSplatSessionReplay::Pause()
{
	if (FBugSplatSessionReplayModule::IsAvailable())
	{
		FBugSplatSessionReplayModule::Get().Pause();
	}
}

void UBugSplatSessionReplay::Resume()
{
	if (FBugSplatSessionReplayModule::IsAvailable())
	{
		FBugSplatSessionReplayModule::Get().Resume();
	}
}

bool UBugSplatSessionReplay::IsPaused()
{
	return FBugSplatSessionReplayModule::IsAvailable() && FBugSplatSessionReplayModule::Get().IsPaused();
}

bool UBugSplatSessionReplay::IsRecording()
{
	return FBugSplatSessionReplayModule::IsAvailable() && FBugSplatSessionReplayModule::Get().IsRecording();
}

TArray<FString> UBugSplatSessionReplay::GetReplayFiles()
{
	return FBugSplatSessionReplayModule::IsAvailable() ? FBugSplatSessionReplayModule::Get().GetReplayFiles() : TArray<FString>();
}

IMPLEMENT_MODULE(FBugSplatSessionReplayModule, BugSplatSessionReplay)
