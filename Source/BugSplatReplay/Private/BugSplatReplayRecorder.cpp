// Copyright BugSplat. All Rights Reserved.

#include "BugSplatReplayRecorder.h"
#include "BugSplatSessionClock.h"

#include "Async/Async.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformFileManager.h"
#include "HAL/PlatformProcess.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/App.h"
#include "Misc/CoreDelegates.h"
#include "Misc/ScopeLock.h"
#include "Modules/ModuleManager.h"
#include "RHICommandList.h"
#include "RHIGPUReadback.h"
#include "RenderingThread.h"
#include "Rendering/SlateRenderer.h"
#include "Widgets/SWindow.h"
#if BUGSPLAT_UE_AT_LEAST(5, 8)
#include "Slate/SlateViewportProvider.h"
#endif

DEFINE_LOG_CATEGORY(LogBugSplatReplay);

namespace BugSplatReplay
{
	static bool IsSupportedFormat(EPixelFormat Format)
	{
		return Format == PF_B8G8R8A8 || Format == PF_R8G8B8A8 || Format == PF_A2B10G10R10;
	}

	static bool IsHDROutputEnabled_RenderThread()
	{
		static const TConsoleVariableData<int32>* CVar = IConsoleManager::Get().FindTConsoleVariableDataInt(TEXT("r.HDR.EnableHDROutput"));
		return CVar && CVar->GetValueOnRenderThread() != 0;
	}

	template <EPixelFormat Format>
	static FORCEINLINE void ReadPixel(const uint8* Pixel, uint32& R, uint32& G, uint32& B)
	{
		if constexpr (Format == PF_B8G8R8A8)
		{
			B += Pixel[0]; G += Pixel[1]; R += Pixel[2];
		}
		else if constexpr (Format == PF_R8G8B8A8)
		{
			R += Pixel[0]; G += Pixel[1]; B += Pixel[2];
		}
		else
		{
			const uint32 Value = *reinterpret_cast<const uint32*>(Pixel);
			R += (Value & 0x3FF) >> 2;
			G += ((Value >> 10) & 0x3FF) >> 2;
			B += ((Value >> 20) & 0x3FF) >> 2;
		}
	}

	template <EPixelFormat Format>
	static void Downscale(const uint8* Data, int32 RowPitchInPixels, FIntPoint SourceSize, FIntPoint TargetSize, TArray<FColor>& OutPixels)
	{
		OutPixels.SetNumUninitialized(TargetSize.X * TargetSize.Y);
		const int64 RowPitchInBytes = int64(RowPitchInPixels) * 4;

		for (int32 Y = 0; Y < TargetSize.Y; ++Y)
		{
			const int32 Y0 = int32(int64(Y) * SourceSize.Y / TargetSize.Y);
			const int32 Y1 = FMath::Max(Y0 + 1, int32(int64(Y + 1) * SourceSize.Y / TargetSize.Y));

			for (int32 X = 0; X < TargetSize.X; ++X)
			{
				const int32 X0 = int32(int64(X) * SourceSize.X / TargetSize.X);
				const int32 X1 = FMath::Max(X0 + 1, int32(int64(X + 1) * SourceSize.X / TargetSize.X));

				uint32 R = 0, G = 0, B = 0;
				for (int32 SourceY = Y0; SourceY < Y1; ++SourceY)
				{
					const uint8* Row = Data + SourceY * RowPitchInBytes;
					for (int32 SourceX = X0; SourceX < X1; ++SourceX)
					{
						ReadPixel<Format>(Row + SourceX * 4, R, G, B);
					}
				}

				const uint32 Count = uint32((Y1 - Y0) * (X1 - X0));
				OutPixels[Y * TargetSize.X + X] = FColor(uint8(R / Count), uint8(G / Count), uint8(B / Count), 255);
			}
		}
	}
}

namespace BugSplatReplay
{
	// Built at compile time, so recorders and their worker threads only ever read it.
	struct FCrc32Table
	{
		uint32 Values[256];

		constexpr FCrc32Table()
			: Values()
		{
			for (uint32 Index = 0; Index < 256; ++Index)
			{
				uint32 Value = Index;
				for (int32 Bit = 0; Bit < 8; ++Bit)
				{
					Value = (Value & 1) ? (0xEDB88320u ^ (Value >> 1)) : (Value >> 1);
				}
				Values[Index] = Value;
			}
		}
	};

	static constexpr FCrc32Table Crc32Table;
	static_assert(Crc32Table.Values[1] == 0x77073096u && Crc32Table.Values[255] == 0x2D02EF8Du, "The CRC-32 table has the wrong values");

	// Continues Crc, a previous result (0 to start), over more bytes.
	static uint32 Crc32Update(uint32 Crc, const uint8* Data, int64 Length)
	{
		Crc ^= 0xFFFFFFFFu;
		for (int64 Index = 0; Index < Length; ++Index)
		{
			Crc = Crc32Table.Values[(Crc ^ Data[Index]) & 0xFF] ^ (Crc >> 8);
		}
		return Crc ^ 0xFFFFFFFFu;
	}

	static uint32 Crc32(const uint8* Data, int64 Length)
	{
		return Crc32Update(0, Data, Length);
	}

	template <typename T>
	static FORCEINLINE void Put(uint8* Base, uint32 Offset, T Value)
	{
		FMemory::Memcpy(Base + Offset, &Value, sizeof(T));
	}

	template <typename T>
	static FORCEINLINE T Get(const uint8* Base, uint32 Offset)
	{
		T Value;
		FMemory::Memcpy(&Value, Base + Offset, sizeof(T));
		return Value;
	}

	constexpr uint32 HeaderSize = 128;
	constexpr uint32 EntrySize = 32;

	static uint32 DataOffset(uint32 SlotCount)
	{
		return Align(HeaderSize + EntrySize * SlotCount, 4096u);
	}
}

int64 FBugSplatReplayRecorder::GetBufferSize(const FBugSplatReplayConfig& InConfig)
{
	return int64(BugSplatReplay::DataOffset(InConfig.FrameCount)) + int64(InConfig.FrameCount) * InConfig.SlotCapacity;
}

FBugSplatReplayRecorder::FBugSplatReplayRecorder(const FBugSplatReplayConfig& InConfig, const FString& InSdkVersion)
	: Config(InConfig)
	, DataOffset(BugSplatReplay::DataOffset(InConfig.FrameCount))
	, BufferSize(GetBufferSize(InConfig))
{
	using namespace BugSplatReplay;

	// Crash handlers read this memory raw at any time, so it is never moved or freed.
	Buffer = static_cast<uint8*>(FMemory::Malloc(BufferSize, 4096));
	FMemory::Memzero(Buffer, BufferSize);

	FMemory::Memcpy(Buffer, "BSREPLAY", 8);
	Put<uint16>(Buffer, 8, 1);
	Put<uint16>(Buffer, 10, 0);
	Put<uint32>(Buffer, 12, HeaderSize);
	Put<uint32>(Buffer, 16, Config.FrameCount);
	Put<uint32>(Buffer, 20, Config.SlotCapacity);
	Put<uint32>(Buffer, 24, HeaderSize);
	Put<uint32>(Buffer, 28, EntrySize);
	Put<uint32>(Buffer, 32, DataOffset);
	Put<uint32>(Buffer, 36, uint32(BufferSize));
	Put<uint32>(Buffer, 40, 1);
	Put<uint32>(Buffer, 44, Config.IntervalMs);
	Put<uint16>(Buffer, 48, uint16(Config.MaxSize));
	Put<uint16>(Buffer, 50, uint16(Config.MaxSize));
	Put<uint32>(Buffer, 52, 0);
	Put<int64>(Buffer, 56, FBugSplatSessionClock::GetSessionStart());
	FMemory::Memcpy(Buffer + 64, "unreal", 6);
	const FTCHARToUTF8 Version(*InSdkVersion);
	FMemory::Memcpy(Buffer + 80, Version.Get(), FMath::Min(Version.Length(), 15));
	FBugSplatSessionClock::GetSessionId(Buffer + 96);
	Put<uint32>(Buffer, 124, Crc32(Buffer, 124));
}

FBugSplatReplayRecorder::~FBugSplatReplayRecorder()
{
	if (PreserveTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(PreserveTickerHandle);
	}
	Stop();

	while (FileWritesPending.load() > 0)
	{
		FPlatformProcess::Sleep(0.001f);
	}
}

bool FBugSplatReplayRecorder::EnableFile(const FString& Path, float PreserveExistingSeconds)
{
	// A later call replaces a pending delayed write, so the destructor never misses a ticker holding this.
	if (PreserveTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(PreserveTickerHandle);
		PreserveTickerHandle.Reset();
	}

	// A delayed write that has already been queued can't be removed, so it is skipped once a later call supersedes it.
	const uint32 Generation = ++FileGeneration;

	if (PreserveExistingSeconds > 0.0f && FPlatformFileManager::Get().GetPlatformFile().FileExists(*Path))
	{
		PreserveTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateLambda([this, Path, Generation](float)
			{
				PreserveTickerHandle.Reset();
				// Up to 16 MiB, so it is written off the game thread; WriteLock keeps it in order with slot writes.
				++FileWritesPending;
				AsyncTask(ENamedThreads::AnyBackgroundThreadNormalTask, [this, Path, Generation]()
				{
					WriteWholeFile(Path, Generation);
					--FileWritesPending;
				});
				return false;
			}),
			PreserveExistingSeconds);
		return true;
	}

	return WriteWholeFile(Path, Generation);
}

bool FBugSplatReplayRecorder::WriteWholeFile(const FString& Path, uint32 Generation)
{
	FScopeLock Lock(&WriteLock);
	if (IsCrashing() || Generation != FileGeneration)
	{
		return false;
	}

	TUniquePtr<IFileHandle> File(FPlatformFileManager::Get().GetPlatformFile().OpenWrite(*Path, false, false));
	if (!File || !File->Write(Buffer, BufferSize))
	{
		return false;
	}
	FilePath = Path;
	return true;
}

bool FBugSplatReplayRecorder::Start()
{
	if (bRecording)
	{
		return true;
	}

	if (GIsEditor || !FApp::CanEverRender() || !FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer())
	{
		UE_LOG(LogBugSplatReplay, Log, TEXT("Replay is not recording: no game window is rendered in this process"));
		return false;
	}

	ImageWrapperModule = FModuleManager::LoadModulePtr<IImageWrapperModule>(FName("ImageWrapper"));
	if (!ImageWrapperModule || !ImageWrapperModule->CreateImageWrapper(EImageFormat::JPEG).IsValid())
	{
		UE_LOG(LogBugSplatReplay, Log, TEXT("Replay is not recording: JPEG encoding is not available"));
		return false;
	}

	bStopping = false;
	SystemErrorHandle = FCoreDelegates::OnHandleSystemError.AddRaw(this, &FBugSplatReplayRecorder::OnSystemError);
#if PLATFORM_WINDOWS
	// Windows crash reporting is the one that moves the replay file into ensure reports.
	SystemEnsureHandle = FCoreDelegates::OnHandleSystemEnsure.AddRaw(this, &FBugSplatReplayRecorder::OnSystemEnsure);
#endif
	BackBufferHandle = FSlateApplication::Get().GetRenderer()->OnBackBufferReadyToPresent().AddRaw(this, &FBugSplatReplayRecorder::OnBackBufferReadyToPresent);
	TickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateRaw(this, &FBugSplatReplayRecorder::Tick),
		Config.IntervalMs / 1000.0f);
	bRecording = true;

	UE_LOG(LogBugSplatReplay, Log, TEXT("Replay recording %d frames every %d ms"), Config.FrameCount, Config.IntervalMs);
	return true;
}

void FBugSplatReplayRecorder::Stop()
{
	if (!bRecording)
	{
		return;
	}

	bRecording = false;
	bStopping = true;

	FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
	TickerHandle.Reset();
	FCoreDelegates::OnHandleSystemError.Remove(SystemErrorHandle);
	SystemErrorHandle.Reset();
	FCoreDelegates::OnHandleSystemEnsure.Remove(SystemEnsureHandle);
	SystemEnsureHandle.Reset();

	if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
	{
		FSlateApplication::Get().GetRenderer()->OnBackBufferReadyToPresent().Remove(BackBufferHandle);
	}
	BackBufferHandle.Reset();

	FlushRenderingCommands();

	// The worker reads the mapped readback and this object, so both are released only once it has finished.
	while (bWorkerBusy)
	{
		FPlatformProcess::Sleep(0.001f);
	}

	ENQUEUE_RENDER_COMMAND(BugSplatReplayRelease)(
		[this](FRHICommandListImmediate& RHICmdList)
		{
			if (Readback_RenderThread)
			{
				if (Stage_RenderThread == EStage::Mapped)
				{
					Readback_RenderThread->Unlock();
				}
				delete Readback_RenderThread;
				Readback_RenderThread = nullptr;
			}
			Stage_RenderThread = EStage::Idle;
		});
	FlushRenderingCommands();
}

void FBugSplatReplayRecorder::SetPaused(bool bInPaused)
{
	if (bInPaused)
	{
		PauseGate.Pause();
		bCaptureRequested = false;
		return;
	}

	const uint32 Ticket = PauseGate.BeginResume();
	if (!bRecording)
	{
		PauseGate.FinishResume(Ticket);
		return;
	}

	// Frames queued while paused are still ahead of this command in the render queue, so none of them is captured.
	// A pause or resume called before the command runs makes its ticket stale, and the command then changes nothing.
	ENQUEUE_RENDER_COMMAND(BugSplatReplayResume)(
		[this, Ticket](FRHICommandListImmediate& RHICmdList)
		{
			PauseGate.FinishResume(Ticket);
		});
}

void FBugSplatReplayRecorder::OnSystemError()
{
	bCrashing = true;
	RestoreMovedFile();
}

// The engine is about to move the file into an ensure report, so the file is brought up to date first. A frame
// written while the engine moves the file would hold it open and make the move fail, so frames then stay out of
// the file until it is gone or FileHoldSeconds have passed.
void FBugSplatReplayRecorder::OnSystemEnsure()
{
	// Taking the lock also lets a write that is in progress finish and close the file.
	if (!TryLockWrites())
	{
		return;
	}

	if (!FilePath.IsEmpty())
	{
		RewriteStaleFile();
		// After a failed write, frames keep trying to bring the file up to date instead.
		if (!bFileBehind)
		{
			FileHoldUntil = FPlatformTime::Seconds() + FileHoldSeconds;
		}
	}
	WriteLock.Unlock();
}

// An ensure report takes the file with it, and no new frame recreates it while replay is paused or can't capture.
// Frames kept out of the file while the engine collected it for an ensure report are written here as well.
void FBugSplatReplayRecorder::RestoreMovedFile()
{
	if (!TryLockWrites())
	{
		return;
	}

	if (!FilePath.IsEmpty())
	{
		RewriteStaleFile();
	}
	WriteLock.Unlock();
}

// Writes the whole buffer when the file is missing or lacks a frame. Call with WriteLock held.
void FBugSplatReplayRecorder::RewriteStaleFile()
{
	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
	if (bFileBehind || PlatformFile.FileSize(*FilePath) != BufferSize)
	{
		TUniquePtr<IFileHandle> File(PlatformFile.OpenWrite(*FilePath, false, false));
		bFileBehind = !File || !File->Write(Buffer, BufferSize);
	}
}

// Waits at most half a second, because the thread that holds the lock may be the one that crashed.
bool FBugSplatReplayRecorder::TryLockWrites()
{
	const double WaitUntil = FPlatformTime::Seconds() + 0.5;
	while (!WriteLock.TryLock())
	{
		if (FPlatformTime::Seconds() > WaitUntil)
		{
			return false;
		}
		FPlatformProcess::Sleep(0.001f);
	}
	return true;
}

bool FBugSplatReplayRecorder::IsCrashing() const
{
	return bCrashing || GIsCriticalError;
}

bool FBugSplatReplayRecorder::Tick(float DeltaTime)
{
	if (PauseGate.IsPaused() || IsCrashing())
	{
		return true;
	}

	void* Window = nullptr;
	if (GEngine && GEngine->GameViewport)
	{
		Window = GEngine->GameViewport->GetWindow().Get();
	}

	TargetWindow = Window;
	if (Window)
	{
		bCaptureRequested = true;
	}

	return true;
}

#if BUGSPLAT_UE_AT_LEAST(5, 8)
void FBugSplatReplayRecorder::OnBackBufferReadyToPresent(SWindow& Window, ISlateViewportProvider& ViewportProvider)
{
	Capture_RenderThread(Window, ViewportProvider.GetBackBufferResource());
}
#elif BUGSPLAT_UE_AT_LEAST(5, 5)
void FBugSplatReplayRecorder::OnBackBufferReadyToPresent(SWindow& Window, const FTextureRHIRef& BackBuffer)
{
	Capture_RenderThread(Window, BackBuffer.GetReference());
}
#else
void FBugSplatReplayRecorder::OnBackBufferReadyToPresent(SWindow& Window, const FTexture2DRHIRef& BackBuffer)
{
	Capture_RenderThread(Window, BackBuffer.GetReference());
}
#endif

void FBugSplatReplayRecorder::Capture_RenderThread(SWindow& Window, FRHITexture* BackBuffer)
{
	if (bStopping || &Window != TargetWindow.load())
	{
		return;
	}

	FRHICommandListImmediate& RHICmdList = FRHICommandListExecutor::GetImmediateCommandList();

	if (Stage_RenderThread == EStage::Mapped)
	{
		if (!bMappedReleased)
		{
			return;
		}
		Readback_RenderThread->Unlock();
		Stage_RenderThread = EStage::Idle;
	}

	if (Stage_RenderThread == EStage::Copying)
	{
		// Locking before the fence has signalled would flush the RHI thread and wait on the GPU.
		if (!Readback_RenderThread->IsReady())
		{
			return;
		}

		int32 RowPitchInPixels = 0;
		int32 BufferHeight = 0;
		const uint8* Data = static_cast<const uint8*>(Readback_RenderThread->Lock(RowPitchInPixels, &BufferHeight));
		if (!Data || RowPitchInPixels < ReadbackSize_RenderThread.X)
		{
			if (Data)
			{
				Readback_RenderThread->Unlock();
			}
			Stage_RenderThread = EStage::Idle;
			return;
		}

		Stage_RenderThread = EStage::Mapped;
		bMappedReleased = false;
		bWorkerBusy = true;

		AsyncTask(ENamedThreads::AnyBackgroundThreadNormalTask,
			[this, Data, RowPitchInPixels, Size = ReadbackSize_RenderThread, Format = ReadbackFormat_RenderThread, Timestamp = CopyTimestamp_RenderThread]()
			{
				ProcessFrame(Data, RowPitchInPixels, Size, Format, Timestamp);
				bWorkerBusy = false;
			});
		return;
	}

	// A capture only starts while the gate is open. A pause that lands after this line finds the copy of this frame
	// already decided, and this frame is one the game submitted before it paused.
	if (bWorkerBusy || IsCrashing() || !BackBuffer || !PauseGate.TakeRequest(bCaptureRequested))
	{
		return;
	}

	if (BugSplatReplay::IsHDROutputEnabled_RenderThread())
	{
		if (!bLoggedHDR_RenderThread)
		{
			bLoggedHDR_RenderThread = true;
			UE_LOG(LogBugSplatReplay, Log, TEXT("Replay does not capture while HDR output is enabled"));
		}
		return;
	}

	const FIntVector Size = BackBuffer->GetSizeXYZ();
	const EPixelFormat Format = BackBuffer->GetFormat();
	if (!BugSplatReplay::IsSupportedFormat(Format) || Size.X <= 0 || Size.Y <= 0)
	{
		if (!bLoggedUnsupportedFormat_RenderThread)
		{
			bLoggedUnsupportedFormat_RenderThread = true;
			UE_LOG(LogBugSplatReplay, Log, TEXT("Replay is not recording: back buffer format %s is not supported"), GetPixelFormatString(Format));
		}
		return;
	}

	if (!Readback_RenderThread || ReadbackSize_RenderThread != FIntPoint(Size.X, Size.Y) || ReadbackFormat_RenderThread != Format)
	{
		delete Readback_RenderThread;
		Readback_RenderThread = new FRHIGPUTextureReadback(TEXT("BugSplatReplay"));
		ReadbackSize_RenderThread = FIntPoint(Size.X, Size.Y);
		ReadbackFormat_RenderThread = Format;
	}

#if BUGSPLAT_UE_AT_LEAST(5, 5)
	const ERHIAccess BackBufferAccess = ERHIAccess::Present;
#else
	const ERHIAccess BackBufferAccess = ERHIAccess::SRVGraphics;
#endif

	RHICmdList.Transition(FRHITransitionInfo(BackBuffer, ERHIAccess::Unknown, ERHIAccess::CopySrc));
	Readback_RenderThread->EnqueueCopy(RHICmdList, BackBuffer);
	RHICmdList.Transition(FRHITransitionInfo(BackBuffer, ERHIAccess::CopySrc, BackBufferAccess));

	CopyTimestamp_RenderThread = FBugSplatSessionClock::Now();
	Stage_RenderThread = EStage::Copying;
}

void FBugSplatReplayRecorder::ProcessFrame(const uint8* Data, int32 RowPitchInPixels, FIntPoint SourceSize, EPixelFormat Format, int64 Timestamp)
{
	const int32 LongEdge = FMath::Max(SourceSize.X, SourceSize.Y);
	FIntPoint TargetSize = SourceSize;
	if (LongEdge > Config.MaxSize)
	{
		TargetSize.X = FMath::Max(1, FMath::RoundToInt(float(SourceSize.X) * Config.MaxSize / LongEdge));
		TargetSize.Y = FMath::Max(1, FMath::RoundToInt(float(SourceSize.Y) * Config.MaxSize / LongEdge));
	}

	TArray<FColor> Pixels;
	switch (Format)
	{
	case PF_B8G8R8A8:
		BugSplatReplay::Downscale<PF_B8G8R8A8>(Data, RowPitchInPixels, SourceSize, TargetSize, Pixels);
		break;
	case PF_R8G8B8A8:
		BugSplatReplay::Downscale<PF_R8G8B8A8>(Data, RowPitchInPixels, SourceSize, TargetSize, Pixels);
		break;
	default:
		BugSplatReplay::Downscale<PF_A2B10G10R10>(Data, RowPitchInPixels, SourceSize, TargetSize, Pixels);
		break;
	}
	bMappedReleased = true;

	TSharedPtr<IImageWrapper> ImageWrapper = ImageWrapperModule->CreateImageWrapper(EImageFormat::JPEG);
	if (!ImageWrapper.IsValid() || !ImageWrapper->SetRaw(Pixels.GetData(), int64(Pixels.Num()) * sizeof(FColor), TargetSize.X, TargetSize.Y, ERGBFormat::BGRA, 8))
	{
		return;
	}

	TArray64<uint8> Jpeg = ImageWrapper->GetCompressed(Config.JpegQuality);
	if (Jpeg.Num() > Config.SlotCapacity && ImageWrapper->SetRaw(Pixels.GetData(), int64(Pixels.Num()) * sizeof(FColor), TargetSize.X, TargetSize.Y, ERGBFormat::BGRA, 8))
	{
		Jpeg = ImageWrapper->GetCompressed(FMath::Max(1, Config.JpegQuality / 2));
	}

	if (Jpeg.Num() > 0 && Jpeg.Num() <= Config.SlotCapacity && !bStopping)
	{
		StoreFrame(Jpeg, TargetSize, Timestamp);
	}
}

void FBugSplatReplayRecorder::StoreFrame(const TArray64<uint8>& Jpeg, FIntPoint FrameSize, int64 Timestamp)
{
	using namespace BugSplatReplay;

	FScopeLock Lock(&WriteLock);
	if (IsCrashing())
	{
		return;
	}

	// The committed sequence NextFrame * 2 must stay above zero, so frame numbers stop at 2^31 - 1.
	if (NextFrame > 0x7FFFFFFFu)
	{
		return;
	}

	const uint32 Length = uint32(Jpeg.Num());
	const uint32 Slot = uint32((NextFrame - 1) % Config.FrameCount);
	uint8* Entry = Buffer + HeaderSize + EntrySize * Slot;
	uint8* Payload = Buffer + DataOffset + uint64(Slot) * Config.SlotCapacity;
	volatile int32* Seq = reinterpret_cast<volatile int32*>(Entry);
	const uint32 OldLength = FMath::Min(Get<uint32>(Entry, 4), uint32(Config.SlotCapacity));

	// The entry as it reads once committed. Its CRC covers bytes 0..7 (the even seq and the length),
	// bytes 12..31 and the payload, so a copy pairing the old seq with the new frame fails it.
	uint8 Next[EntrySize];
	FMemory::Memzero(Next, sizeof(Next));
	Put<uint32>(Next, 0, NextFrame * 2);
	Put<uint32>(Next, 4, Length);
	Put<uint16>(Next, 12, uint16(FrameSize.X));
	Put<uint16>(Next, 14, uint16(FrameSize.Y));
	Put<int64>(Next, 16, Timestamp);
	uint32 Crc = Crc32(Next, 8);
	Crc = Crc32Update(Crc, Next + 12, EntrySize - 12);
	Put<uint32>(Next, 8, Crc32Update(Crc, Jpeg.GetData(), Length));

	FPlatformAtomics::InterlockedExchange(Seq, int32(NextFrame * 2 - 1));
	FPlatformMisc::MemoryBarrier();

	FMemory::Memcpy(Payload, Jpeg.GetData(), Length);
	if (OldLength > Length)
	{
		FMemory::Memzero(Payload + Length, OldLength - Length);
	}

	FMemory::Memcpy(Entry + 4, Next + 4, EntrySize - 4);

	FPlatformMisc::MemoryBarrier();
	FPlatformAtomics::InterlockedExchange(Seq, int32(NextFrame * 2));
	++NextFrame;

	if (!FilePath.IsEmpty())
	{
		WriteFileSlot(Slot);
	}
}

void FBugSplatReplayRecorder::WriteFileSlot(uint32 Slot)
{
	using namespace BugSplatReplay;

	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();

	// A crash handler that moves the file into a non-fatal report leaves nothing to update in place.
	const bool bMoved = PlatformFile.FileSize(*FilePath) != BufferSize;

	// The engine hasn't taken the file for its ensure report yet, so this frame waits. See OnSystemEnsure.
	if (!bMoved && FPlatformTime::Seconds() < FileHoldUntil)
	{
		bFileBehind = true;
		return;
	}

	// The engine has taken the file, or has had time to, so the wait is over either way.
	FileHoldUntil = 0.0;
	if (bMoved || bFileBehind)
	{
		RewriteStaleFile();
		return;
	}

	// A frame that doesn't reach the file is written with the next one.
	bFileBehind = true;
	TUniquePtr<IFileHandle> File(PlatformFile.OpenWrite(*FilePath, true, false));
	if (!File)
	{
		return;
	}

	// The file can be moved away after the size check, and opening it then creates a new, empty one.
	if (File->Size() != BufferSize)
	{
		bFileBehind = !File->Write(Buffer, BufferSize);
		return;
	}

	const int64 PayloadOffset = int64(DataOffset) + int64(Slot) * Config.SlotCapacity;
	const int64 EntryOffset = HeaderSize + EntrySize * Slot;
	bFileBehind = !(File->Seek(PayloadOffset) && File->Write(Buffer + PayloadOffset, Config.SlotCapacity)
		&& File->Seek(EntryOffset) && File->Write(Buffer + EntryOffset, EntrySize));
}
