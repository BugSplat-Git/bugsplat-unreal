// Copyright BugSplat. All Rights Reserved.

#include "BugSplatBreadcrumbs.h"
#include "BugSplatBreadcrumbsInternal.h"

#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/GenericPlatformCrashContext.h"
#include "GameFramework/GameStateBase.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CoreDelegates.h"
#include "Misc/OutputDevice.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "UObject/Package.h"
#include "UObject/UObjectGlobals.h"
#include <atomic>

#if PLATFORM_IOS || PLATFORM_ANDROID
// Core's handler slot; the engine installs its own handler there and the platform API has no getter to chain it.
extern void (*GMemoryWarningHandler)(const FGenericMemoryWarningContext& Context);
#endif

namespace BugSplatBreadcrumbs
{
	static const TCHAR* SettingsSection = TEXT("/Script/BugSplatRuntime.BugSplatEditorSettings");

	static bool ReadBool(const TCHAR* Key, bool bDefault)
	{
		bool bValue = bDefault;
		if (GConfig)
		{
			GConfig->GetBool(SettingsSection, Key, bValue, GEngineIni);
		}
		return bValue;
	}

	static int32 ReadInt(const TCHAR* Key, int32 Default, int32 Min, int32 Max)
	{
		int32 Value = Default;
		if (GConfig)
		{
			GConfig->GetInt(SettingsSection, Key, Value, GEngineIni);
		}
		return FMath::Clamp(Value, Min, Max);
	}

	static EBugSplatBreadcrumbLevel ReadLevel(const TCHAR* Key, EBugSplatBreadcrumbLevel Default)
	{
		FString Value;
		if (!GConfig || !GConfig->GetString(SettingsSection, Key, Value, GEngineIni))
		{
			return Default;
		}

		int32 Separator;
		if (Value.FindLastChar(TEXT(':'), Separator))
		{
			Value.RightChopInline(Separator + 1);
		}

		static const TCHAR* Names[] = { TEXT("Debug"), TEXT("Info"), TEXT("Warning"), TEXT("Error"), TEXT("Fatal") };
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Names); ++Index)
		{
			if (Value.Equals(Names[Index], ESearchCase::IgnoreCase))
			{
				return EBugSplatBreadcrumbLevel(Index);
			}
		}
		return Default;
	}

	static EBugSplatBreadcrumbLevel ToLevel(ELogVerbosity::Type Verbosity)
	{
		switch (Verbosity)
		{
		case ELogVerbosity::Fatal:
			return EBugSplatBreadcrumbLevel::Fatal;
		case ELogVerbosity::Error:
			return EBugSplatBreadcrumbLevel::Error;
		case ELogVerbosity::Warning:
			return EBugSplatBreadcrumbLevel::Warning;
		case ELogVerbosity::Display:
		case ELogVerbosity::Log:
			return EBugSplatBreadcrumbLevel::Info;
		default:
			return EBugSplatBreadcrumbLevel::Debug;
		}
	}

	static FSimpleMulticastDelegate& PostEngineInitDelegate()
	{
#if BUGSPLAT_UE_AT_LEAST(5, 8)
		return FCoreDelegates::GetOnPostEngineInit();
#else
		return FCoreDelegates::OnPostEngineInit;
#endif
	}

	static void Add(const TCHAR* Message, const TCHAR* Category, EBugSplatBreadcrumbLevel Level, const TMap<FString, FString>* Data = nullptr)
	{
		AddBreadcrumb(Message, Category, Level, Data);
	}

	class FLogOutputDevice : public FOutputDevice
	{
	public:
		explicit FLogOutputDevice(EBugSplatBreadcrumbLevel InMinimumLevel)
			: MinimumLevel(InMinimumLevel)
		{
		}

		virtual void Serialize(const TCHAR* Message, ELogVerbosity::Type Verbosity, const FName& Category) override
		{
			const ELogVerbosity::Type Masked = ELogVerbosity::Type(Verbosity & ELogVerbosity::VerbosityMask);
			if (!Message || Masked == ELogVerbosity::NoLogging)
			{
				return;
			}

			const EBugSplatBreadcrumbLevel Level = ToLevel(Masked);
			if (Level < MinimumLevel)
			{
				return;
			}

			// The crash's own error and call stack lines would otherwise push out what led up to it.
			if (GIsCriticalError && LinesAfterCriticalError.fetch_add(1) >= 8)
			{
				return;
			}

			AddLogMessage(Category, Level, Message);
		}

		virtual bool CanBeUsedOnAnyThread() const override
		{
			return true;
		}

		virtual bool CanBeUsedOnMultipleThreads() const override
		{
			return true;
		}

#if BUGSPLAT_UE_AT_LEAST(5, 3)
		virtual bool CanBeUsedOnPanicThread() const override
		{
			return true;
		}
#endif

	private:
		const EBugSplatBreadcrumbLevel MinimumLevel;
		std::atomic<int32> LinesAfterCriticalError{ 0 };
	};

#if PLATFORM_IOS || PLATFORM_ANDROID
	static void (*PreviousMemoryWarningHandler)(const FGenericMemoryWarningContext& Context) = nullptr;

	static void OnMemoryWarning(const FGenericMemoryWarningContext& Context)
	{
		Add(TEXT("Memory warning"), TEXT("memory"), EBugSplatBreadcrumbLevel::Warning);
		if (PreviousMemoryWarningHandler)
		{
			PreviousMemoryWarningHandler(Context);
		}
	}
#endif
}

class FBugSplatBreadcrumbsModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		using namespace BugSplatBreadcrumbs;

		if (!ReadEnabledSetting())
		{
			return;
		}
		bStarted = true;

		bNavigation = ReadBool(TEXT("bBreadcrumbsNavigation"), true);
		bLifecycle = ReadBool(TEXT("bBreadcrumbsLifecycle"), true);
		bMemory = ReadBool(TEXT("bBreadcrumbsMemory"), true);
		bPerformance = ReadBool(TEXT("bBreadcrumbsPerformance"), true);
		LongFrameSeconds = ReadInt(TEXT("BreadcrumbsLongFrameMs"), 500, 50, 60000) / 1000.0;
		bNetwork = ReadBool(TEXT("bBreadcrumbsNetwork"), true);
		bEnsures = ReadBool(TEXT("bBreadcrumbsEnsures"), true);
		bConsoleCommands = ReadBool(TEXT("bBreadcrumbsConsoleCommands"), false);

		if (ReadBool(TEXT("bBreadcrumbsLog"), true) && GLog)
		{
			// Never deleted: a logging thread may still be inside it at shutdown.
			LogDevice = new FLogOutputDevice(ReadLevel(TEXT("BreadcrumbsLogLevel"), EBugSplatBreadcrumbLevel::Warning));
			GLog->AddOutputDevice(LogDevice);
		}

		if (bLifecycle)
		{
			Handles.Add({ &FCoreDelegates::ApplicationHasReactivatedDelegate, FCoreDelegates::ApplicationHasReactivatedDelegate.AddStatic(&FBugSplatBreadcrumbsModule::OnActivated) });
			Handles.Add({ &FCoreDelegates::ApplicationWillDeactivateDelegate, FCoreDelegates::ApplicationWillDeactivateDelegate.AddStatic(&FBugSplatBreadcrumbsModule::OnDeactivated) });
			Handles.Add({ &FCoreDelegates::ApplicationWillEnterBackgroundDelegate, FCoreDelegates::ApplicationWillEnterBackgroundDelegate.AddStatic(&FBugSplatBreadcrumbsModule::OnEnteredBackground) });
			Handles.Add({ &FCoreDelegates::ApplicationHasEnteredForegroundDelegate, FCoreDelegates::ApplicationHasEnteredForegroundDelegate.AddStatic(&FBugSplatBreadcrumbsModule::OnEnteredForeground) });
		}

#if PLATFORM_WINDOWS && !(WITH_ADDITIONAL_CRASH_CONTEXTS && BUGSPLAT_UE_AT_LEAST(5, 8))
		// These crash handlers collect the breadcrumb file right after these broadcasts, and its writer can be up to 50 ms behind.
		Handles.Add({ &FCoreDelegates::OnHandleSystemError, FCoreDelegates::OnHandleSystemError.AddStatic(&FBugSplatBreadcrumbs::FlushFile) });
		bFlushOnEnsure = true;
#endif
		bRecordEnsures = bEnsures;

		if (bEnsures || bFlushOnEnsure)
		{
#if BUGSPLAT_UE_AT_LEAST(5, 8)
			EnsureHandle = FCoreDelegates::OnEnsureFailed.AddStatic(&FBugSplatBreadcrumbsModule::OnEnsureFailed);
#else
			EnsureHandle = FCoreDelegates::OnHandleSystemEnsure.AddStatic(&FBugSplatBreadcrumbsModule::OnEnsureFailed);
#endif
		}

		if (bPerformance)
		{
			Handles.Add({ &FCoreDelegates::OnEndFrame, FCoreDelegates::OnEndFrame.AddRaw(this, &FBugSplatBreadcrumbsModule::OnEndFrame) });
		}

		if (bNavigation)
		{
			PreLoadMapHandle = FCoreUObjectDelegates::PreLoadMap.AddStatic(&FBugSplatBreadcrumbsModule::OnPreLoadMap);
			PostLoadMapHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddStatic(&FBugSplatBreadcrumbsModule::OnPostLoadMap);
			LevelAddedHandle = FWorldDelegates::LevelAddedToWorld.AddStatic(&FBugSplatBreadcrumbsModule::OnLevelAdded);
			LevelRemovedHandle = FWorldDelegates::LevelRemovedFromWorld.AddStatic(&FBugSplatBreadcrumbsModule::OnLevelRemoved);
			WorldInitHandle = FWorldDelegates::OnPostWorldInitialization.AddRaw(this, &FBugSplatBreadcrumbsModule::OnPostWorldInitialization);
		}

		PostEngineInitHandle = PostEngineInitDelegate().AddRaw(this, &FBugSplatBreadcrumbsModule::OnPostEngineInit);
	}

	virtual void ShutdownModule() override
	{
		BugSplatBreadcrumbs::StopFile();

		if (!bStarted)
		{
			return;
		}

		if (LogDevice && GLog)
		{
			GLog->RemoveOutputDevice(LogDevice);
		}

		for (const TPair<FSimpleMulticastDelegate*, FDelegateHandle>& Handle : Handles)
		{
			Handle.Key->Remove(Handle.Value);
		}
		Handles.Reset();

#if BUGSPLAT_UE_AT_LEAST(5, 8)
		FCoreDelegates::OnEnsureFailed.Remove(EnsureHandle);
#else
		FCoreDelegates::OnHandleSystemEnsure.Remove(EnsureHandle);
#endif
		FCoreUObjectDelegates::PreLoadMap.Remove(PreLoadMapHandle);
		FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadMapHandle);
		FWorldDelegates::LevelAddedToWorld.Remove(LevelAddedHandle);
		FWorldDelegates::LevelRemovedFromWorld.Remove(LevelRemovedHandle);
		FWorldDelegates::OnPostWorldInitialization.Remove(WorldInitHandle);
		for (const TPair<TWeakObjectPtr<UWorld>, FDelegateHandle>& Entry : GameStateHandles)
		{
			if (UWorld* World = Entry.Key.Get())
			{
				World->GameStateSetEvent.Remove(Entry.Value);
			}
		}
		GameStateHandles.Reset();
		BugSplatBreadcrumbs::PostEngineInitDelegate().Remove(PostEngineInitHandle);

		if (ConsoleTickerHandle.IsValid())
		{
			FTSTicker::GetCoreTicker().RemoveTicker(ConsoleTickerHandle);
		}

		if (ActivationHandle.IsValid() && FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().OnApplicationActivationStateChanged().Remove(ActivationHandle);
		}

		if (GEngine)
		{
			GEngine->OnNetworkFailure().Remove(NetworkFailureHandle);
			GEngine->OnTravelFailure().Remove(TravelFailureHandle);
		}

#if PLATFORM_IOS || PLATFORM_ANDROID
		if (GMemoryWarningHandler == &BugSplatBreadcrumbs::OnMemoryWarning)
		{
			FPlatformMisc::SetMemoryWarningHandler(BugSplatBreadcrumbs::PreviousMemoryWarningHandler);
		}
#endif
	}

private:
	void OnPostEngineInit()
	{
		if (bNetwork && GEngine)
		{
			NetworkFailureHandle = GEngine->OnNetworkFailure().AddStatic(&FBugSplatBreadcrumbsModule::OnNetworkFailure);
			TravelFailureHandle = GEngine->OnTravelFailure().AddStatic(&FBugSplatBreadcrumbsModule::OnTravelFailure);
		}

#if PLATFORM_IOS || PLATFORM_ANDROID
		// The engine installs its handler during engine init, so this runs after it and passes warnings on to it.
		if (bMemory && GMemoryWarningHandler != &BugSplatBreadcrumbs::OnMemoryWarning)
		{
			BugSplatBreadcrumbs::PreviousMemoryWarningHandler = GMemoryWarningHandler;
			FPlatformMisc::SetMemoryWarningHandler(&BugSplatBreadcrumbs::OnMemoryWarning);
		}
#endif

#if PLATFORM_DESKTOP
		// Desktop platforms report focus changes through Slate rather than the application lifecycle delegates.
		if (bLifecycle && FSlateApplication::IsInitialized())
		{
			ActivationHandle = FSlateApplication::Get().OnApplicationActivationStateChanged().AddStatic(&FBugSplatBreadcrumbsModule::OnActivationStateChanged);
		}
#endif

		if (bConsoleCommands)
		{
			IConsoleManager::Get().GetConsoleHistory(TEXT(""), ConsoleHistory);
			ConsoleTickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FBugSplatBreadcrumbsModule::PollConsoleHistory), 0.25f);
		}
	}

	static void OnActivationStateChanged(const bool bActive)
	{
		bActive ? OnActivated() : OnDeactivated();
	}

	static void OnActivated()
	{
		BugSplatBreadcrumbs::Add(TEXT("Activated"), TEXT("lifecycle"), EBugSplatBreadcrumbLevel::Info);
	}

	static void OnDeactivated()
	{
		BugSplatBreadcrumbs::Add(TEXT("Deactivated"), TEXT("lifecycle"), EBugSplatBreadcrumbLevel::Info);
	}

	static void OnEnteredBackground()
	{
		BugSplatBreadcrumbs::Add(TEXT("Entered background"), TEXT("lifecycle"), EBugSplatBreadcrumbLevel::Info);
	}

	static void OnEnteredForeground()
	{
		BugSplatBreadcrumbs::Add(TEXT("Entered foreground"), TEXT("lifecycle"), EBugSplatBreadcrumbLevel::Info);
	}

#if BUGSPLAT_UE_AT_LEAST(5, 8)
	static void OnEnsureFailed(const ANSICHAR* Expression, const ANSICHAR* File, int32 Line, const TCHAR* Message, const TCHAR* CombinedMessage)
	{
		TMap<FString, FString> Data;
		Data.Add(TEXT("file"), FPaths::GetCleanFilename(FString(File)));
		Data.Add(TEXT("line"), FString::FromInt(Line));
		if (Message && *Message)
		{
			Data.Add(TEXT("message"), Message);
		}
		if (bRecordEnsures)
		{
			BugSplatBreadcrumbs::Add(*FString::Printf(TEXT("Ensure failed: %s"), *FString(Expression)), TEXT("error"), EBugSplatBreadcrumbLevel::Error, &Data);
		}
		if (bFlushOnEnsure)
		{
			FBugSplatBreadcrumbs::FlushFile();
		}
	}
#else
	static void OnEnsureFailed()
	{
		if (bRecordEnsures)
		{
			BugSplatBreadcrumbs::Add(TEXT("Ensure failed"), TEXT("error"), EBugSplatBreadcrumbLevel::Error);
		}
		if (bFlushOnEnsure)
		{
			FBugSplatBreadcrumbs::FlushFile();
		}
	}
#endif

	void OnEndFrame()
	{
		const double Now = FPlatformTime::Seconds();
		const double FrameSeconds = Now - LastEndFrameSeconds;
		if (LastEndFrameSeconds > 0.0 && FrameSeconds >= LongFrameSeconds && Now - LastLongFrameSeconds >= 10.0)
		{
			LastLongFrameSeconds = Now;
			TMap<FString, FString> Data;
			Data.Add(TEXT("ms"), FString::FromInt(FMath::RoundToInt(FrameSeconds * 1000.0)));
			BugSplatBreadcrumbs::Add(TEXT("Long frame"), TEXT("performance"), EBugSplatBreadcrumbLevel::Warning, &Data);
		}
		LastEndFrameSeconds = Now;
	}

	static void AddWithName(const TCHAR* Message, const TCHAR* Key, const FString& Value)
	{
		TMap<FString, FString> Data;
		Data.Add(Key, Value);
		BugSplatBreadcrumbs::Add(Message, TEXT("navigation"), EBugSplatBreadcrumbLevel::Info, &Data);
	}

	static void OnPreLoadMap(const FString& MapName)
	{
		AddWithName(TEXT("Map load started"), TEXT("map"), MapName);
	}

	static void OnPostLoadMap(UWorld* World)
	{
		AddWithName(TEXT("Map loaded"), TEXT("map"), World ? World->GetPackage()->GetName() : FString());
	}

	static void OnLevelAdded(ULevel* Level, UWorld* World)
	{
		if (Level && World && World->IsGameWorld())
		{
			AddWithName(TEXT("Streaming level added"), TEXT("level"), Level->GetPackage()->GetName());
		}
	}

	static void OnLevelRemoved(ULevel* Level, UWorld* World)
	{
		if (Level && World && World->IsGameWorld())
		{
			AddWithName(TEXT("Streaming level removed"), TEXT("level"), Level->GetPackage()->GetName());
		}
	}

	void OnPostWorldInitialization(UWorld* World, const UWorld::InitializationValues Values)
	{
		if (World && World->IsGameWorld())
		{
			GameStateHandles.RemoveAll([](const TPair<TWeakObjectPtr<UWorld>, FDelegateHandle>& Entry) { return !Entry.Key.IsValid(); });
			GameStateHandles.Emplace(World, World->GameStateSetEvent.AddStatic(&FBugSplatBreadcrumbsModule::OnGameStateSet));
		}
	}

	static void OnGameStateSet(AGameStateBase* GameState)
	{
		if (!GameState)
		{
			return;
		}

		static FName LastGameStateClass;
		const FName ClassName = GameState->GetClass()->GetFName();
		if (ClassName != LastGameStateClass)
		{
			LastGameStateClass = ClassName;
			AddWithName(TEXT("Game state class changed"), TEXT("class"), ClassName.ToString());
		}
	}

	static void OnNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& Error)
	{
		TMap<FString, FString> Data;
		Data.Add(TEXT("type"), ENetworkFailure::ToString(FailureType));
		Data.Add(TEXT("error"), Error);
		BugSplatBreadcrumbs::Add(TEXT("Network failure"), TEXT("network"), EBugSplatBreadcrumbLevel::Error, &Data);
	}

	static void OnTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& Error)
	{
		TMap<FString, FString> Data;
		Data.Add(TEXT("type"), ETravelFailure::ToString(FailureType));
		Data.Add(TEXT("error"), Error);
		BugSplatBreadcrumbs::Add(TEXT("Travel failure"), TEXT("network"), EBugSplatBreadcrumbLevel::Error, &Data);
	}

	bool PollConsoleHistory(float DeltaTime)
	{
		// The engine has no event for executed console commands, so new entries in the console's history are used instead.
		TArray<FString> History;
		IConsoleManager::Get().GetConsoleHistory(TEXT(""), History);

		const FString Previous = ConsoleHistory.Num() > 0 ? ConsoleHistory.Last() : FString();
		if (History.Num() > 0 && (History.Num() != ConsoleHistory.Num() || History.Last() != Previous))
		{
			int32 First = History.Num();
			while (First > 0 && History.Num() - First < 16 && (ConsoleHistory.Num() == 0 || History[First - 1] != Previous))
			{
				--First;
			}
			for (int32 Index = First; Index < History.Num(); ++Index)
			{
				BugSplatBreadcrumbs::Add(*History[Index], TEXT("console"), EBugSplatBreadcrumbLevel::Info);
			}
		}

		ConsoleHistory = MoveTemp(History);
		return true;
	}

	bool bStarted = false;
	bool bNavigation = false;
	bool bLifecycle = false;
	bool bMemory = false;
	bool bPerformance = false;
	bool bNetwork = false;
	bool bEnsures = false;
	bool bConsoleCommands = false;
	double LongFrameSeconds = 0.5;
	double LastEndFrameSeconds = 0.0;
	double LastLongFrameSeconds = -1.0e9;
	TArray<FString> ConsoleHistory;

	FOutputDevice* LogDevice = nullptr;
	TArray<TPair<FSimpleMulticastDelegate*, FDelegateHandle>> Handles;
	FDelegateHandle EnsureHandle;
	static inline bool bRecordEnsures = false;
	static inline bool bFlushOnEnsure = false;
	FDelegateHandle PreLoadMapHandle;
	FDelegateHandle PostLoadMapHandle;
	FDelegateHandle LevelAddedHandle;
	FDelegateHandle LevelRemovedHandle;
	FDelegateHandle WorldInitHandle;
	TArray<TPair<TWeakObjectPtr<UWorld>, FDelegateHandle>> GameStateHandles;
	FDelegateHandle PostEngineInitHandle;
	FDelegateHandle NetworkFailureHandle;
	FDelegateHandle TravelFailureHandle;
	FDelegateHandle ActivationHandle;
	FTSTicker::FDelegateHandle ConsoleTickerHandle;
};

IMPLEMENT_MODULE(FBugSplatBreadcrumbsModule, BugSplatBreadcrumbs)
