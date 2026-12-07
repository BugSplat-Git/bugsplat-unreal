// Copyright BugSplat. All Rights Reserved.

#include "BugSplatSessionReplayRecorder.h"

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

DEFINE_LOG_CATEGORY(LogBugSplatSessionReplay);

namespace BugSplatSessionReplay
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

namespace BugSplatSessionReplay
{
	static uint32 Crc32Table[256];

	static void InitCrc32()
	{
		for (uint32 Index = 0; Index < 256; ++Index)
		{
			uint32 Value = Index;
			for (int32 Bit = 0; Bit < 8; ++Bit)
			{
				Value = (Value & 1) ? (0xEDB88320u ^ (Value >> 1)) : (Value >> 1);
			}
			Crc32Table[Index] = Value;
		}
	}

	static uint32 Crc32(const uint8* Data, int64 Length)
	{
		uint32 Crc = 0xFFFFFFFFu;
		for (int64 Index = 0; Index < Length; ++Index)
		{
			Crc = Crc32Table[(Crc ^ Data[Index]) & 0xFF] ^ (Crc >> 8);
		}
		return Crc ^ 0xFFFFFFFFu;
	}

	static int64 ToUnixMicroseconds(const FDateTime& Time)
	{
		return (Time.GetTicks() - FDateTime(1970, 1, 1).GetTicks()) / ETimespan::TicksPerMicrosecond;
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

int64 FBugSplatSessionReplayRecorder::GetBufferSize(const FBugSplatSessionReplayConfig& InConfig)
{
	return int64(BugSplatSessionReplay::DataOffset(InConfig.FrameCount)) + int64(InConfig.FrameCount) * InConfig.SlotCapacity;
}

FBugSplatSessionReplayRecorder::FBugSplatSessionReplayRecorder(const FBugSplatSessionReplayConfig& InConfig, const FString& InSdkVersion)
	: Config(InConfig)
	, DataOffset(BugSplatSessionReplay::DataOffset(InConfig.FrameCount))
	, BufferSize(GetBufferSize(InConfig))
{
	using namespace BugSplatSessionReplay;

	InitCrc32();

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
	Put<int64>(Buffer, 56, ToUnixMicroseconds(FDateTime::UtcNow()));
	FMemory::Memcpy(Buffer + 64, "unreal", 6);
	const FTCHARToUTF8 Version(*InSdkVersion);
	FMemory::Memcpy(Buffer + 80, Version.Get(), FMath::Min(Version.Length(), 15));
	const FGuid SessionId = FApp::GetSessionId();
	Put<uint32>(Buffer, 96, SessionId.A);
	Put<uint32>(Buffer, 100, SessionId.B);
	Put<uint32>(Buffer, 104, SessionId.C);
	Put<uint32>(Buffer, 108, SessionId.D);
	Put<uint32>(Buffer, 124, Crc32(Buffer, 124));
}

FBugSplatSessionReplayRecorder::~FBugSplatSessionReplayRecorder()
{
	if (PreserveTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(PreserveTickerHandle);
	}
	Stop();
}

bool FBugSplatSessionReplayRecorder::EnableFile(const FString& Path, float PreserveExistingSeconds)
{
	if (PreserveExistingSeconds > 0.0f && FPlatformFileManager::Get().GetPlatformFile().FileExists(*Path))
	{
		PreserveTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateLambda([this, Path](float)
			{
				PreserveTickerHandle.Reset();
				WriteWholeFile(Path);
				return false;
			}),
			PreserveExistingSeconds);
		return true;
	}

	return WriteWholeFile(Path);
}

bool FBugSplatSessionReplayRecorder::WriteWholeFile(const FString& Path)
{
	FScopeLock Lock(&WriteLock);
	if (IsCrashing())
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

bool FBugSplatSessionReplayRecorder::Start()
{
	if (bRecording)
	{
		return true;
	}

	if (GIsEditor || !FApp::CanEverRender() || !FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer())
	{
		UE_LOG(LogBugSplatSessionReplay, Log, TEXT("Session replay is not recording: no game window is rendered in this process"));
		return false;
	}

	ImageWrapperModule = FModuleManager::LoadModulePtr<IImageWrapperModule>(FName("ImageWrapper"));
	if (!ImageWrapperModule || !ImageWrapperModule->CreateImageWrapper(EImageFormat::JPEG).IsValid())
	{
		UE_LOG(LogBugSplatSessionReplay, Log, TEXT("Session replay is not recording: JPEG encoding is not available"));
		return false;
	}

	bStopping = false;
	SystemErrorHandle = FCoreDelegates::OnHandleSystemError.AddRaw(this, &FBugSplatSessionReplayRecorder::OnSystemError);
	BackBufferHandle = FSlateApplication::Get().GetRenderer()->OnBackBufferReadyToPresent().AddRaw(this, &FBugSplatSessionReplayRecorder::OnBackBufferReadyToPresent);
	TickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateRaw(this, &FBugSplatSessionReplayRecorder::Tick),
		Config.IntervalMs / 1000.0f);
	bRecording = true;

	UE_LOG(LogBugSplatSessionReplay, Log, TEXT("Session replay recording %d frames every %d ms"), Config.FrameCount, Config.IntervalMs);
	return true;
}

void FBugSplatSessionReplayRecorder::Stop()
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

	if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
	{
		FSlateApplication::Get().GetRenderer()->OnBackBufferReadyToPresent().Remove(BackBufferHandle);
	}
	BackBufferHandle.Reset();

	FlushRenderingCommands();

	const double WaitUntil = FPlatformTime::Seconds() + 5.0;
	while (bWorkerBusy && FPlatformTime::Seconds() < WaitUntil)
	{
		FPlatformProcess::Sleep(0.001f);
	}

	ENQUEUE_RENDER_COMMAND(BugSplatSessionReplayRelease)(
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

void FBugSplatSessionReplayRecorder::OnSystemError()
{
	bCrashing = true;
}

bool FBugSplatSessionReplayRecorder::IsCrashing() const
{
	return bCrashing || GIsCriticalError;
}

bool FBugSplatSessionReplayRecorder::Tick(float DeltaTime)
{
	if (bPaused || IsCrashing())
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
void FBugSplatSessionReplayRecorder::OnBackBufferReadyToPresent(SWindow& Window, ISlateViewportProvider& ViewportProvider)
{
	Capture_RenderThread(Window, ViewportProvider.GetBackBufferResource());
}
#elif BUGSPLAT_UE_AT_LEAST(5, 5)
void FBugSplatSessionReplayRecorder::OnBackBufferReadyToPresent(SWindow& Window, const FTextureRHIRef& BackBuffer)
{
	Capture_RenderThread(Window, BackBuffer.GetReference());
}
#else
void FBugSplatSessionReplayRecorder::OnBackBufferReadyToPresent(SWindow& Window, const FTexture2DRHIRef& BackBuffer)
{
	Capture_RenderThread(Window, BackBuffer.GetReference());
}
#endif

void FBugSplatSessionReplayRecorder::Capture_RenderThread(SWindow& Window, FRHITexture* BackBuffer)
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

	if (bWorkerBusy || bPaused || IsCrashing() || !BackBuffer || !bCaptureRequested.exchange(false))
	{
		return;
	}

	if (BugSplatSessionReplay::IsHDROutputEnabled_RenderThread())
	{
		if (!bLoggedHDR_RenderThread)
		{
			bLoggedHDR_RenderThread = true;
			UE_LOG(LogBugSplatSessionReplay, Log, TEXT("Session replay does not capture while HDR output is enabled"));
		}
		return;
	}

	const FIntVector Size = BackBuffer->GetSizeXYZ();
	const EPixelFormat Format = BackBuffer->GetFormat();
	if (!BugSplatSessionReplay::IsSupportedFormat(Format) || Size.X <= 0 || Size.Y <= 0)
	{
		if (!bLoggedUnsupportedFormat_RenderThread)
		{
			bLoggedUnsupportedFormat_RenderThread = true;
			UE_LOG(LogBugSplatSessionReplay, Log, TEXT("Session replay is not recording: back buffer format %s is not supported"), GetPixelFormatString(Format));
		}
		return;
	}

	if (!Readback_RenderThread || ReadbackSize_RenderThread != FIntPoint(Size.X, Size.Y) || ReadbackFormat_RenderThread != Format)
	{
		delete Readback_RenderThread;
		Readback_RenderThread = new FRHIGPUTextureReadback(TEXT("BugSplatSessionReplay"));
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

	CopyTimestamp_RenderThread = FDateTime::UtcNow();
	Stage_RenderThread = EStage::Copying;
}

void FBugSplatSessionReplayRecorder::ProcessFrame(const uint8* Data, int32 RowPitchInPixels, FIntPoint SourceSize, EPixelFormat Format, FDateTime Timestamp)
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
		BugSplatSessionReplay::Downscale<PF_B8G8R8A8>(Data, RowPitchInPixels, SourceSize, TargetSize, Pixels);
		break;
	case PF_R8G8B8A8:
		BugSplatSessionReplay::Downscale<PF_R8G8B8A8>(Data, RowPitchInPixels, SourceSize, TargetSize, Pixels);
		break;
	default:
		BugSplatSessionReplay::Downscale<PF_A2B10G10R10>(Data, RowPitchInPixels, SourceSize, TargetSize, Pixels);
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
		Jpeg = ImageWrapper->GetCompressed(FMath::Max(10, Config.JpegQuality / 2));
	}

	if (Jpeg.Num() > 0 && Jpeg.Num() <= Config.SlotCapacity && !bStopping)
	{
		StoreFrame(Jpeg, TargetSize, Timestamp);
	}
}

void FBugSplatSessionReplayRecorder::StoreFrame(const TArray64<uint8>& Jpeg, FIntPoint FrameSize, FDateTime Timestamp)
{
	using namespace BugSplatSessionReplay;

	FScopeLock Lock(&WriteLock);
	if (IsCrashing())
	{
		return;
	}

	const uint32 Length = uint32(Jpeg.Num());
	const uint32 Slot = uint32((NextFrame - 1) % Config.FrameCount);
	uint8* Entry = Buffer + HeaderSize + EntrySize * Slot;
	uint8* Payload = Buffer + DataOffset + uint64(Slot) * Config.SlotCapacity;
	volatile int32* Seq = reinterpret_cast<volatile int32*>(Entry);
	const uint32 OldLength = FMath::Min(Get<uint32>(Entry, 4), uint32(Config.SlotCapacity));

	FPlatformAtomics::InterlockedExchange(Seq, int32(NextFrame * 2 - 1));
	FPlatformMisc::MemoryBarrier();

	FMemory::Memcpy(Payload, Jpeg.GetData(), Length);
	if (OldLength > Length)
	{
		FMemory::Memzero(Payload + Length, OldLength - Length);
	}

	Put<uint32>(Entry, 4, Length);
	Put<uint32>(Entry, 8, Crc32(Payload, Length));
	Put<uint16>(Entry, 12, uint16(FrameSize.X));
	Put<uint16>(Entry, 14, uint16(FrameSize.Y));
	Put<int64>(Entry, 16, ToUnixMicroseconds(Timestamp));

	FPlatformMisc::MemoryBarrier();
	FPlatformAtomics::InterlockedExchange(Seq, int32(NextFrame * 2));
	++NextFrame;

	if (!FilePath.IsEmpty())
	{
		WriteFileSlot(Slot);
	}
}

void FBugSplatSessionReplayRecorder::WriteFileSlot(uint32 Slot)
{
	using namespace BugSplatSessionReplay;

	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();

	// A crash handler that moves the file into a non-fatal report leaves nothing to update in place.
	if (PlatformFile.FileSize(*FilePath) != BufferSize)
	{
		TUniquePtr<IFileHandle> File(PlatformFile.OpenWrite(*FilePath, false, false));
		if (File)
		{
			File->Write(Buffer, BufferSize);
		}
		return;
	}

	TUniquePtr<IFileHandle> File(PlatformFile.OpenWrite(*FilePath, true, false));
	if (!File)
	{
		return;
	}

	const int64 PayloadOffset = int64(DataOffset) + int64(Slot) * Config.SlotCapacity;
	const int64 EntryOffset = HeaderSize + EntrySize * Slot;
	if (File->Seek(PayloadOffset) && File->Write(Buffer + PayloadOffset, Config.SlotCapacity) && File->Seek(EntryOffset))
	{
		File->Write(Buffer + EntryOffset, EntrySize);
	}
}
