// Copyright BugSplat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "BugSplatReplayPauseGate.h"
#include "Containers/Ticker.h"
#include "RHI.h"
#include "RHIResources.h"
#include "Runtime/Launch/Resources/Version.h"
#include <atomic>

#define BUGSPLAT_UE_AT_LEAST(Major, Minor) (ENGINE_MAJOR_VERSION > Major || (ENGINE_MAJOR_VERSION == Major && ENGINE_MINOR_VERSION >= Minor))

class SWindow;
class FRHIGPUTextureReadback;
class IImageWrapperModule;
class ISlateViewportProvider;

DECLARE_LOG_CATEGORY_EXTERN(LogBugSplatReplay, Log, All);

struct FBugSplatReplayConfig
{
	int32 IntervalMs = 1000;
	int32 FrameCount = 20;
	int32 SlotCapacity = 96 * 1024;
	int32 MaxSize = 640;
	int32 JpegQuality = 60;
};

class FBugSplatReplayRecorder
{
public:
	FBugSplatReplayRecorder(const FBugSplatReplayConfig& InConfig, const FString& InSdkVersion);
	~FBugSplatReplayRecorder();

	static int64 GetBufferSize(const FBugSplatReplayConfig& InConfig);

	bool Start();
	void Stop();

	bool IsRecording() const { return bRecording; }
	void SetPaused(bool bInPaused);
	bool IsPaused() const { return PauseGate.IsPaused(); }
	void StopForCrash() { bCrashing = true; }

	const void* GetBuffer() const { return Buffer; }
	int64 GetBufferSize() const { return BufferSize; }

	bool EnableFile(const FString& Path, float PreserveExistingSeconds);

private:
	friend class FBugSplatReplayFileHoldTest;

	bool Tick(float DeltaTime);
	void OnSystemError();
	void OnSystemEnsure();
	bool IsCrashing() const;

#if BUGSPLAT_UE_AT_LEAST(5, 8)
	void OnBackBufferReadyToPresent(SWindow& Window, ISlateViewportProvider& ViewportProvider);
#elif BUGSPLAT_UE_AT_LEAST(5, 5)
	void OnBackBufferReadyToPresent(SWindow& Window, const FTextureRHIRef& BackBuffer);
#else
	void OnBackBufferReadyToPresent(SWindow& Window, const FTexture2DRHIRef& BackBuffer);
#endif
	void Capture_RenderThread(SWindow& Window, FRHITexture* BackBuffer);
	void ProcessFrame(const uint8* Data, int32 RowPitchInPixels, FIntPoint SourceSize, EPixelFormat Format, int64 Timestamp);
	void StoreFrame(const TArray64<uint8>& Jpeg, FIntPoint FrameSize, int64 Timestamp);
	void WriteFileSlot(uint32 Slot);
	void RestoreMovedFile();
	void RewriteStaleFile();
	bool TryLockWrites();
	bool WriteWholeFile(const FString& Path, uint32 Generation);

	const FBugSplatReplayConfig Config;
	const uint32 DataOffset;
	const int64 BufferSize;
	uint8* Buffer = nullptr;

	IImageWrapperModule* ImageWrapperModule = nullptr;
	FTSTicker::FDelegateHandle TickerHandle;
	FDelegateHandle BackBufferHandle;
	FDelegateHandle SystemErrorHandle;
	FDelegateHandle SystemEnsureHandle;
	FTSTicker::FDelegateHandle PreserveTickerHandle;

	std::atomic<bool> bRecording{ false };
	FBugSplatReplayPauseGate PauseGate;
	std::atomic<bool> bStopping{ false };
	std::atomic<bool> bCrashing{ false };
	std::atomic<bool> bCaptureRequested{ false };
	std::atomic<bool> bMappedReleased{ false };
	std::atomic<bool> bWorkerBusy{ false };
	std::atomic<int32> FileWritesPending{ 0 };
	std::atomic<uint32> FileGeneration{ 0 };
	std::atomic<void*> TargetWindow{ nullptr };

	enum class EStage : uint8 { Idle, Copying, Mapped };
	EStage Stage_RenderThread = EStage::Idle;
	FRHIGPUTextureReadback* Readback_RenderThread = nullptr;
	FIntPoint ReadbackSize_RenderThread = FIntPoint::ZeroValue;
	EPixelFormat ReadbackFormat_RenderThread = PF_Unknown;
	int64 CopyTimestamp_RenderThread = 0;
	bool bLoggedUnsupportedFormat_RenderThread = false;
	bool bLoggedHDR_RenderThread = false;

	FCriticalSection WriteLock;
	uint32 NextFrame = 1;
	FString FilePath;
	// While the engine collects the file for an ensure report, frames aren't written to it. bFileBehind is set while
	// the file lacks a frame that the buffer has. Both are guarded by WriteLock.
	static constexpr double FileHoldSeconds = 10.0;
	double FileHoldUntil = 0.0;
	bool bFileBehind = false;
};
