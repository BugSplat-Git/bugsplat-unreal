// Copyright BugSplat. All Rights Reserved.

#include "BugSplatReplayModule.h"
#include "BugSplatReplay.h"
#include "BugSplatReplayRecorder.h"

#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CoreDelegates.h"
#include "Misc/Paths.h"

namespace BugSplatReplay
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
		return GConfig && GConfig->GetBool(SettingsSection, TEXT("bEnableReplay"), bEnabled, GEngineIni) && bEnabled;
	}

	static FBugSplatReplayConfig ReadConfig()
	{
		FBugSplatReplayConfig Config;
		Config.IntervalMs = ReadSetting(TEXT("ReplayIntervalMs"), Config.IntervalMs, 100, 60000);
		Config.FrameCount = ReadSetting(TEXT("ReplayFrameCount"), Config.FrameCount, 1, 120);
		Config.SlotCapacity = ReadSetting(TEXT("ReplaySlotCapacityKiB"), Config.SlotCapacity / 1024, 4, 1024) * 1024;
		while (Config.FrameCount > 1 && FBugSplatReplayRecorder::GetBufferSize(Config) > 16 * 1024 * 1024)
		{
			--Config.FrameCount;
		}
		Config.MaxSize = ReadSetting(TEXT("ReplayMaxSize"), Config.MaxSize, 64, 4096);
		Config.JpegQuality = ReadSetting(TEXT("ReplayJpegQuality"), Config.JpegQuality, 1, 100);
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
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("BugSplat"), TEXT("Replay"));
	}

	static FString PluginVersion()
	{
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("BugSplat"));
		return Plugin.IsValid() ? Plugin->GetDescriptor().VersionName : FString();
	}
}

void FBugSplatReplayModule::StartupModule()
{
	if (GIsEditor || IsRunningCommandlet() || !BugSplatReplay::ReadEnabled())
	{
		return;
	}

	Recorder = MakeUnique<FBugSplatReplayRecorder>(BugSplatReplay::ReadConfig(), BugSplatReplay::PluginVersion());
	SetDirectory(BugSplatReplay::DefaultDirectory());
	PostEngineInitHandle = BugSplatReplay::OnPostEngineInit().AddRaw(this, &FBugSplatReplayModule::OnPostEngineInit);
	PreExitHandle = FCoreDelegates::OnPreExit.AddRaw(this, &FBugSplatReplayModule::OnPreExit);
}

void FBugSplatReplayModule::ShutdownModule()
{
	BugSplatReplay::OnPostEngineInit().Remove(PostEngineInitHandle);
	FCoreDelegates::OnPreExit.Remove(PreExitHandle);
	Recorder.Reset();
}

FBugSplatReplayModule& FBugSplatReplayModule::Get()
{
	return FModuleManager::LoadModuleChecked<FBugSplatReplayModule>("BugSplatReplay");
}

bool FBugSplatReplayModule::IsAvailable()
{
	return FModuleManager::Get().IsModuleLoaded("BugSplatReplay");
}

void FBugSplatReplayModule::OnPostEngineInit()
{
	if (Recorder)
	{
		Recorder->Start();
	}
}

void FBugSplatReplayModule::OnPreExit()
{
	if (Recorder)
	{
		Recorder->Stop();
	}
}

bool FBugSplatReplayModule::IsEnabled() const
{
	return Recorder.IsValid();
}

bool FBugSplatReplayModule::IsRecording() const
{
	return Recorder && Recorder->IsRecording();
}

void FBugSplatReplayModule::Pause()
{
	if (Recorder)
	{
		Recorder->SetPaused(true);
	}
}

void FBugSplatReplayModule::Resume()
{
	if (Recorder)
	{
		Recorder->SetPaused(false);
	}
}

void FBugSplatReplayModule::StopForCrash()
{
	if (Recorder)
	{
		Recorder->StopForCrash();
	}
}

bool FBugSplatReplayModule::IsPaused() const
{
	return Recorder && Recorder->IsPaused();
}

const TCHAR* FBugSplatReplayModule::GetReplayFileName()
{
	return TEXT("bugsplat-replay.bsr");
}

const void* FBugSplatReplayModule::GetReplayBuffer() const
{
	return Recorder ? Recorder->GetBuffer() : nullptr;
}

int64 FBugSplatReplayModule::GetReplayBufferSize() const
{
	return Recorder ? Recorder->GetBufferSize() : 0;
}

FString FBugSplatReplayModule::GetDirectory() const
{
	return Directory.IsEmpty() ? FString() : IFileManager::Get().ConvertToAbsolutePathForExternalAppForWrite(*Directory);
}

bool FBugSplatReplayModule::SetDirectory(const FString& InDirectory)
{
	if (!Recorder)
	{
		return false;
	}

	IFileManager& FileManager = IFileManager::Get();
	if (!FileManager.MakeDirectory(*InDirectory, true))
	{
		return false;
	}

	Directory = InDirectory;
	return true;
}

FString FBugSplatReplayModule::EnableReplayFile(float PreserveExistingSeconds)
{
	if (!Recorder || Directory.IsEmpty())
	{
		return FString();
	}

	const FString Path = FPaths::Combine(Directory, GetReplayFileName());
	if (!Recorder->EnableFile(Path, PreserveExistingSeconds))
	{
		UE_LOG(LogBugSplatReplay, Log, TEXT("Replay can't write %s"), *Path);
		return FString();
	}
	return IFileManager::Get().ConvertToAbsolutePathForExternalAppForWrite(*Path);
}

void UBugSplatReplay::Pause()
{
	if (FBugSplatReplayModule::IsAvailable())
	{
		FBugSplatReplayModule::Get().Pause();
	}
}

void UBugSplatReplay::Resume()
{
	if (FBugSplatReplayModule::IsAvailable())
	{
		FBugSplatReplayModule::Get().Resume();
	}
}

bool UBugSplatReplay::IsPaused()
{
	return FBugSplatReplayModule::IsAvailable() && FBugSplatReplayModule::Get().IsPaused();
}

bool UBugSplatReplay::IsRecording()
{
	return FBugSplatReplayModule::IsAvailable() && FBugSplatReplayModule::Get().IsRecording();
}

IMPLEMENT_MODULE(FBugSplatReplayModule, BugSplatReplay)
