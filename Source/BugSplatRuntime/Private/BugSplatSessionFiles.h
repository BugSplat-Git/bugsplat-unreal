// Copyright BugSplat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

// Used on iOS and Android. Also compiled for automation tests, so the rules can be checked without a device.
#if PLATFORM_IOS || PLATFORM_ANDROID || WITH_DEV_AUTOMATION_TESTS

/**
 * iOS and Android 12+ send a report at the launch after the crash, when a new run is already recording. So each run keeps
 * its breadcrumb and replay files in a folder named by its BugSplat session id, and a report is given only
 * what its own session left. A file that can't be shown to be the crashed run's is not attached.
 */
namespace BugSplatSessionFiles
{
	/** Saved/BugSplat/Sessions, or on Android the same folder in the app's private no-backup storage. */
	FString GetRoot();

	/** The folder of one session under Root, or an empty string when SessionId isn't a UUID. */
	FString GetFolder(const FString& Root, const FString& SessionId);

	/** Reads FileName from SessionId's folder. False when that session left no such file, or an empty one. */
	bool Load(const FString& Root, const FString& SessionId, const TCHAR* FileName, TArray<uint8>& OutBytes);

	/** Removes every session's folder under Root except KeepSessionId's, and Root itself once it is empty. */
	void RemoveOthers(const FString& Root, const FString& KeepSessionId);

	/** The text a run writes to its log, so the next launch can tell whose log it is. */
	FString GetLogMarker(const FString& SessionId);

	/**
	 * Reads the log of the run with SessionId. The engine copies a run's log to a backup when the next run
	 * opens its own, so this is the newest backup of LogFilePath, and only if it contains that run's marker.
	 * With MaxBackups > 1 older backups are searched too, newest first.
	 */
	bool LoadLog(const FString& LogFilePath, const FString& SessionId, TArray<uint8>& OutBytes, int32 MaxBackups = 1);

	// Android 12+: the SDK saves the paths a run registers, and at the next launch reads whatever is at the crashed run's
	// paths, on its own thread. It falls back to the current run's paths when it can't find the crashed run's. So a run
	// records into its Live folder and registers the same names one level up, where nothing exists until a later launch.

	/** A new session id. Ids sort by the time they were made. */
	FString NewSessionId();

	FString GetLiveFolder(const FString& Root, const FString& SessionId);

	/**
	 * Call before the SDK starts and before this run has a folder. Moves what earlier runs recorded to the paths they
	 * registered: FileNames, and their logs as LogName unless LogFilePath is empty. RemoveFileNames are deleted instead.
	 * Only the newest MaxRuns runs are kept.
	 */
	void PrepareForReports(const FString& Root, const TArray<FString>& FileNames, const TArray<FString>& RemoveFileNames,
		const FString& LogFilePath, const FString& LogName, int32 MaxRuns);
}

#endif
