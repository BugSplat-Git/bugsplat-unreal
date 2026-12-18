// Copyright BugSplat. All Rights Reserved.

#include "BugSplatRuntime.h"
#include "BugSplatEditorSettings.h"
#include "BugSplatReplayModule.h"
#include "BugSplatBreadcrumbs.h"
#include "BugSplatEndpointUrl.h"

#include "Developer/Settings/Public/ISettingsModule.h"
#include "UObject/CoreRedirects.h"
#include "UObject/Package.h"
#include "UObject/UObjectGlobals.h"
#include "CoreMinimal.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/Paths.h"
#include "Misc/ConfigCacheIni.h"
#include "Runtime/Core/Public/GenericPlatform/GenericPlatformCrashContext.h"
#include "Runtime/Launch/Resources/Version.h"
#include "HAL/PlatformTime.h"
#include "HAL/PlatformProperties.h"
#include "Misc/App.h"
#include "Misc/EngineVersion.h"
#include "Misc/Guid.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/CoreDelegates.h"

#if PLATFORM_IOS || PLATFORM_ANDROID
#include "BugSplatSessionFiles.h"
#endif

#if PLATFORM_IOS
#import <Foundation/Foundation.h>
#import <BugSplat/BugSplat.h>
#include "HAL/PlatformOutputDevices.h"
#endif

#if PLATFORM_ANDROID
#include "Android/AndroidJNI.h"
#include "Android/AndroidApplication.h"
#include "Android/AndroidJava.h"
#include "Android/AndroidJavaEnv.h"
#include "Android/AndroidPlatformOutputDevices.h"
#endif

#define LOCTEXT_NAMESPACE "FBugSplatRuntimeModule"

DECLARE_LOG_CATEGORY_EXTERN(LogBugsplat, Verbose, All);

DEFINE_LOG_CATEGORY(LogBugsplat);

static FSimpleMulticastDelegate& BugSplatOnPostEngineInit()
{
#if ENGINE_MAJOR_VERSION > 5 || (ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 8)
	return FCoreDelegates::GetOnPostEngineInit();
#else
	return FCoreDelegates::OnPostEngineInit;
#endif
}

// Common function to gather crash attributes
TMap<FString, FString> FBugSplatRuntimeModule::GetCrashAttributes() const
{
	TMap<FString, FString> Attributes;

#if ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 3
	// Add engine information
	Attributes.Add(TEXT("EngineVersion"), FEngineVersion::Current().ToString());
	Attributes.Add(TEXT("EngineBranch"), FEngineVersion::Current().GetBranch());
	Attributes.Add(TEXT("EngineCompatibleVersion"), FEngineVersion::CompatibleWith().ToString());
	// Add whether this is a UE release build
	Attributes.Add(TEXT("IsUERelease"), FApp::IsEngineInstalled() ? TEXT("True") : TEXT("False"));

	// Add platform information
	Attributes.Add(TEXT("PlatformName"), FPlatformProperties::PlatformName());
	Attributes.Add(TEXT("PlatformNameIni"), FPlatformProperties::IniPlatformName());

	// Add build configuration
	FString BuildConfiguration;
#if UE_BUILD_DEBUG
	BuildConfiguration = TEXT("Debug");
#elif UE_BUILD_DEVELOPMENT
	BuildConfiguration = TEXT("Development");
#elif UE_BUILD_TEST
	BuildConfiguration = TEXT("Test");
#elif UE_BUILD_SHIPPING
	BuildConfiguration = TEXT("Shipping");
#endif
	Attributes.Add(TEXT("BuildConfiguration"), BuildConfiguration);

	// Add command line
	Attributes.Add(TEXT("CommandLine"), FCommandLine::Get());

	// Add project name
	Attributes.Add(TEXT("ProjectName"), FApp::GetProjectName());
	Attributes.Add(TEXT("GameName"), FString(FApp::GetProjectName()));
	Attributes.Add(TEXT("GameSessionID"), FApp::GetSessionId().ToString());

	// Add executable name and path
	Attributes.Add(TEXT("ExecutableName"), FPlatformProcess::ExecutableName());
#if PLATFORM_IOS
	Attributes.Add(TEXT("ExecutablePath"), FPlatformProcess::ExecutablePath());
#endif

	// Add base and root directories
	Attributes.Add(TEXT("BaseDir"), FPlatformProcess::BaseDir());
	Attributes.Add(TEXT("RootDir"), FPaths::RootDir());
	Attributes.Add(TEXT("EngineDir"), FPaths::EngineDir());
	Attributes.Add(TEXT("ProjectDir"), FPaths::ProjectDir());

	// Add CPU info
	Attributes.Add(TEXT("CPUBrand"), FPlatformMisc::GetCPUBrand());
	Attributes.Add(TEXT("CPUChipset"), FPlatformMisc::GetCPUChipset());
	Attributes.Add(TEXT("CPUVendor"), FPlatformMisc::GetCPUVendor());
	Attributes.Add(TEXT("CPUCores"), FString::FromInt(FPlatformMisc::NumberOfCores()));
	Attributes.Add(TEXT("CPUCoresWithHyperthread"), FString::FromInt(FPlatformMisc::NumberOfCoresIncludingHyperthreads()));

	// Add OS info
	Attributes.Add(TEXT("OSVersion"), FPlatformMisc::GetOSVersion());
	Attributes.Add(TEXT("ComputerName"), FPlatformProcess::ComputerName());
	Attributes.Add(TEXT("UserName"), FPlatformProcess::UserName());
	Attributes.Add(TEXT("DefaultLocale"), FPlatformMisc::GetDefaultLocale());

	// Add memory info
	Attributes.Add(TEXT("TotalPhysicalGB"), FString::Printf(TEXT("%.2f"), (float)FPlatformMemory::GetPhysicalGBRam()));
	Attributes.Add(TEXT("AvailablePhysicalMB"), FString::FromInt(FPlatformMemory::GetStats().AvailablePhysical / (1024 * 1024)));
	Attributes.Add(TEXT("TotalVirtualGB"), FString::Printf(TEXT("%.2f"), FPlatformMemory::GetStats().TotalVirtual / (1024.0f * 1024.0f * 1024.0f)));

	// Add more detailed memory stats
	const FPlatformMemoryStats MemoryStats = FPlatformMemory::GetStats();
	Attributes.Add(TEXT("TotalPhysical"), FString::FromInt(MemoryStats.TotalPhysical));
	Attributes.Add(TEXT("TotalVirtual"), FString::FromInt(MemoryStats.TotalVirtual));
	Attributes.Add(TEXT("PageSize"), FString::FromInt(MemoryStats.PageSize));
	Attributes.Add(TEXT("AvailablePhysical"), FString::FromInt(MemoryStats.AvailablePhysical));
	Attributes.Add(TEXT("AvailableVirtual"), FString::FromInt(MemoryStats.AvailableVirtual));
	Attributes.Add(TEXT("UsedPhysical"), FString::FromInt(MemoryStats.UsedPhysical));
	Attributes.Add(TEXT("PeakUsedPhysical"), FString::FromInt(MemoryStats.PeakUsedPhysical));
	Attributes.Add(TEXT("UsedVirtual"), FString::FromInt(MemoryStats.UsedVirtual));
	Attributes.Add(TEXT("PeakUsedVirtual"), FString::FromInt(MemoryStats.PeakUsedVirtual));

	// Add GPU info
	Attributes.Add(TEXT("GPUBrand"), FPlatformMisc::GetPrimaryGPUBrand());

	// Add runtime info
	Attributes.Add(TEXT("IsUnattended"), FApp::IsUnattended() ? TEXT("True") : TEXT("False"));
	Attributes.Add(TEXT("IsInstalled"), FApp::IsInstalled() ? TEXT("True") : TEXT("False"));
	Attributes.Add(TEXT("ProcessId"), FString::FromInt(FPlatformProcess::GetCurrentProcessId()));
	Attributes.Add(TEXT("SecondsSinceStart"), FString::FromInt(FPlatformTime::Seconds() - GStartTime));

	// Add build information
	Attributes.Add(TEXT("IsWithDebugInfo"), FApp::GetIsWithDebugInfo() ? TEXT("True") : TEXT("False"));

	// Add engine mode
	FString EngineMode;
#if WITH_EDITOR
	EngineMode = TEXT("Editor");
#else
	EngineMode = TEXT("Game");
#endif
	Attributes.Add(TEXT("EngineMode"), EngineMode);

	// Add engine mode extended
	FString EngineModeEx;
#if UE_BUILD_DEVELOPMENT
	if (FApp::IsGame())
	{
		EngineModeEx = TEXT("Development Game");
	}
	else
	{
		EngineModeEx = TEXT("Development Editor");
	}
#elif UE_BUILD_SHIPPING
	EngineModeEx = TEXT("Shipping Game");
#elif UE_BUILD_TEST
	EngineModeEx = TEXT("Test Game");
#elif UE_BUILD_DEBUG
	if (FApp::IsGame())
	{
		EngineModeEx = TEXT("Debug Game");
	}
	else
	{
		EngineModeEx = TEXT("Debug Editor");
	}
#endif
	Attributes.Add(TEXT("EngineModeEx"), EngineModeEx);

	// Add crash GUID
	Attributes.Add(TEXT("CrashGUID"), FGuid::NewGuid().ToString());

	// Add execution GUID if available
	Attributes.Add(TEXT("ExecutionGUID"), FGenericCrashContext::ExecutionGuid.ToString());

	// Add any engine data from GenericPlatformCrashContext
	const TMap<FString, FString>& EngineData = FGenericCrashContext::GetEngineData();
	for (const TPair<FString, FString>& Pair : EngineData)
	{
		Attributes.Add(FString::Printf(TEXT("EngineData_%s"), *Pair.Key), Pair.Value);
	}

	// Add any game data from GenericPlatformCrashContext
	const TMap<FString, FString>& GameData = FGenericCrashContext::GetGameData();
	for (const TPair<FString, FString>& Pair : GameData)
	{
		Attributes.Add(FString::Printf(TEXT("GameData_%s"), *Pair.Key), Pair.Value);
	}

	// Add platform-specific memory constants
	const FPlatformMemoryConstants& MemConstants = FPlatformMemory::GetConstants();
	Attributes.Add(TEXT("MemoryConstants_TotalPhysical"), FString::FromInt(MemConstants.TotalPhysical));
	Attributes.Add(TEXT("MemoryConstants_TotalVirtual"), FString::FromInt(MemConstants.TotalVirtual));
	Attributes.Add(TEXT("MemoryConstants_PageSize"), FString::FromInt(MemConstants.PageSize));
	Attributes.Add(TEXT("MemoryConstants_TotalPhysicalGB"), FString::Printf(TEXT("%.2f"), (float)MemConstants.TotalPhysicalGB));

	// Add misc platform info
	Attributes.Add(TEXT("Is64bitOperatingSystem"), FPlatformMisc::Is64bitOperatingSystem() ? TEXT("True") : TEXT("False"));

	// Add build version
	Attributes.Add(TEXT("BuildVersion"), FApp::GetBuildVersion());

#if PLATFORM_IOS
	// Add log file path - use a more direct approach instead of PlatformOutputDevices
	FString LogFilePath = FPaths::ProjectLogDir() / FApp::GetProjectName() + TEXT(".log");
	LogFilePath = FPaths::ConvertRelativePathToFull(LogFilePath);
	Attributes.Add(TEXT("LogFilePath"), LogFilePath);
#endif
#else
	UE_LOG(LogBugsplat, Warning, TEXT("Crash attributes are only supported in Unreal Engine 5.2 or greater. Current engine version: %d.%d"), ENGINE_MAJOR_VERSION, ENGINE_MINOR_VERSION);
#endif

	return Attributes;
}

#if PLATFORM_IOS
@interface BugSplatUnrealDelegate : NSObject <BugSplatDelegate>
@property(nonatomic, strong) NSString* logFilePath;
@property(nonatomic, strong) NSString* sessionsRoot;
@property(nonatomic, assign) BOOL attachBreadcrumbs;
@property(nonatomic, assign) BOOL attachReplay;
@end

static void BugSplatAddAttachment(NSMutableArray<BugSplatAttachment*>* Attachments, const TArray<uint8>& Bytes, NSString* Filename, NSString* ContentType)
{
	NSData* Data = [NSData dataWithBytes:Bytes.GetData() length:Bytes.Num()];
	BugSplatAttachment* Attachment = [[BugSplatAttachment alloc] initWithFilename:Filename attachmentData:Data contentType:ContentType];
	[Attachments addObject:Attachment];
#if !__has_feature(objc_arc)
	[Attachment release];
#endif
}

@implementation BugSplatUnrealDelegate

- (void)bugSplatWillSendCrashReport:(BugSplat*)bugSplat {
	NSLog(@"BugSplat: Will send crash report");
}

- (void)bugSplatDidFinishSendingCrashReport : (BugSplat*)bugSplat {
	NSLog(@"BugSplat: Did finish sending crash report");
}

- (void)bugSplat : (BugSplat*)bugSplat didFailWithError : (NSError*)error {
	NSLog(@"BugSplat: Did fail with error: %@", [error localizedDescription]);
}

// Implement other delegate methods as needed
- (void)bugSplatWillSendCrashReportsAlways : (BugSplat*)bugSplat {
	NSLog(@"BugSplat: Will send crash reports always");
}

- (void)bugSplatWillCancelSendingCrashReport : (BugSplat*)bugSplat {
	NSLog(@"BugSplat: Will cancel sending crash report");
}

- (void)bugSplatWillShowSubmitCrashReportAlert : (BugSplat*)bugSplat {
	NSLog(@"BugSplat: Will show submit crash report alert");
}

// The framework asks once per report, while -start handles what earlier runs left, and keeps its own copy of
// the answer. sessionID is the id of the run the report is about, or nil for a report an older framework recorded.
// Each file comes from that run or is left out.
- (NSArray<BugSplatAttachment*>*)attachmentsForBugSplat : (BugSplat*)bugSplat sessionID : (NSUUID*)sessionID {
	NSMutableArray<BugSplatAttachment*>* attachments = [NSMutableArray array];
	if (!sessionID) {
		return attachments;
	}

	const FString SessionId([sessionID UUIDString]);
	const FString SessionsRoot(self.sessionsRoot);
	TArray<uint8> Bytes;
	if (BugSplatSessionFiles::LoadLog(FString(self.logFilePath), SessionId, Bytes)) {
		BugSplatAddAttachment(attachments, Bytes, @"UnrealEngine.log", @"text/plain");
	}
	if (self.attachBreadcrumbs && BugSplatSessionFiles::Load(SessionsRoot, SessionId, FBugSplatBreadcrumbs::GetFileName(), Bytes)) {
		BugSplatAddAttachment(attachments, Bytes, FString(FBugSplatBreadcrumbs::GetFileName()).GetNSString(), @"application/octet-stream");
	}
	if (self.attachReplay && BugSplatSessionFiles::Load(SessionsRoot, SessionId, FBugSplatReplayModule::GetReplayFileName(), Bytes)) {
		BugSplatAddAttachment(attachments, Bytes, FString(FBugSplatReplayModule::GetReplayFileName()).GetNSString(), @"application/octet-stream");
	}
	NSLog(@"BugSplat: Attaching %lu file(s) from the run the report is about", (unsigned long)attachments.count);
	return attachments;
}

@end
#endif

void FBugSplatRuntimeModule::StartupModule()
{
	// This code will execute after your module is loaded into memory; the exact timing is specified in the .uplugin file per-module

	// Keeps existing Blueprint links and values on the Post Feedback node's renamed pin
	TArray<FCoreRedirect> Redirects;
	Redirects.Emplace(ECoreRedirectFlags::Type_Property, TEXT("BugSplatFeedback.PostFeedback.Title"), TEXT("Group"));
	FCoreRedirects::AddRedirectList(Redirects, TEXT("BugSplatRuntime"));

	BugSplatEditorSettings = NewObject<UBugSplatEditorSettings>(GetTransientPackage(), "BugSplatEditorSettings", RF_Standalone);
	BugSplatEditorSettings->AddToRoot();

	if (ISettingsModule* SettingsModule = FModuleManager::GetModulePtr<ISettingsModule>("Settings"))
	{
		SettingsModule->RegisterSettings("Project", "Plugins", "BugSplat",
			LOCTEXT("RuntimeSettingsName", "BugSplat"),
			LOCTEXT("RuntimeSettingsDescription", "Configure BugSplat"),
			BugSplatEditorSettings);
	}

#if !PLATFORM_IOS && !PLATFORM_ANDROID
	PostEngineInitHandle = BugSplatOnPostEngineInit().AddRaw(this, &FBugSplatRuntimeModule::AddAttachmentsToCrashContext);
#endif

	ApplyCrashReportClientUrlOverride();

#if PLATFORM_IOS
	if (BugSplatEditorSettings->bEnableCrashReportingIos)
	{
		SetupCrashReportingIos();
	}
	else
	{
		// Nothing reads what earlier runs recorded while crash reporting is off.
		BugSplatSessionFiles::RemoveOthers(BugSplatSessionFiles::GetRoot(), FString());
	}
#endif

#if PLATFORM_ANDROID
	if (!BugSplatEditorSettings->bEnableCrashReportingAndroid)
	{
		BugSplatSessionFiles::RemoveOthers(BugSplatSessionFiles::GetRoot(), FString());
		return;
	}

	SetupCrashReportingAndroid();
#endif
}

void FBugSplatRuntimeModule::ShutdownModule()
{
	BugSplatOnPostEngineInit().Remove(PostEngineInitHandle);
#if WITH_ADDITIONAL_CRASH_CONTEXTS && (ENGINE_MAJOR_VERSION > 5 || (ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 8))
	FGenericCrashContext::OnAdditionalCrashContextDelegate().Remove(CrashContextHandle);
#endif

	if (ISettingsModule* SettingsModule = FModuleManager::GetModulePtr<ISettingsModule>("Settings"))
	{
		SettingsModule->UnregisterSettings("Project", "Plugins", "BugSplat");
	}

	if (!GExitPurge)
	{
		// If we're in exit purge, this object has already been destroyed
		BugSplatEditorSettings->RemoveFromRoot();
	}
	else
	{
		BugSplatEditorSettings = nullptr;
	}
}

void FBugSplatRuntimeModule::ApplyCrashReportClientUrlOverride()
{
#if PLATFORM_WINDOWS || PLATFORM_MAC || PLATFORM_LINUX
	// Desktop crashes are uploaded by CrashReportClient, a separate process that takes its
	// DataRouterUrl from its own ini. The engine also writes this session's [CrashReportClient]
	// config to GetCrashConfigFilePath(), copies that file into every crash report folder, and
	// CrashReportClient applies it on top of its own ini (FCrashReportCoreConfig::SetProjectConfigOverrides).
	// Writing DataRouterUrl there redirects this process's crashes at crash time, with no
	// change to the packaged CrashReportClient ini.
	const FString Scheme = FPlatformMisc::GetEnvironmentVariable(FBugSplatEndpointUrl::SchemeVariableName);
	const FString Port = FPlatformMisc::GetEnvironmentVariable(FBugSplatEndpointUrl::PortVariableName);
	if (Scheme.IsEmpty() && Port.IsEmpty())
	{
		return;
	}

#if ENGINE_MAJOR_VERSION < 5 || (ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION < 4)
	// Before 5.4, CrashReportClient reads DataRouterUrl only from its own engine ini, not from the
	// per-session crash config, so writing it there would log success and change nothing.
	UE_LOG(LogBugsplat, Warning, TEXT("Ignoring %s and %s: they need Unreal Engine 5.4 or later. Current engine version: %d.%d"), FBugSplatEndpointUrl::SchemeVariableName, FBugSplatEndpointUrl::PortVariableName, ENGINE_MAJOR_VERSION, ENGINE_MINOR_VERSION);
#else
	const bool bValidScheme = FBugSplatEndpointUrl::IsValidScheme(Scheme);
	if (!bValidScheme && !Scheme.IsEmpty())
	{
		UE_LOG(LogBugsplat, Warning, TEXT("Ignoring %s=%s: it must be http or https"), FBugSplatEndpointUrl::SchemeVariableName, *Scheme);
	}

	const bool bValidPort = FBugSplatEndpointUrl::IsValidPort(Port);
	if (!bValidPort && !Port.IsEmpty())
	{
		UE_LOG(LogBugsplat, Warning, TEXT("Ignoring %s=%s: it must be a port from 1 to 65535"), FBugSplatEndpointUrl::PortVariableName, *Port);
	}

	if (!bValidScheme && !bValidPort)
	{
		return;
	}

	if (!BugSplatEditorSettings->HasValidCrashReporterSettings())
	{
		UE_LOG(LogBugsplat, Warning, TEXT("Ignoring %s and %s: BugSplat Database, Application and Version are not configured"), FBugSplatEndpointUrl::SchemeVariableName, FBugSplatEndpointUrl::PortVariableName);
		return;
	}

	const FString DataRouterUrl = FBugSplatEndpointUrl::Create(
		BugSplatEditorSettings->BugSplatDatabase,
		BugSplatEditorSettings->BugSplatApp,
		BugSplatEditorSettings->BugSplatVersion,
		Scheme,
		Port);

	// Keep anything the engine already wrote there (the game's own [CrashReportClient] section).
	const FString CrashConfigFilePath = FGenericCrashContext::GetCrashConfigFilePath();
	FConfigFile CrashConfigFile;
	if (FPaths::FileExists(CrashConfigFilePath))
	{
		CrashConfigFile.Read(CrashConfigFilePath);
	}
	CrashConfigFile.SetString(TEXT("CrashReportClient"), TEXT("DataRouterUrl"), *DataRouterUrl);

	if (CrashConfigFile.Write(CrashConfigFilePath))
	{
		UE_LOG(LogBugsplat, Log, TEXT("%s or %s is set: crash reports will be posted to %s"), FBugSplatEndpointUrl::SchemeVariableName, FBugSplatEndpointUrl::PortVariableName, *DataRouterUrl);
	}
	else
	{
		UE_LOG(LogBugsplat, Warning, TEXT("Could not write %s; %s and %s are not applied"), *CrashConfigFilePath, FBugSplatEndpointUrl::SchemeVariableName, FBugSplatEndpointUrl::PortVariableName);
	}
#endif // ENGINE_MAJOR_VERSION < 5 || (ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION < 4)
#endif
}

FBugSplatRuntimeModule& FBugSplatRuntimeModule::Get()
{
	return FModuleManager::LoadModuleChecked<FBugSplatRuntimeModule>("BugSplatRuntime");
}

UBugSplatEditorSettings* FBugSplatRuntimeModule::GetSettings() const
{
	return BugSplatEditorSettings;
}

#if WITH_ADDITIONAL_CRASH_CONTEXTS && (ENGINE_MAJOR_VERSION > 5 || (ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 8))
static bool ShouldAttachToEnsure(bool bEnabled, double& LastAttachedSeconds)
{
	const double Now = FPlatformTime::Seconds();
	if (!bEnabled || Now - LastAttachedSeconds < 30.0)
	{
		return false;
	}
	LastAttachedSeconds = Now;
	return true;
}

// One folder per process, so two instances crashing at once never move each other's copy.
static FString CrashCopyPath(const FString& Directory, const TCHAR* FileName)
{
	return FPaths::Combine(Directory, TEXT("Report"), FString::FromInt(FPlatformProcess::GetCurrentProcessId()), FileName);
}

static void MoveIntoCrashReport(FCrashContextExtendedWriter& Writer, const FString& Path, const void* Buffer, int64 Size)
{
	if (!Buffer || Path.IsEmpty())
	{
		return;
	}

	IPlatformFile& PlatformFile = IPlatformFile::GetPlatformPhysical();
	const FString Directory = FPaths::GetPath(Path);
	if (!PlatformFile.CreateDirectoryTree(*Directory))
	{
		return;
	}
	{
		TUniquePtr<IFileHandle> File(PlatformFile.OpenWrite(*Path));
		if (!File || !File->Write(static_cast<const uint8*>(Buffer), Size))
		{
			return;
		}
	}
	Writer.MoveFile(*Path);
	PlatformFile.DeleteDirectory(*Directory);
}
#endif

// The same condition as the file-backed branch in AddAttachmentsToCrashContext
#if !(WITH_ADDITIONAL_CRASH_CONTEXTS && (ENGINE_MAJOR_VERSION > 5 || (ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 8))) && PLATFORM_WINDOWS && ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 6
// Removes the Root/Process/<process id> folders of processes that have exited.
static void RemoveExitedProcessFolders(const FString& Root)
{
	IFileManager& FileManager = IFileManager::Get();
	const FString ProcessRoot = FPaths::Combine(Root, TEXT("Process"));
	TArray<FString> ProcessFolders;
	FileManager.FindFiles(ProcessFolders, *FPaths::Combine(ProcessRoot, TEXT("*")), false, true);
	for (const FString& Folder : ProcessFolders)
	{
		if (!Folder.IsNumeric() || !FPlatformProcess::IsApplicationRunning(uint32(FCString::Atoi64(*Folder))))
		{
			FileManager.DeleteDirectory(*FPaths::Combine(ProcessRoot, Folder), false, true);
		}
	}
}

static FString ProcessFolder(const FString& Root)
{
	RemoveExitedProcessFolders(Root);
	return FPaths::Combine(Root, TEXT("Process"), FString::FromInt(FPlatformProcess::GetCurrentProcessId()));
}
#endif

void FBugSplatRuntimeModule::AddAttachmentsToCrashContext()
{
	FBugSplatReplayModule& ReplayModule = FBugSplatReplayModule::Get();
	const bool bReplay = ReplayModule.IsEnabled();
	const bool bBreadcrumbs = FBugSplatBreadcrumbs::IsEnabled();

#if !(WITH_ADDITIONAL_CRASH_CONTEXTS && (ENGINE_MAJOR_VERSION > 5 || (ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 8))) && PLATFORM_WINDOWS && ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 6
	// A feature that is off may have been on in an earlier run, and nothing else removes what that run left.
	if (!bReplay)
	{
		// The replay module has no directory while it is off.
		RemoveExitedProcessFolders(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("BugSplat"), TEXT("Replay")));
	}
	if (!bBreadcrumbs)
	{
		RemoveExitedProcessFolders(FBugSplatBreadcrumbs::GetDirectory());
	}
#endif

	if (!bReplay && !bBreadcrumbs)
	{
		return;
	}

#if WITH_ADDITIONAL_CRASH_CONTEXTS && (ENGINE_MAJOR_VERSION > 5 || (ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 8))
	// The writer's buffer API appends its own extension, so each buffer is written out at crash time and moved in under its own name.
	if (bReplay)
	{
		ReplayCrashPath = CrashCopyPath(ReplayModule.GetDirectory(), FBugSplatReplayModule::GetReplayFileName());
	}
	if (bBreadcrumbs)
	{
		BreadcrumbsCrashPath = CrashCopyPath(FBugSplatBreadcrumbs::GetDirectory(), FBugSplatBreadcrumbs::GetFileName());
	}
	bReplayOnEnsures = BugSplatEditorSettings->bReplayOnEnsures;
	bBreadcrumbsOnEnsures = BugSplatEditorSettings->bBreadcrumbsOnEnsures;
	CrashContextHandle = FGenericCrashContext::OnAdditionalCrashContextDelegate().AddLambda([this](FCrashContextExtendedWriter& Writer)
	{
		// The context type isn't passed to this delegate; FDebug::IsEnsuring() is true only inside FDebug::EnsureFailed, which reports ensures synchronously.
		const bool bEnsure = FDebug::IsEnsuring() && !GIsCriticalError;

		if (FBugSplatBreadcrumbs::HasEntries() && (!bEnsure || ShouldAttachToEnsure(bBreadcrumbsOnEnsures, LastEnsureBreadcrumbsSeconds)))
		{
			MoveIntoCrashReport(Writer, BreadcrumbsCrashPath, FBugSplatBreadcrumbs::GetBuffer(), FBugSplatBreadcrumbs::GetBufferSize());
		}

		if (ReplayCrashPath.IsEmpty() || (bEnsure && !ShouldAttachToEnsure(bReplayOnEnsures, LastEnsureReplaySeconds)))
		{
			return;
		}

		FBugSplatReplayModule& Replay = FBugSplatReplayModule::Get();
		if (!bEnsure && GIsCriticalError)
		{
			// Continuable reports such as stalls also reach this delegate, so only fatal errors stop the recorder; the recorder stops itself on system errors.
			Replay.StopForCrash();
		}
		MoveIntoCrashReport(Writer, ReplayCrashPath, Replay.GetReplayBuffer(), Replay.GetReplayBufferSize());
	});
#elif PLATFORM_WINDOWS && ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 6
	// One folder per process, so simultaneous instances never write or move each other's files.
	if (bReplay && ReplayModule.SetDirectory(ProcessFolder(ReplayModule.GetDirectory())))
	{
		const FString Path = ReplayModule.EnableReplayFile();
		if (!Path.IsEmpty())
		{
			FGenericCrashContext::AddFile(Path);
		}
	}
	if (bBreadcrumbs && FBugSplatBreadcrumbs::SetDirectory(ProcessFolder(FBugSplatBreadcrumbs::GetDirectory())))
	{
		const FString Path = FBugSplatBreadcrumbs::EnableFile();
		if (!Path.IsEmpty())
		{
			FGenericCrashContext::AddFile(Path);
		}
	}
#else
	UE_LOG(LogBugsplat, Warning, TEXT("Replay and breadcrumbs are recorded but this engine version can't add them to crash reports on this platform"));
#endif
}

#if PLATFORM_ANDROID
// Starts this run's files and returns the paths to register with the SDK.
static TArray<FString> PrepareAndroidAttachments()
{
	// From Android 12 on, the SDK reports a crash at the next launch and reads its attachments then.
	const bool bSentAtNextLaunch = FAndroidMisc::GetAndroidBuildVersion() >= 31;
	// The SDK doesn't say when a report has been sent, and retries a failed one at each launch.
	const int32 MaxEarlierRuns = bSentAtNextLaunch ? 5 : 0;

	const FString Root = BugSplatSessionFiles::GetRoot();
	const FString SessionId = BugSplatSessionFiles::NewSessionId();
	const FString Live = BugSplatSessionFiles::GetLiveFolder(Root, SessionId);
	const FString ReplayName = FBugSplatReplayModule::GetReplayFileName();
	const FString BreadcrumbsName = FBugSplatBreadcrumbs::GetFileName();
	const FString LogName = FString(FApp::GetProjectName()) + TEXT(".log");
#if NO_LOGGING
	const FString LogFilePath;
#else
	// With this option the engine leaves the last run's log in place.
	const FString LogFilePath = FParse::Param(FCommandLine::Get(), TEXT("NODEFAULTLOG")) ? FString() : FPlatformOutputDevices::GetAbsoluteLogFilename();
#endif

	FBugSplatReplayModule& ReplayModule = FBugSplatReplayModule::Get();
	TArray<FString> On;
	TArray<FString> Off;
	(ReplayModule.IsEnabled() ? On : Off).Add(ReplayName);
	(FBugSplatBreadcrumbs::IsEnabled() ? On : Off).Add(BreadcrumbsName);
	BugSplatSessionFiles::PrepareForReports(Root, On, Off, LogFilePath, LogName, MaxEarlierRuns);

	// Earlier plugin builds kept one file for every run here.
	IFileManager& FileManager = IFileManager::Get();
	const FString Saved = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("BugSplat"));
	FileManager.Delete(*FPaths::Combine(Saved, TEXT("Replay"), ReplayName), false, true, true);
	FileManager.Delete(*FPaths::Combine(Saved, TEXT("Breadcrumbs"), BreadcrumbsName), false, true, true);

	TArray<FString> Attachments;
	const auto Register = [&](const FString& LivePath, const FString& Name)
	{
		const FString Path = bSentAtNextLaunch ? FPaths::Combine(BugSplatSessionFiles::GetFolder(Root, SessionId), Name) : LivePath;
		Attachments.Add(FileManager.ConvertToAbsolutePathForExternalAppForRead(*Path));
	};

	if (!LogFilePath.IsEmpty() && (!bSentAtNextLaunch || FileManager.MakeDirectory(*Live, true)))
	{
		// A later launch attaches this run's log only if it finds this line in it.
		UE_LOG(LogBugsplat, Log, TEXT("%s"), *BugSplatSessionFiles::GetLogMarker(SessionId));
		Register(LogFilePath, LogName);
	}
	if (ReplayModule.IsEnabled() && ReplayModule.SetDirectory(Live) && !ReplayModule.EnableReplayFile().IsEmpty())
	{
		Register(FPaths::Combine(Live, ReplayName), ReplayName);
	}
	if (FBugSplatBreadcrumbs::IsEnabled() && FBugSplatBreadcrumbs::SetDirectory(Live) && !FBugSplatBreadcrumbs::EnableFile().IsEmpty())
	{
		Register(FPaths::Combine(Live, BreadcrumbsName), BreadcrumbsName);
	}
	return Attachments;
}
#endif

void FBugSplatRuntimeModule::SetupCrashReportingIos()
{
#if PLATFORM_IOS
	// Capture settings before entering the async block
	FString AppName = BugSplatEditorSettings->BugSplatApp;
	FString AppVersion = FString::Printf(TEXT("%s-ios"), *BugSplatEditorSettings->BugSplatVersion);

	// A report is sent at the next launch, so this run records into a folder named by the id its report will carry.
	const FString SessionId([[BugSplat shared].sessionID UUIDString]);
	const FString SessionsRoot = BugSplatSessionFiles::GetRoot();
	const FString SessionFolder = BugSplatSessionFiles::GetFolder(SessionsRoot, SessionId);
	FBugSplatReplayModule& ReplayModule = FBugSplatReplayModule::Get();
	const bool bReplay = ReplayModule.IsEnabled();
	const bool bBreadcrumbs = FBugSplatBreadcrumbs::IsEnabled();
	if (bBreadcrumbs && FBugSplatBreadcrumbs::SetDirectory(SessionFolder))
	{
		FBugSplatBreadcrumbs::EnableFile();
	}
	if (bReplay && ReplayModule.SetDirectory(SessionFolder))
	{
		ReplayModule.EnableReplayFile();
	}

	// The next launch attaches this run's log only if it finds this line in it.
	const FString LogFilePath = FPlatformOutputDevices::GetAbsoluteLogFilename();
	UE_LOG(LogBugsplat, Log, TEXT("%s"), *BugSplatSessionFiles::GetLogMarker(SessionId));

	dispatch_async(dispatch_get_main_queue(), ^
		{
			// Create and set the delegate. The framework holds it weakly, so it is never released.
			BugSplatUnrealDelegate * delegate = [[BugSplatUnrealDelegate alloc]init];
			delegate.logFilePath = LogFilePath.GetNSString();
			delegate.sessionsRoot = SessionsRoot.GetNSString();
			delegate.attachBreadcrumbs = bBreadcrumbs;
			delegate.attachReplay = bReplay;
			[[BugSplat shared]setDelegate:delegate];

			// Configure BugSplat options if needed
			[[BugSplat shared]setAutoSubmitCrashReport:YES]; // Or NO if you want to show a dialog

			// Enable fatal main-thread hang detection. Must be set before -start.
			[[BugSplat shared]setEnableHangDetection:YES];
			[[BugSplat shared]setHangDetectionThreshold:2.0];

			// Set application name and version from Unreal settings (overrides Info.plist values)
			// This ensures consistency with Android crash reporting
			NSString* nsAppName = [NSString stringWithUTF8String : TCHAR_TO_UTF8(*AppName)];
			NSString* nsAppVersion = [NSString stringWithUTF8String : TCHAR_TO_UTF8(*AppVersion)];
			[[BugSplat shared]setApplicationName:nsAppName];
			[[BugSplat shared]setApplicationVersion:nsAppVersion];

			// Get attributes from the common function
			TMap<FString, FString> Attributes = FBugSplatRuntimeModule::Get().GetCrashAttributes();

			// Add all attributes to BugSplat
			for (const TPair<FString, FString>& Attribute : Attributes)
			{
				NSString* key = [NSString stringWithUTF8String : TCHAR_TO_UTF8(*Attribute.Key)];
				NSString* value = [NSString stringWithUTF8String : TCHAR_TO_UTF8(*Attribute.Value)];
				[[BugSplat shared]setValue:value forAttribute : key];
			}

			// Start BugSplat after configuration
			[[BugSplat shared]start];

			// start has asked the delegate about every report earlier runs left, and keeps its own copies,
			// so only this run's folder is still needed.
			BugSplatSessionFiles::RemoveOthers(SessionsRoot, SessionId);
		});
#endif
}

void FBugSplatRuntimeModule::SetupCrashReportingAndroid()
{
#if PLATFORM_ANDROID
	JNIEnv* Env = FAndroidApplication::GetJavaEnv();
	auto Activity = FJavaWrapper::GameActivityThis;

	jclass BugSplatClass = FAndroidApplication::FindJavaClass("com/bugsplat/android/BugSplat");

	// Create a HashMap to store attributes
	jclass HashMapClass = FAndroidApplication::FindJavaClass("java/util/HashMap");
	jmethodID HashMapConstructor = FJavaWrapper::FindMethod(Env, HashMapClass, "<init>", "()V", false);
	jmethodID HashMapPut = FJavaWrapper::FindMethod(Env, HashMapClass, "put",
		"(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", false);

	jobject AttributesMap = Env->NewObject(HashMapClass, HashMapConstructor);

	// Get attributes from the common function
	TMap<FString, FString> Attributes = GetCrashAttributes();

	// Add all attributes to the HashMap
	for (const TPair<FString, FString>& Attribute : Attributes)
	{
		Env->CallObjectMethod(AttributesMap, HashMapPut, *FJavaClassObject::GetJString(Attribute.Key), *FJavaClassObject::GetJString(Attribute.Value));
	}

	const TArray<FString> Attachments = PrepareAndroidAttachments();
	jobjectArray AttachmentArray = Env->NewObjectArray(Attachments.Num(), Env->FindClass("java/lang/String"), nullptr);
	for (int32 Index = 0; Index < Attachments.Num(); ++Index)
	{
		Env->SetObjectArrayElement(AttachmentArray, Index, *FJavaClassObject::GetJString(Attachments[Index]));
	}

	// Update method signature to include Map parameter
	jmethodID InitBugSplatMethod = FJavaWrapper::FindStaticMethod(Env, BugSplatClass, "init",
		"(Landroid/app/Activity;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/util/Map;[Ljava/lang/String;)V", false);

	// Call the BugSplat init  method
	Env->CallStaticVoidMethod(BugSplatClass, InitBugSplatMethod, FJavaWrapper::GameActivityThis,
		*FJavaClassObject::GetJString(BugSplatEditorSettings->BugSplatDatabase),
		*FJavaClassObject::GetJString(BugSplatEditorSettings->BugSplatApp),
		*FJavaClassObject::GetJString(FString::Printf(TEXT("%s-android"), *BugSplatEditorSettings->BugSplatVersion)),
		AttributesMap,
		AttachmentArray);

	// Clean up references
	Env->DeleteLocalRef(AttributesMap);
	Env->DeleteLocalRef(HashMapClass);
	Env->DeleteLocalRef(AttachmentArray);
	Env->DeleteLocalRef(BugSplatClass);
#endif
}
#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FBugSplatRuntimeModule, BugSplatRuntime)