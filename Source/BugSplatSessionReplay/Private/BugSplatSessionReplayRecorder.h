// Copyright BugSplat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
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

DECLARE_LOG_CATEGORY_EXTERN(LogBugSplatSessionReplay, Log, All);

struct FBugSplatSessionReplayConfig
{
	int32 IntervalMs = 1000;
	int32 FrameCount = 20;
	int32 MaxSize = 640;
	int32 JpegQuality = 60;
};

class FBugSplatSessionReplayRecorder
{
public:
	FBugSplatSessionReplayRecorder(const FBugSplatSessionReplayConfig& InConfig, const FString& InDirectory);
	~FBugSplatSessionReplayRecorder();

	static FString GetFrameFileName(int32 Index);
	static FString GetManifestFileName();

	bool Prepare();
	bool Start();
	void Stop();

	bool IsRecording() const { return bRecording; }
	void SetPaused(bool bInPaused) { bPaused = bInPaused; }
	void StopForCrash() { bCrashing = true; }
	bool IsPaused() const { return bPaused; }

	FString GetDirectory() const;
	TArray<FString> GetReplayFiles() const;
	TArray<FString> GetReplayFilePaths() const;

private:
	struct FSlot
	{
		bool bValid = false;
		uint64 Sequence = 0;
		FDateTime Timestamp;
	};

	bool Tick(float DeltaTime);
	void OnSystemError();
	bool IsCrashing() const;

#if BUGSPLAT_UE_AT_LEAST(5, 8)
	void OnBackBufferReadyToPresent(SWindow& Window, ISlateViewportProvider& ViewportProvider);
#elif BUGSPLAT_UE_AT_LEAST(5, 5)
	void OnBackBufferReadyToPresent(SWindow& Window, const FTextureRHIRef& BackBuffer);
#else
	void OnBackBufferReadyToPresent(SWindow& Window, const FTexture2DRHIRef& BackBuffer);
#endif
	void Capture_RenderThread(SWindow& Window, FRHITexture* BackBuffer);
	void ProcessFrame(const uint8* Data, int32 RowPitchInPixels, FIntPoint SourceSize, EPixelFormat Format, FDateTime Timestamp);
	void StoreFrame(const TArray64<uint8>& Jpeg, FIntPoint FrameSize, FDateTime Timestamp);
	void WriteManifest();

	FString GetFramePath(int32 Index) const;
	FString GetManifestPath() const;
	FString ToAbsolutePath(const FString& Path) const;
	bool WriteFileAtomic(const FString& Path, const uint8* Data, int64 Size) const;

	const FBugSplatSessionReplayConfig Config;
	const FString Directory;
	IImageWrapperModule* ImageWrapperModule = nullptr;
	FTSTicker::FDelegateHandle TickerHandle;
	FDelegateHandle BackBufferHandle;
	FDelegateHandle SystemErrorHandle;

	std::atomic<bool> bRecording{ false };
	std::atomic<bool> bPaused{ false };
	std::atomic<bool> bStopping{ false };
	std::atomic<bool> bCrashing{ false };
	std::atomic<bool> bCaptureRequested{ false };
	std::atomic<bool> bMappedReleased{ false };
	std::atomic<bool> bWorkerBusy{ false };
	std::atomic<void*> TargetWindow{ nullptr };

	enum class EStage : uint8 { Idle, Copying, Mapped };
	EStage Stage_RenderThread = EStage::Idle;
	FRHIGPUTextureReadback* Readback_RenderThread = nullptr;
	FIntPoint ReadbackSize_RenderThread = FIntPoint::ZeroValue;
	EPixelFormat ReadbackFormat_RenderThread = PF_Unknown;
	FDateTime CopyTimestamp_RenderThread;
	bool bLoggedUnsupportedFormat_RenderThread = false;
	bool bLoggedHDR_RenderThread = false;

	mutable FCriticalSection SlotsLock;
	TArray<FSlot> Slots;
	int32 NextSlot = 0;
	uint64 NextSequence = 1;
	FIntPoint FrameSize = FIntPoint::ZeroValue;
};
