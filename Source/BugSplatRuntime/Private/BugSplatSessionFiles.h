// Copyright BugSplat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

// Used on iOS. Also compiled for automation tests, so the rules can be checked without a device.
#if PLATFORM_IOS || WITH_DEV_AUTOMATION_TESTS

/**
 * iOS sends a report at the launch after the crash, when a new run is already recording. So each run keeps
 * its breadcrumb and replay files in a folder named by its BugSplat session id, and a report is given only
 * what its own session left. A file that can't be shown to be the crashed run's is not attached.
 */
namespace BugSplatSessionFiles
{
	/** Saved/BugSplat/Sessions */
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
	 */
	bool LoadLog(const FString& LogFilePath, const FString& SessionId, TArray<uint8>& OutBytes);
}

#endif
