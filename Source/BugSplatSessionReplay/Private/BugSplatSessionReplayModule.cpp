// Copyright BugSplat. All Rights Reserved.

#include "BugSplatSessionReplayModule.h"
#include "BugSplatSessionReplay.h"
#include "BugSplatSessionReplayRecorder.h"

#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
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
		Config.FrameCount = ReadSetting(TEXT("SessionReplayFrameCount"), Config.FrameCount, 1, 120);
		Config.SlotCapacity = ReadSetting(TEXT("SessionReplaySlotCapacityKiB"), Config.SlotCapacity / 1024, 4, 1024) * 1024;
		while (Config.FrameCount > 1 && FBugSplatSessionReplayRecorder::GetBufferSize(Config) > 16 * 1024 * 1024)
		{
			--Config.FrameCount;
		}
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

	static FString PluginVersion()
	{
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("BugSplat"));
		return Plugin.IsValid() ? Plugin->GetDescriptor().VersionName : FString();
	}
}

void FBugSplatSessionReplayModule::StartupModule()
{
	if (GIsEditor || IsRunningCommandlet() || !BugSplatSessionReplay::ReadEnabled())
	{
		return;
	}

	Recorder = MakeUnique<FBugSplatSessionReplayRecorder>(BugSplatSessionReplay::ReadConfig(), BugSplatSessionReplay::PluginVersion());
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

const TCHAR* FBugSplatSessionReplayModule::GetReplayFileName()
{
	return TEXT("bugsplat-replay.bsr");
}

const void* FBugSplatSessionReplayModule::GetReplayBuffer() const
{
	return Recorder ? Recorder->GetBuffer() : nullptr;
}

int64 FBugSplatSessionReplayModule::GetReplayBufferSize() const
{
	return Recorder ? Recorder->GetBufferSize() : 0;
}

FString FBugSplatSessionReplayModule::GetDirectory() const
{
	return Directory.IsEmpty() ? FString() : IFileManager::Get().ConvertToAbsolutePathForExternalAppForWrite(*Directory);
}

bool FBugSplatSessionReplayModule::SetDirectory(const FString& InDirectory)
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

	// Leftovers from an earlier run are not this session's frames.
	TArray<FString> StaleFiles;
	FileManager.FindFiles(StaleFiles, *FPaths::Combine(InDirectory, TEXT("bugsplat-replay*")), true, false);
	for (const FString& StaleFile : StaleFiles)
	{
		FileManager.Delete(*FPaths::Combine(InDirectory, StaleFile), false, true, true);
	}

	Directory = InDirectory;
	return true;
}

FString FBugSplatSessionReplayModule::EnableReplayFile()
{
	if (!Recorder || Directory.IsEmpty())
	{
		return FString();
	}

	const FString Path = FPaths::Combine(Directory, GetReplayFileName());
	if (!Recorder->EnableFile(Path))
	{
		UE_LOG(LogBugSplatSessionReplay, Log, TEXT("Session replay can't write %s"), *Path);
		return FString();
	}
	return IFileManager::Get().ConvertToAbsolutePathForExternalAppForWrite(*Path);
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

IMPLEMENT_MODULE(FBugSplatSessionReplayModule, BugSplatSessionReplay)
