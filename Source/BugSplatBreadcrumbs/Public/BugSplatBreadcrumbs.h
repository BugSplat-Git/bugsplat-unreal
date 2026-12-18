// Copyright BugSplat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "BugSplatBreadcrumbs.generated.h"

UENUM(BlueprintType)
enum class EBugSplatBreadcrumbLevel : uint8
{
	Debug,
	Info,
	Warning,
	Error,
	Fatal
};

struct FBugSplatBreadcrumb
{
	FString Message;
	FString Category;
	EBugSplatBreadcrumbLevel Level = EBugSplatBreadcrumbLevel::Info;
	/** A message from the game's log has Category "log" and its log category in Data["channel"]. */
	TMap<FString, FString> Data;
};

/** Return false to drop the breadcrumb. It can be changed in place. */
DECLARE_DELEGATE_RetVal_OneParam(bool, FBugSplatBeforeAddBreadcrumb, FBugSplatBreadcrumb&);

/**
 * Breadcrumbs are one timeline of what happened before the crash: events the plugin records on its own, the
 * game's log warnings and errors (added with category "log"), and breadcrumbs your code adds. The latest
 * Breadcrumb Slots of them are kept in one fixed-size in-memory buffer and added to crash reports as breadcrumbs.bsb. Their times come from FBugSplatSessionClock, the clock session
 * replay uses, so they line up with the recording. Nothing is uploaded unless a crash report is sent.
 *
 * Experimental: the settings, API and file format may change. Breadcrumbs are off unless Enable Breadcrumbs
 * is selected in the BugSplat project settings. They can contain personal data, log messages especially.
 */
class BUGSPLATBREADCRUMBS_API FBugSplatBreadcrumbs
{
public:
	/**
	 * Add a breadcrumb. Does nothing while breadcrumbs are off, so calls can stay in the game. Safe from any
	 * thread, but breadcrumbs are dropped until the setting can be read: once the config files are loaded on
	 * the game thread, and once the plugin's modules have started on other threads. Not supported from a crash
	 * handler. A breadcrumb equal to the previous one only bumps its repeat count.
	 */
	static void Add(const FString& Message, const FString& Category = TEXT("default"), EBugSplatBreadcrumbLevel Level = EBugSplatBreadcrumbLevel::Info, const TMap<FString, FString>& Data = {});

	/**
	 * Called for every breadcrumb, including automatic ones and messages from the log, on the thread that adds
	 * it. Log messages come from any thread that logs, so the handler must be thread-safe, and it must not
	 * block. Bind it once, early. Return false to drop the breadcrumb.
	 */
	static FBugSplatBeforeAddBreadcrumb OnBeforeAdd;

	/** True once anything has been added. False when disabled. */
	static bool HasEntries();

	/** File name the buffer must have in a crash report. */
	static const TCHAR* GetFileName();

	/** True only when breadcrumbs are turned on in the project settings. Reads the setting itself, so it is correct before the plugin's modules have started. */
	static bool IsEnabled();

	/**
	 * The breadcrumb buffer. It is never freed while the process runs, and it is self-validating, so a crash
	 * handler can copy it raw at any moment without locking. Call this when copying: EnableFile can move the
	 * buffer into the file once. Null when disabled.
	 */
	static const void* GetBuffer();
	static int64 GetBufferSize();

	/** Absolute path of the directory used for the breadcrumb file, when one is needed. Creates it only when breadcrumbs are on. */
	static FString GetDirectory();

	/** Use a different directory for the breadcrumb file. Call before EnableFile. Returns false if breadcrumbs are off, the directory can't be created or the file is already enabled. */
	static bool SetDirectory(const FString& Directory);

	/**
	 * For crash handlers that can only attach files: keep one copy of the buffer on disk, named
	 * GetFileName(), in GetDirectory(). On UE 5.6 and later, except on Windows, the buffer moves into a writable
	 * mapping of the file, so the file is current after every entry with no disk write per call. Elsewhere, or if mapping
	 * fails, a background thread brings the file up to date shortly after each change; call FlushFile from
	 * a crash handler to bring it fully up to date. Returns its absolute path, or an empty string when
	 * disabled or the file can't be written.
	 *
	 * The memory the buffer used before it moved into the mapping stays allocated, because a crash handler may
	 * still hold its address. With a mapped file, breadcrumbs therefore use about twice GetBufferSize().
	 *
	 * With PreserveExistingSeconds > 0, a file left by the previous run is not touched for that long, for
	 * crash reporters that upload the previous run's attachments after the next launch.
	 */
	static FString EnableFile(float PreserveExistingSeconds = 0.0f);

	/**
	 * Write the whole buffer to the file now, waiting at most 0.5 s for the background writer. The writer then
	 * leaves the file alone until it has been moved away or 10 seconds have passed, so a crash reporter can
	 * collect it. Does nothing when the file is mapped or not enabled.
	 */
	static void FlushFile();
};

UCLASS()
class BUGSPLATBREADCRUMBS_API UBugSplatBreadcrumbs : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Add a breadcrumb to those sent with the next crash report. Data is optional extra key and value pairs. Does nothing unless Enable Breadcrumbs is selected in the BugSplat project settings. Experimental. */
	UFUNCTION(BlueprintCallable, Category = "BugSplat", Meta = (DisplayName = "Add Breadcrumb", AutoCreateRefTerm = "Data", CPP_Default_Category = "default", CPP_Default_Level = "Info"))
	static void AddBreadcrumb(const FString& Message, const FString& Category, EBugSplatBreadcrumbLevel Level, const TMap<FString, FString>& Data);
};
