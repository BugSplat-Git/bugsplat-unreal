// Copyright BugSplat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

class FBugSplatReplayRecorder;

/**
 * Replay keeps the last few low frame rate JPEG screenshots in one in-memory ring buffer in the
 * BSR1 format. It only records; crash reporting code decides how the buffer gets into a report.
 * Experimental: off by default, and the settings, API and file format may change.
 */
class BUGSPLATREPLAY_API FBugSplatReplayModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

	static FBugSplatReplayModule& Get();
	static bool IsAvailable();

	/** File name the replay buffer must have in a crash report. */
	static const TCHAR* GetReplayFileName();

	/** True when replay is enabled in the project settings and the buffer has been allocated. */
	bool IsEnabled() const;

	/** True once frames are being captured. False when disabled or when this target can't capture. */
	bool IsRecording() const;

	void Pause();
	void Resume();
	bool IsPaused() const;

	/** Stop all capture and writes for the rest of the process. Call from a crash handler before it reads the buffer. Thread-safe. */
	void StopForCrash();

	/**
	 * The replay buffer. It stays at this address and is never freed while the process runs, and it is
	 * self-validating, so a crash handler can copy it raw at any moment without locking. Null when disabled.
	 */
	const void* GetReplayBuffer() const;
	int64 GetReplayBufferSize() const;

	/** Absolute path of the directory used for the replay file, when one is needed. */
	FString GetDirectory() const;

	/** Use a different directory for the replay file. Call before EnableReplayFile. Returns false if the directory can't be created. */
	bool SetDirectory(const FString& Directory);

	/**
	 * For crash handlers that can only attach files: keep one copy of the buffer on disk, named
	 * GetReplayFileName(), updated in place after every frame. Returns its absolute path, or an empty
	 * string when disabled or the file can't be written.
	 *
	 * With PreserveExistingSeconds > 0, a file left by the previous run is not touched for that long, for
	 * crash reporters that upload the previous run's attachments after the next launch; until then a crash
	 * in this run carries the previous run's file.
	 */
	FString EnableReplayFile(float PreserveExistingSeconds = 0.0f);

private:
	void OnPostEngineInit();
	void OnPreExit();

	TUniquePtr<FBugSplatReplayRecorder> Recorder;
	FString Directory;
	FDelegateHandle PostEngineInitHandle;
	FDelegateHandle PreExitHandle;
};
