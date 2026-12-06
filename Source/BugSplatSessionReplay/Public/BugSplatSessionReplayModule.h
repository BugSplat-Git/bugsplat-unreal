// Copyright BugSplat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

class FBugSplatSessionReplayRecorder;

/**
 * Session replay keeps a ring of low frame rate JPEG screenshots and a JSON manifest on disk.
 * It only records; crash reporting code decides how the files get into a report, using the
 * paths returned here.
 */
class BUGSPLATSESSIONREPLAY_API FBugSplatSessionReplayModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

	static FBugSplatSessionReplayModule& Get();
	static bool IsAvailable();

	/** True when session replay is enabled in the project settings. */
	bool IsEnabled() const;

	/** True once frames are being captured. False when disabled or when this target can't capture. */
	bool IsRecording() const;

	void Pause();
	void Resume();
	bool IsPaused() const;

	/** Stop all capture and file writes for the rest of the process. Call from a crash handler before it reads the replay files. Thread-safe. */
	void StopForCrash();

	/** Absolute path of the directory holding the frames and manifest. */
	FString GetDirectory() const;

	/**
	 * Use a different directory for the frames and manifest. Only allowed before recording starts
	 * (after engine init); call it from a module that loads earlier. Returns false if it is too late
	 * or the directory can't be created.
	 */
	bool SetDirectory(const FString& Directory);

	/** Absolute paths of the manifest and the frames it lists, oldest frame first. Empty when nothing has been recorded. */
	TArray<FString> GetReplayFiles() const;

	/**
	 * Absolute paths of every file session replay can write: the manifest followed by each ring slot.
	 * For crash handlers that register attachment paths once and read them at crash time.
	 * These files exist from module startup; slots not listed in the manifest are empty.
	 */
	TArray<FString> GetReplayFilePaths() const;

private:
	void OnPostEngineInit();
	void OnPreExit();

	TUniquePtr<FBugSplatSessionReplayRecorder> Recorder;
	FDelegateHandle PostEngineInitHandle;
	FDelegateHandle PreExitHandle;
};
