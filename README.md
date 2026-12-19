[![bugsplat-github-banner-basic-outline](https://user-images.githubusercontent.com/20464226/149019306-3186103c-5315-4dad-a499-4fd1df408475.png)](https://bugsplat.com)
<br/>
# <div align="center">BugSplat</div> 
### **<div align="center">Crash and error reporting built for busy developers.</div>**
<div align="center">
    <a href="https://twitter.com/BugSplatCo">
        <img alt="Follow @bugsplatco on Twitter" src="https://img.shields.io/twitter/follow/bugsplatco?label=Follow%20BugSplat&style=social">
    </a>
    <a href="https://discord.gg/K4KjjRV5ve">
        <img alt="Join BugSplat on Discord" src="https://img.shields.io/discord/664965194799251487?label=Join%20Discord&logo=Discord&style=social">
    </a>
</div>
<br>

## 👋 Introduction

BugSplat's Unreal Editor plugin makes adding crash reporting to your game a breeze! With [BugSplat](https://bugsplat.com), you'll get a crash notification containing a full call stack with function names, line numbers, as well as many other invaluable insights into the issues tripping up your users.

Before diving into the plugin, please complete the following tasks:

* [Sign Up](https://app.bugsplat.com/v2/sign-up) as a new BugSplat user
* Complete the [Welcome](https://app.bugsplat.com/v2/welcome) workflow and make a note of your BugSplat database
* Review our [MyUnrealCrasher](https://github.com/BugSplat-Git/my-unreal-crasher) sample application to jump-start your evaluation of BugSplat

## 🏗 Installation 

You may choose to add BugSplat through the Unreal Marketplace or add the plugin to your Unreal project manually.

### Install from Marketplace

[Install BugSplat from the Unreal Marketplace](https://www.unrealengine.com/marketplace/en-US/product/bugsplat)

### Install Manually

1. Navigate to your project folder containing your `[ProjectName].uproject` file.
2. Create a `Plugins` folder if it does not already exist.
3. Create a `BugSplat` folder in the `Plugins` folder and copy the contents of this repo into the `BugSplat` folder. 
4. In the Unreal Editor, ensure you can access the BugSplat plugin via `Edit > Project Settings` and scroll to the `BugSplat` section under `Plugins`.

## ⚙️ Configuration

BugSplat's Unreal plugin currently supports adding crash reporting to Windows, macOS, Linux, Android, and iOS games. With a few clicks, the BugSplat plugin can be configured to automatically upload symbol files so crash report stack traces display function names and line numbers.

To get started, generate a Client ID and Client Secret via the [Integrations](https://app.bugsplat.com/v2/settings/database/integrations) page.

Next, open the BugSplat plugin menu in the Unreal Editor via `Edit > Project Settings`. Scroll to the `BugSplat` section of `Project Settings` and add values for `Database`, `Application`,  `Version`, `Client ID`, and `Client Secret`:

<img width="1126" alt="BugSplat Unreal Plugin Settings" src="https://github.com/BugSplat-Git/bugsplat-unreal/assets/2646053/c386a288-31e7-475d-adb8-9bef0506272b">

### Windows, macOS, and Linux

BugSplat leverages Unreal's `CrashReportClient` to provide crash reporting for Windows, macOS, and Linux games. Be sure to update your project settings and enable `Include Crash Reporter` and `Include Debug Files in Shipping Builds`:

<img width="1126" alt="BugSplat Unreal Project Settings" src="https://github.com/BugSplat-Git/bugsplat-unreal/assets/2646053/55680b90-58fb-4afe-9169-a953f756f4d5">

To configure `CrashReportClient` to post to BugSplat, the `DataRouterUrl` value needs to be added to `DefaultEngine.ini`. The `bugsplat-unreal` plugin automatically updates the value for `DataRouterUrl` when the `Update Engine DefaultEngine.ini` option is enabled. Please note the `DataRouterUrl` value is global and is shared across all packaged builds created by the affected engine. To override the `DataRouterUrl` value a package build uses, you may optionally use the `Update Packaged Game INI` button under the `Tools` section.

To test against a local BugSplat stack, set the `BUGSPLAT_SCHEME` and `BUGSPLAT_PORT` environment variables before launching a Windows, macOS, or Linux game. `BUGSPLAT_SCHEME` is `http` or `https`, and `BUGSPLAT_PORT` is a port from 1 to 65535. They change only the scheme and port of the crash report URL; the host is always `<database>.bugsplat.com`, with the `Database` from your project settings. For example, set `Database` to `local`, map `local.bugsplat.com` to `127.0.0.1` in the hosts file of the machine running the game, and set `BUGSPLAT_SCHEME=http` and `BUGSPLAT_PORT=8080` to post to `http://local.bugsplat.com:8080`. Without the hosts entry, `local.bugsplat.com` resolves to BugSplat's servers. The game reads the variables at startup, so they work with an already-packaged build and don't change its ini files. Each variable is optional, and an invalid value is ignored with a warning in the game's log. Both need Unreal Engine 5.4 or later; on older engines they are ignored with a warning.

In order to get function names and line numbers in crash reports, you'll need to upload your game's `.exe`, `.dll`, and `.pdb` files. To upload debug symbols for reach build, ensure that the `Enable Automatic Symbol Uploads` option is selected. When selected, the plugin writes a script that runs `bugsplat symbols upload` from the [BugSplat CLI](https://github.com/BugSplat-Git/bugsplat-cli), and the `PostBuildSteps` in `BugSplat.uplugin` run it automatically when your game is built. Before each build, the `PreBuildSteps` download the BugSplat CLI version the plugin pins to `Source/ThirdParty/SymUploader` if it isn't there yet, and check the download's SHA-256.

> [!NOTE]
> Earlier versions of the plugin used the [symbol-upload](https://github.com/BugSplat-Git/symbol-upload) tool. After upgrading, change any BugSplat setting in Project Settings (for example, toggle `Enable Automatic Symbol Uploads` off and on) so the plugin rewrites its upload script for the BugSplat CLI. Until then, symbol uploads are skipped with a warning.

#### Ensure Reporting

Unreal's `ensure`, `ensureMsgf`, `ensureAlways`, and `ensureAlwaysMsgf` macros are non-fatal assertions that log errors without crashing your game. BugSplat can capture these as crash reports so you can track issues in production without impacting players.

On Windows, ensure failures record a minidump by default, and `CrashReportClient` submits it to BugSplat. The game reads this from `Ensure.RecordDump` in the `[CrashReportClient]` section of its own engine configuration (for example your project's `Config/DefaultEngine.ini`), so set `Ensure.RecordDump=false` there if you want ensure reports without a minidump.

**Shipping Builds**

By default, assertions are compiled out in Shipping builds. To enable ensure reporting in Shipping, add `bUseChecksInShipping = true` to your `*.Target.cs` file. This also turns on `check` (fatal) assertions; ensures follow it because `USE_ENSURES_IN_SHIPPING` defaults to `USE_CHECKS_IN_SHIPPING`:

```csharp
public class MyGameTarget : TargetRules
{
    public MyGameTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Game;
        bUseChecksInShipping = true;
    }
}
```

`bUseChecksInShipping` needs a unique build environment, so it works with an engine built from source. With an installed engine from the Epic Games Launcher, UnrealBuildTool rejects the target because it shares the engine's precompiled build environment.

**Runtime Configuration**

The following CVars control ensure reporting behavior at runtime:

| CVar | Default | Description |
|------|---------|-------------|
| `core.EnsuresAreErrors` | `1` | When enabled, ensure failures are logged as errors and submitted as crash reports. Set to `0` to log them as warnings and submit no report. |
| `core.EnsureAlwaysEnabled` | `true` | Controls whether `ensureAlways` fires repeatedly or once per callsite. |

The `-nocrashreports` command-line flag stops ensure reports. Crashes and failed `check` assertions are still reported.

Unreal also limits ensure reports on its own: it sends none while a debugger is attached, and it considers only the first four ensure failures it handles in each session, skipping any whose message and call stack match one it already sent.

**Volume Management**

To control the volume of ensure reports, you can use any of the following strategies:

- `HandleEnsurePercent=N` in your project's `DefaultEngine.ini` under `[Core.System]`, or the `-HandleEnsurePercent=N` launch argument, to handle only N percent of ensures (0-100). The config value takes priority over the argument.
- Set `core.EnsuresAreErrors=0` to stop submitting ensure reports while still logging them (as warnings)
- Set `core.EnsureAlwaysEnabled=false` to convert repeated `ensureAlways` reporting to single-occurrence

**Testing**

To verify ensure reporting is working, add the following to your source code and run a packaged build:

```cpp
ensure(false && "BugSplat test ensure");
```

After running, confirm the report appears on the [Crashes](https://app.bugsplat.com/v2/crashes) page.

For more details, see the full [Unreal Assert, Check, and Ensure Reporting](https://docs.bugsplat.com/introduction/getting-started/integrations/game-development/unreal-engine/unreal-assert-check-and-ensure-reporting) documentation.

#### macOS

To create a `.dSYM` file for a macOS build invoke `RunUAT.command` with the `-EnableDSym` flag per the example below:

```sh
../../../Engine/Build/BatchFiles/Mac/Build.sh -Project="../../my-unreal-crasher/MyUnrealCrasher.uproject" MyUnrealCrasher Mac Development -NoEditor -EnableDSym -TargetPath="~/Desktop/UnrealEngine"
```


### iOS and Android

Before attempting to use the BugSplat plugin to capture crashes on Mobile, please ensure you've completed the [iOS](https://docs.unrealengine.com/5.0/en-US/setting-up-an-unreal-engine-project-for-ios/) and [Android](https://docs.unrealengine.com/5.0/en-US/android-support-for-unreal-engine/) quickstart guides.

To enable crash reporting, ensure the `Enable iOS Crash Reporting` and `Enable Android Crash Reporting` options are selected. Also, ensure that `Enable Automatic Symbol Uploads` is checked so that your crash reports contain function names and line numbers.

#### iOS

iOS crash reporting needs Unreal Engine 5.3 or newer, with the modern Xcode workflow that 5.3 turned on by default. For iOS games on Unreal Engine 5.2 or older, use [version 1.10.0](https://github.com/BugSplat-Git/bugsplat-unreal/releases/tag/v1.10.0) of the plugin.

> [!NOTE]
> The Unreal iOS project's build process includes a `Build Phase called Generate dSYM for archive, and strip`, which executes after the Unreal PostBuildSteps. However, this Build Phase must complete before the `dSYM` file (debug symbols) is generated. Due to this timing, BugSplat cannot upload the `dSYM` immediately during the initial build. Instead, BugSplat will upload the `dSYM` during the next incremental build in Xcode. Alternatively, you can follow the [example](https://github.com/BugSplat-Git/bugsplat-apple/blob/main/Symbol_Upload_Examples/Build-Phase-symbol-upload.sh) in our bugsplat-apple repo to configure a custom Build Phase for symbol uploads.

To get function names and line numbers in your iOS crash reports, please make the following changes in the `iOS` section of `Project Settings`.

| Option | Value |
|--------|-------|
| Generate dSYMs for code debugging and profiling| true |
| Generate dSYMs as a bundle for third-party crash tools | true |
| Support bitcode in shipping | false |

Note that sometimes iOS applications won't crash while the USB cable is connected. If this happens, disconnect the USB cable and re-run the application to trigger a crash.

#### Android

On Android 12 and later, a native crash is reported from the system's tombstone the next time the game is launched, so a crash isn't sent until the player opens the game again. The report carries the log, replay and breadcrumbs of the run that crashed. The plugin keeps these files for the last five runs, so a crash that still can't be sent after more launches than that arrives without them. Attachments past 20 MB in total are skipped. On Android 8–11, crashes are captured and sent at crash time.

> Unreal writes its log to shared storage by default, where a game built for a current Android SDK can't write, so reports arrive without the log. To include it, turn on `Use ExternalFilesDir for UnrealGame files?` in the Android project settings. Shipping builds have no log unless you enable logging for them. Replay and breadcrumbs don't depend on this setting.

> [!Note]
> Code is aggressively optimized when building for Android. Oftentimes, Unreal's build process optimizes away code that generates simple errors used in testing. To test a null pointer dereference, you can add the `volatile` keyword to work around compiler optimizations.


Fatal Errors on Android raise a `SIGTRAP` and require extra configuration so that they can be reported to BugSplat.
	
<details>
	<summary>Click to reveal Android Error Output Device code </summary>

[MyUnrealCrasherErrorOutputDevice.h](https://github.com/BugSplat-Git/my-unreal-crasher/blob/b0a805505a661d6729657bcae724e64dea31484b/Source/MyUnrealCrasher/MyUnrealCrasherAndroidErrorOutputDevice.h)

```cpp
#pragma once

#include "CoreMinimal.h"
#include "Misc/OutputDeviceError.h"

#if PLATFORM_ANDROID
class FMyUnrealCrasherAndroidErrorOutputDevice : public FOutputDeviceError
{
public:
	virtual ~FMyUnrealCrasherAndroidErrorOutputDevice() {}
	
	virtual void Serialize(const TCHAR* V, ELogVerbosity::Type Verbosity, const FName& Category) override;
	virtual void HandleError() override;
	
	static FOutputDeviceError* GetErrorOutputDevice();
	
private:
	void RequestExit(bool Force, const TCHAR* CallSite);
};
#endif
```

[MyUnrealCrasherErrorOutputDevice.cpp](https://github.com/BugSplat-Git/my-unreal-crasher/blob/b0a805505a661d6729657bcae724e64dea31484b/Source/MyUnrealCrasher/MyUnrealCrasherAndroidErrorOutputDevice.cpp)

```cpp
#include "MyUnrealCrasherAndroidErrorOutputDevice.h"

#include "CoreMinimal.h"
#include "CoreGlobals.h"
#include "Misc/OutputDevice.h"
#include "Misc/OutputDeviceHelper.h"
#include "Misc/App.h"
#include "Misc/CoreDelegates.h"
#include "Misc/FeedbackContext.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformCrt.h"

#if PLATFORM_ANDROID
#include "Android/AndroidPlatform.h" // For LogAndroid

FOutputDeviceError* FMyUnrealCrasherAndroidErrorOutputDevice::GetErrorOutputDevice()
{
	static FMyUnrealCrasherAndroidErrorOutputDevice ErrorOutputDevice;
	return &ErrorOutputDevice;
}

void FMyUnrealCrasherAndroidErrorOutputDevice::Serialize( const TCHAR* Msg, ELogVerbosity::Type Verbosity, const class FName& Category )
{
	FPlatformMisc::LowLevelOutputDebugString(*FOutputDeviceHelper::FormatLogLine(Verbosity, Category, Msg, GPrintLogTimes));

	static int32 CallCount = 0;
	int32 NewCallCount = FPlatformAtomics::InterlockedIncrement(&CallCount);
	if(GIsCriticalError == 0 && NewCallCount == 1)
	{
		// First appError.
		GIsCriticalError = 1;

		FCString::Strncpy(GErrorExceptionDescription, Msg, UE_ARRAY_COUNT(GErrorExceptionDescription));
	}
	else
	{
		UE_LOG(LogAndroid, Error, TEXT("Error reentered: %s"), Msg);
	}

	if (GIsGuarded)
	{
		UE_DEBUG_BREAK();
	}
	else
	{
		HandleError();
		RequestExit(true, TEXT("MyUnrealCrasherAndroidErrorOutputDevice::Serialize.!GIsGuarded"));
	}
}

void FMyUnrealCrasherAndroidErrorOutputDevice::HandleError()
{
	static int32 CallCount = 0;
	int32 NewCallCount = FPlatformAtomics::InterlockedIncrement(&CallCount);

	if (NewCallCount != 1)
	{
		UE_LOG(LogAndroid, Error, TEXT("HandleError re-entered."));
		return;
	}
	
	GIsGuarded = 0;
	GIsRunning = 0;
	GIsCriticalError = 1;
	GLogConsole = NULL;
	GErrorHist[UE_ARRAY_COUNT(GErrorHist) - 1] = 0;

	// Dump the error and flush the log.
#if !NO_LOGGING
	FDebug::LogFormattedMessageWithCallstack(LogAndroid.GetCategoryName(), __FILE__, __LINE__, TEXT("=== Critical error: ==="), GErrorHist, ELogVerbosity::Error);
#endif
	
	GLog->Panic();

	FCoreDelegates::OnHandleSystemError.Broadcast();
	FCoreDelegates::OnShutdownAfterError.Broadcast();
}


void FMyUnrealCrasherAndroidErrorOutputDevice::RequestExit( bool Force, const TCHAR* CallSite)
{

#if PLATFORM_COMPILER_OPTIMIZATION_PG_PROFILING
	// Write the PGO profiling file on a clean shutdown.
	extern void PGO_WriteFile();
	if (!GIsCriticalError)
	{
		PGO_WriteFile();
		// exit now to avoid a possible second PGO write when AndroidMain exits.
		Force = true;
	}
#endif

	UE_LOG(LogAndroid, Log, TEXT("FMyUnrealCrasherAndroidErrorOutputDevice::RequestExit(%i, %s)"), Force,
		CallSite ? CallSite : TEXT("<NoCallSiteInfo>"));
	if (GLog)
	{
		GLog->Flush();
	}

	if (Force)
	{
		abort(); // Abort to trigger a crash report
	}
	else
	{
		RequestEngineExit(TEXT("Android RequestExitWithCrashReporting")); // Called regardless in our version to set up the crash context
	}
}
#endif
```

[MyUnrealCrasherGameInstance.h](https://github.com/BugSplat-Git/my-unreal-crasher/blob/b0a805505a661d6729657bcae724e64dea31484b/Source/MyUnrealCrasher/MyUnrealCrasherGameInstance.h)

```cpp
#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "MyUnrealCrasherGameInstance.generated.h"

UCLASS()
class MYUNREALCRASHER_API UMyUnrealCrasherGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	virtual void Init() override;
};
```

[MyUnrealCrasherGameInstance.cpp](https://github.com/BugSplat-Git/my-unreal-crasher/blob/b0a805505a661d6729657bcae724e64dea31484b/Source/MyUnrealCrasher/MyUnrealCrasherGameInstance.cpp)

```cpp
//  Copyright © BugSplat. All rights reserved.
#include "MyUnrealCrasherGameInstance.h"
#include "MyUnrealCrasherAndroidErrorOutputDevice.h"

#if PLATFORM_ANDROID
#include <android/log.h>
#endif

void UMyUnrealCrasherGameInstance::Init()
{
	Super::Init();
	UE_LOG(LogTemp, Log, TEXT("MyUnrealCrasherGameInstance::Init - Setting custom error output device"));

#if PLATFORM_ANDROID
	GError = FMyUnrealCrasherAndroidErrorOutputDevice::GetErrorOutputDevice();
#endif
}
```

</details>

#### Attributes (iOS and Android)

The BugSplat plugin automatically adds several attributes from the crash context at initialization time. These attributes are not updated automatically after initialization. If you'd like to update them or add new ones, use the `SetAttribute` and `RemoveAttribute` functions.

To call `SetAttribute` from C++, add `BugSplatRuntime` to your module's `PrivateDependencyModuleNames` in your `.Build.cs` file:

```csharp
PrivateDependencyModuleNames.AddRange(new string[] { "BugSplatRuntime" });
```

Then include the header and call `SetAttribute`:

```cpp
#include "BugSplatAttributes.h"

UBugSplatAttributes::SetAttribute(TEXT("userId"), TEXT("12345"));
```

`SetAttribute` is also available as a Blueprint node under the BugSplat category.

### Xbox and PlayStation

BugSplat can provide instructions for implementing Unreal crash reporting on Xbox and PlayStation. Please email us at [support@bugsplat.com](mailto:support@bugsplat.com) for more info.

### Replay (experimental)

Replay attaches the last few seconds of screenshots to each crash report as `replay.bsr`, so you can see what was on screen before the crash. It is off by default, and experimental: its settings, API and file format may change.

> **Privacy:** Replay takes screenshots of everything your game shows on screen, including names, chat, payment details and anything a player types. Pause replay while a screen that shows any of these is open.

To turn it on, select `Enable Replay` in the `Replay (Experimental)` section of the BugSplat project settings. Nothing is uploaded unless a crash report is sent.

Pause and resume capture from Blueprint with the `Pause BugSplat Replay` and `Resume BugSplat Replay` nodes. From C++, add `BugSplatReplay` to your module's dependencies and call:

```cpp
#include "BugSplatReplay.h"

UBugSplatReplay::Pause();
UBugSplatReplay::Resume();
```

Replay is attached on Windows (Unreal Engine 5.6 and newer), macOS and Linux (5.8 and newer), Android and iOS. On iOS, and on Android 12 and later, the report is sent at the next launch, with the replay from the run that crashed. For the settings, ensure reports and custom crash handling, see the full [Replay and Breadcrumbs](https://docs.bugsplat.com/sdks/game-development/unreal-engine/replay-and-breadcrumbs) documentation.

### Breadcrumbs (experimental)

Breadcrumbs are one timeline of what happened before the crash: events the plugin records on its own, your game's log warnings and errors (added with category `log`), and breadcrumbs your code adds. They are off by default, and experimental: their settings, API and file format may change.

> **Privacy:** Breadcrumbs can contain personal data. Log messages, network errors and ensure messages are copied as they are, and can include player names, IP addresses or file paths. To leave log messages out, clear `Log Lines`.

To turn them on, select `Enable Breadcrumbs` in the `Breadcrumbs (Experimental)` section of the BugSplat project settings. The plugin then adds breadcrumbs for map loads, network failures and other events, and for log messages at warning level and above, with the log category in their data. The latest 256 are kept.

For steps your log doesn't contain, add your own breadcrumbs from Blueprint with the `Add Breadcrumb` node, or from C++ after adding `BugSplatBreadcrumbs` to your module's dependencies:

```cpp
#include "BugSplatBreadcrumbs.h"

FBugSplatBreadcrumbs::Add(TEXT("Purchase started"));
FBugSplatBreadcrumbs::Add(TEXT("Purchase started"), TEXT("store"), EBugSplatBreadcrumbLevel::Info, { { TEXT("sku"), TEXT("gems_100") } });
```

While breadcrumbs are off, `Add` does nothing, so calls can stay in your game. Breadcrumbs are attached as `breadcrumbs.bsb` on the same platforms as replay. For the automatic sources, `OnBeforeAdd` and custom crash handling, see the full [Replay and Breadcrumbs](https://docs.bugsplat.com/sdks/game-development/unreal-engine/replay-and-breadcrumbs) documentation.

## 🏃 Usage

Once you've installed the plugin, add the following C++ snippet to your game to generate a sample crash.

```cpp
UE_LOG(LogTemp, Fatal, TEXT("BugSplat!"));
```

Run your application and submit a crash report.

On Desktops, submit a crash report via the Unreal CrashReportClient dialog that appears at crash time. We have developed a handy guide on how you can customize the Unreal CrashReportClient dialog that is available [here](https://www.bugsplat.com/blog/game-dev/customizing-unreal-engine-crash-dialog/). 

On iOS, after a crash occurs, restart the game and tap the `Send Report` option when prompted. On Android, crashes are submitted automatically: at crash time on Android 8–11, and the next time the game is launched on Android 12 and later.

Once you've submitted a crash report, navigate to the [Crashes](https://app.bugsplat.com/v2/crashes) page. On the Crashes page, click the link in the ID column.

If everything is configured correctly, you should see something that resembles the following:

<img width="3456" height="1996" alt="image" src="https://github.com/user-attachments/assets/53a6acd8-8a3f-4355-bddf-02023af17660" />

## 💬 User Feedback

BugSplat includes a built-in user feedback dialog that lets players submit feedback directly from your game. Feedback reports appear alongside crash reports on the [Crashes](https://app.bugsplat.com/v2/crashes) page, tagged with a `[User Feedback]` prefix.

### Built-in Feedback Dialog

The plugin provides a ready-to-use feedback dialog with group and description fields. To add it to your game:

1. Open any Widget Blueprint (e.g., your HUD or main menu).
2. Add a **Button** widget and position it where you'd like the feedback trigger to appear.
3. In the button's **Events** section, click the **+** next to **On Clicked**.
4. In the Event Graph, search for **Show Feedback Dialog** (under the BugSplat category) and connect it to the On Clicked event.

When a player clicks the button, a modal dialog appears with:

- **Group** (required): a single-line text field for the category the feedback is filed under, such as `Bug`, `Friction`, or `UX (Menus)`
- **Description** (optional): a multi-line text area for the specifics of the report
- **Include application logs** (checkbox, on by default): attaches the Unreal Engine log file to the feedback report

After submitting, a confirmation message is displayed briefly before the dialog closes automatically. The feedback is posted to your BugSplat database using the Database, Application, and Version values from your plugin settings.

The built-in dialog also automatically includes crash context attributes (engine version, platform, CPU, GPU, memory stats, OS info, etc.) with each submission.

You can also open the dialog from C++:

```cpp
#include "BugSplatFeedbackDialog.h"

SBugSplatFeedbackDialog::Show();
```

### Custom Feedback Dialog

If you'd prefer to build your own feedback UI, you can call `UBugSplatFeedback::PostFeedback` directly from Blueprint or C++. It handles the HTTP submission, crash context attributes, and file attachments for you. The first argument is the group: the category the feedback is filed under, such as `Bug`, `Friction`, `Configuration`, or `Idea`. Put the specifics of one report in the description, and pass file paths to attach files:

```cpp
#include "BugSplatFeedback.h"

// Submit feedback with the Unreal log attached
TArray<FString> Attachments;
Attachments.Add(UBugSplatFeedback::GetLogFilePath());
UBugSplatFeedback::PostFeedback(TEXT("Bug"), TEXT("The Save button does nothing after I rename a file."), Attachments, TEXT(""), TEXT(""), TEXT(""), TMap<FString, FString>());
```

For C++ callers that need to handle success or failure, use `PostFeedbackWithCallback`:

```cpp
#include "BugSplatFeedback.h"

UBugSplatFeedback::PostFeedbackWithCallback(
    TEXT("Bug"), TEXT("The Save button does nothing after I rename a file."), Attachments,
    TEXT(""), TEXT(""), TEXT(""), TMap<FString, FString>(),
    FBugSplatFeedbackComplete::CreateLambda([](bool bSuccess, int32 HttpStatusCode)
    {
        if (bSuccess)
        {
            // Show success in your UI
        }
        else
        {
            // Show error in your UI
        }
    })
);
```

See [`BugSplatFeedback.h`](Source/BugSplatRuntime/Public/BugSplatFeedback.h) for the full API and [`BugSplatFeedback.cpp`](Source/BugSplatRuntime/Private/BugSplatFeedback.cpp) for the implementation. The built-in dialog in [`BugSplatFeedbackDialog.cpp`](Source/BugSplatRuntime/Private/BugSplatFeedbackDialog.cpp) serves as a reference for how to wire up your own UI.

#### Feedback API Reference

`PostFeedback` posts a `multipart/form-data` request to `https://{database}.bugsplat.com/post/feedback/` with the following fields:

| Field | Required | Description |
|-------|----------|-------------|
| `database` | Yes | Your BugSplat database name (from plugin settings) |
| `appName` | Yes | Application name (from plugin settings) |
| `appVersion` | Yes | Application version (from plugin settings) |
| `group` | Yes | The category the feedback is filed under (the `Group` parameter) |
| `description` | No | Additional details |
| `attributes` | No | JSON string of crash context metadata (included automatically) |
| `environment` | No | OS version and architecture, such as `macOS 27.2.1 (26B131) arm64` (included automatically) |
| `user` | No | Username of the person submitting feedback |
| `email` | No | Email of the person submitting feedback |
| `appKey` | No | Application key |

File attachments can be included as additional multipart file fields. Pass absolute file paths via the `Attachments` parameter.

## 🧑‍💻 Contributing

BugSplat ❤️s open source! If you feel that this package can be improved, please open an [Issue](https://github.com/BugSplat-Git/bugsplat-unreal/issues). If you have an awesome new feature you'd like to implement, we'd love to merge your [Pull Request](https://github.com/BugSplat-Git/bugsplat-unreal/pulls). You can also send us an [email](mailto:support@bugsplat.com), join us on [Discord](https://discord.gg/K4KjjRV5ve), or message us via the in-app chat on [bugsplat.com](https://bugsplat.com).


