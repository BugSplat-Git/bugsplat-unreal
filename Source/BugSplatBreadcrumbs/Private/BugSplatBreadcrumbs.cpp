// Copyright BugSplat. All Rights Reserved.

#include "BugSplatBreadcrumbs.h"
#include "BugSplatBreadcrumbsInternal.h"
#include "BugSplatSessionClock.h"
#include "Ring/bugsplat_ring.h"

#include "HAL/Event.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "HAL/PlatformProcess.h"
#include "Async/MappedFileHandle.h"
#include "Misc/ConfigCacheIni.h"
#include "HAL/Runnable.h"
#include "HAL/RunnableThread.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include <atomic>

FBugSplatBeforeAddBreadcrumb FBugSplatBreadcrumbs::OnBeforeAdd;

namespace BugSplatBreadcrumbs
{
	constexpr uint32 LaneCount = 2;
	constexpr uint32 BreadcrumbLane = 0;
	constexpr uint32 LogLane = 1;
	constexpr uint32 SlotSize = 2048;
	constexpr uint32 SlotCounts[LaneCount] = { 128, 256 };
	constexpr uint32 DirtyWords = 256 / 64;
	constexpr int32 MaxCategoryBytes = BSB1_MAX_CATEGORY + 4;
	constexpr int32 MaxTextBytes = SlotSize + 4;

	class FFileWriter;

	struct FState
	{
		// Null until breadcrumbs are turned on. Crash handlers read this memory raw at any time, so it is never freed. It moves once, into the file mapping.
		std::atomic<uint8*> Blob{ nullptr };
		int64 Size = 0;
		uint32 SlotsOffset[LaneCount] = {};
		FCriticalSection Locks[LaneCount];
		uint64 Dirty[LaneCount][DirtyWords] = {};
		// False until the setting has been read, so nothing is recorded before it is known.
		std::atomic<bool> bEnabled{ false };
		std::atomic<bool> bSettingRead{ false };
		FCriticalSection SettingLock;
		std::atomic<bool> bMapped{ false };
		std::atomic<FFileWriter*> File{ nullptr };
		FCriticalSection FileLock;
		FString FilePath;
		FString Directory;

		FState()
		{
			Size = int64(bsb1_size(Lanes(), LaneCount));
		}

		void Allocate()
		{
			uint8* Memory = static_cast<uint8*>(FMemory::Malloc(Size, 64));
			Init(Memory);
			Blob.store(Memory);

			for (uint32 Lane = 0; Lane < LaneCount; ++Lane)
			{
				FMemory::Memcpy(&SlotsOffset[Lane], Memory + BSB1_HEADER_SIZE + BSB1_LANE_ENTRY_SIZE * Lane + 12, sizeof(uint32));
			}
		}

		static const bsb1_lane_config* Lanes()
		{
			static const bsb1_lane_config Config[LaneCount] = {
				{ BSB1_KIND_BREADCRUMBS, SlotCounts[BreadcrumbLane], SlotSize },
				{ BSB1_KIND_LOGS, SlotCounts[LogLane], SlotSize },
			};
			return Config;
		}

		void Init(uint8* Memory) const
		{
			uint8 SessionId[16];
			FBugSplatSessionClock::GetSessionId(SessionId);
			bsb1_init(Memory, size_t(Size), Lanes(), LaneCount, FBugSplatSessionClock::GetSessionStart(), "unreal", BUGSPLAT_BREADCRUMBS_SDK_VERSION, SessionId);
		}

		uint32 LastWritten(uint32 Lane) const
		{
			// bsb1_add stores this counter atomically, and HasEntries reads it while other threads add entries.
			const uint8* Written = Blob.load() + BSB1_HEADER_SIZE + BSB1_LANE_ENTRY_SIZE * Lane + 20;
			return uint32(FPlatformAtomics::AtomicRead(reinterpret_cast<volatile const int32*>(Written)));
		}
	};

	static FState& State()
	{
		static FState* Instance = new FState();
		return *Instance;
	}

	class FFileWriter : public FRunnable
	{
	public:
		FFileWriter(const FString& InPath, float PreserveExistingSeconds)
			: Path(InPath)
			, PreserveUntil(PreserveExistingSeconds > 0.0f && FPlatformFileManager::Get().GetPlatformFile().FileExists(*InPath) ? FPlatformTime::Seconds() + PreserveExistingSeconds : 0.0)
			, WakeEvent(FPlatformProcess::GetSynchEventFromPool(false))
		{
		}

		// Only a writer that failed to start is ever deleted, so nothing is waiting on the event.
		virtual ~FFileWriter() override
		{
			FPlatformProcess::ReturnSynchEventToPool(WakeEvent);
		}

		bool Start()
		{
			if (PreserveUntil == 0.0)
			{
				if (MapFile(Path))
				{
					return true;
				}
				if (!WriteWhole())
				{
					return false;
				}
			}
			Thread = FRunnableThread::Create(this, TEXT("BugSplatBreadcrumbsFile"), 0, TPri_BelowNormal);
			return Thread != nullptr;
		}

		void WriteNow()
		{
			if (PreserveUntil > FPlatformTime::Seconds())
			{
				return;
			}

			// The writer thread's handle would make this open fail and could block the engine's move, so wait
			// for it to close. Bounded, because the writer may be the thread that crashed.
			const double WaitUntil = FPlatformTime::Seconds() + 0.5;
			while (!IoLock.TryLock())
			{
				if (FPlatformTime::Seconds() > WaitUntil)
				{
					return;
				}
				FPlatformProcess::Sleep(0.001f);
			}

			FState& S = State();
			{
				TUniquePtr<IFileHandle> File(FPlatformFileManager::Get().GetPlatformFile().OpenWrite(*Path, true, false));
				if (File && File->Seek(0))
				{
					File->Write(S.Blob.load(), S.Size);
				}
			}

			// The engine collects the file next. A handle the writer opened then could make the engine's move fail,
			// so the writer leaves the file alone until it is gone or CollectSeconds have passed.
			HoldUntil = FPlatformTime::Seconds() + CollectSeconds;

			// A fatal error ends the process, so the writer is kept away from the file for good.
			if (!GIsCriticalError)
			{
				IoLock.Unlock();
			}
		}

		void Wake()
		{
			if (!bPending.exchange(true))
			{
				WakeEvent->Trigger();
			}
		}

		virtual uint32 Run() override
		{
			while (!bStopping && PreserveUntil > FPlatformTime::Seconds())
			{
				WakeEvent->Wait(FMath::Max(1, int32((PreserveUntil - FPlatformTime::Seconds()) * 1000.0)));
			}
			if (PreserveUntil > 0.0 && !bStopping)
			{
				if (MapFile(Path))
				{
					return 0;
				}
				bRetry = !WriteWhole();
			}

			while (!bStopping)
			{
				// After a failed write the dirty slots were kept, so try again in a second even if nothing new arrives.
				WakeEvent->Wait(bRetry ? 1000 : MAX_uint32);
				if (bStopping)
				{
					break;
				}
				// Lets a burst of entries reach the disk as one write.
				FPlatformProcess::Sleep(0.05f);
				WriteChanges();
			}
			return 0;
		}

		virtual void Stop() override
		{
			bStopping = true;
			WakeEvent->Trigger();
		}

		void StopAndWait()
		{
			Stop();
			if (Thread)
			{
				Thread->WaitForCompletion();
			}
		}

	private:
		static bool MapFile(const FString& FilePath)
		{
			// Windows crash reporting moves AddFile files into the report, which a mapping without delete sharing blocks.
#if BUGSPLAT_UE_AT_LEAST(5, 6) && !PLATFORM_WINDOWS
			FState& S = State();
			IPlatformFile& PlatformFile = IPlatformFile::GetPlatformPhysical();
			{
				TUniquePtr<IFileHandle> File(PlatformFile.OpenWrite(*FilePath, false, false));
				if (!File || !File->Write(S.Blob.load(), S.Size))
				{
					return false;
				}
			}

			FOpenMappedResult Result = PlatformFile.OpenMappedEx(*FilePath, IPlatformFile::EOpenReadFlags::AllowWrite, S.Size);
			if (Result.HasError())
			{
				return false;
			}
			TUniquePtr<IMappedFileHandle> Handle = Result.StealValue();
			TUniquePtr<IMappedFileRegion> Region(Handle ? Handle->MapRegion(0, S.Size, FFileMappingFlags(EMappedFileFlags::EFileWritable)) : nullptr);
			if (!Region || Region->GetMappedSize() != S.Size)
			{
				return false;
			}

			uint8* Mapped = const_cast<uint8*>(Region->GetMappedPtr());
			{
				FScopeLock BreadcrumbLock(&S.Locks[BreadcrumbLane]);
				FScopeLock LogLock(&S.Locks[LogLane]);
				FMemory::Memcpy(Mapped, S.Blob.load(), S.Size);
				S.Blob.store(Mapped);
				S.bMapped = true;
			}
			// The ring lives in the mapping for the rest of the process, so neither is ever closed.
			(void)Region.Release();
			(void)Handle.Release();
			return true;
#else
			return false;
#endif
		}

		bool TakeDirty(uint64 (&Out)[LaneCount][DirtyWords])
		{
			FState& S = State();
			bPending = false;
			bool bAny = false;
			for (uint32 Lane = 0; Lane < LaneCount; ++Lane)
			{
				FScopeLock Lock(&S.Locks[Lane]);
				for (uint32 Word = 0; Word < DirtyWords; ++Word)
				{
					Out[Lane][Word] = S.Dirty[Lane][Word];
					S.Dirty[Lane][Word] = 0;
					bAny |= Out[Lane][Word] != 0;
				}
			}
			return bAny;
		}

		void RestoreDirty(const uint64 (&Taken)[LaneCount][DirtyWords])
		{
			FState& S = State();
			for (uint32 Lane = 0; Lane < LaneCount; ++Lane)
			{
				FScopeLock Lock(&S.Locks[Lane]);
				for (uint32 Word = 0; Word < DirtyWords; ++Word)
				{
					S.Dirty[Lane][Word] |= Taken[Lane][Word];
				}
			}
		}

		// True while the file WriteNow wrote is still there and CollectSeconds haven't passed. Call with IoLock held.
		bool IsWaitingForCollection()
		{
			if (HoldUntil == 0.0)
			{
				return false;
			}
			if (FPlatformTime::Seconds() < HoldUntil && FPlatformFileManager::Get().GetPlatformFile().FileSize(*Path) == State().Size)
			{
				return true;
			}
			HoldUntil = 0.0;
			return false;
		}

		bool WriteWhole()
		{
			FScopeLock Lock(&IoLock);
			// WriteNow can have written the file for a report while this waited for the lock.
			if (IsWaitingForCollection())
			{
				return false;
			}

			uint64 Taken[LaneCount][DirtyWords];
			TakeDirty(Taken);

			FState& S = State();
			TUniquePtr<IFileHandle> File(FPlatformFileManager::Get().GetPlatformFile().OpenWrite(*Path, false, false));
			if (File && File->Write(S.Blob.load(), S.Size))
			{
				return true;
			}
			RestoreDirty(Taken);
			return false;
		}

		void WriteChanges()
		{
			IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
			FState& S = State();

			// A crash handler that moves the file into a non-fatal report leaves nothing to update in place.
			if (PlatformFile.FileSize(*Path) != S.Size)
			{
				bRetry = !WriteWhole();
				return;
			}

			FScopeLock Lock(&IoLock);

			// WriteNow brought the file up to date for a report, and the engine hasn't taken the file yet.
			if (IsWaitingForCollection())
			{
				bRetry = true;
				return;
			}

			uint64 Dirty[LaneCount][DirtyWords];
			if (!TakeDirty(Dirty))
			{
				bRetry = false;
				return;
			}

			// Slots that don't reach the file stay dirty for the next attempt.
			bRetry = true;
			TUniquePtr<IFileHandle> File(PlatformFile.OpenWrite(*Path, true, false));
			if (!File)
			{
				RestoreDirty(Dirty);
				return;
			}

			// The file can be moved away after the size check, and opening it then creates a new, empty one.
			if (File->Size() != S.Size)
			{
				bRetry = !File->Write(S.Blob.load(), S.Size);
				if (bRetry)
				{
					RestoreDirty(Dirty);
				}
				return;
			}

			// A slot copied while it is being rewritten fails its checksum, and is marked dirty again by that write.
			const uint8* Blob = S.Blob.load();
			for (uint32 Lane = 0; Lane < LaneCount; ++Lane)
			{
				for (uint32 Slot = 0; Slot < SlotCounts[Lane]; ++Slot)
				{
					if (Dirty[Lane][Slot / 64] & (uint64(1) << (Slot % 64)))
					{
						const int64 Offset = int64(S.SlotsOffset[Lane]) + int64(Slot) * SlotSize;
						if (!File->Seek(Offset) || !File->Write(Blob + Offset, SlotSize))
						{
							RestoreDirty(Dirty);
							return;
						}
					}
				}
			}

			const int64 LaneTable = BSB1_HEADER_SIZE;
			if (!File->Seek(LaneTable) || !File->Write(Blob + LaneTable, BSB1_LANE_ENTRY_SIZE * LaneCount))
			{
				RestoreDirty(Dirty);
				return;
			}
			bRetry = false;
		}

		const FString Path;
		const double PreserveUntil;
		FEvent* WakeEvent;
		FRunnableThread* Thread = nullptr;
		FCriticalSection IoLock;
		// Guarded by IoLock.
		static constexpr double CollectSeconds = 10.0;
		double HoldUntil = 0.0;
		bool bRetry = false;
		std::atomic<bool> bPending{ false };
		std::atomic<bool> bStopping{ false };
	};

	static void NextCodePoint(const TCHAR*& It, const TCHAR* End, uint32& OutCodePoint)
	{
		uint32 CodePoint = uint32(*It++);
		if constexpr (sizeof(TCHAR) == 2)
		{
			if (CodePoint >= 0xD800 && CodePoint <= 0xDBFF && It < End && uint32(*It) >= 0xDC00 && uint32(*It) <= 0xDFFF)
			{
				CodePoint = 0x10000 + ((CodePoint - 0xD800) << 10) + (uint32(*It++) - 0xDC00);
			}
		}
		if ((CodePoint >= 0xD800 && CodePoint <= 0xDFFF) || CodePoint > 0x10FFFF)
		{
			CodePoint = 0xFFFD;
		}
		OutCodePoint = CodePoint;
	}

	static int32 PutUtf8(uint32 CodePoint, char* Out)
	{
		if (CodePoint < 0x80)
		{
			Out[0] = char(CodePoint);
			return 1;
		}
		if (CodePoint < 0x800)
		{
			Out[0] = char(0xC0 | (CodePoint >> 6));
			Out[1] = char(0x80 | (CodePoint & 0x3F));
			return 2;
		}
		if (CodePoint < 0x10000)
		{
			Out[0] = char(0xE0 | (CodePoint >> 12));
			Out[1] = char(0x80 | ((CodePoint >> 6) & 0x3F));
			Out[2] = char(0x80 | (CodePoint & 0x3F));
			return 3;
		}
		Out[0] = char(0xF0 | (CodePoint >> 18));
		Out[1] = char(0x80 | ((CodePoint >> 12) & 0x3F));
		Out[2] = char(0x80 | ((CodePoint >> 6) & 0x3F));
		Out[3] = char(0x80 | (CodePoint & 0x3F));
		return 4;
	}

	static int32 ToUtf8(FStringView Text, char* Out, int32 Capacity)
	{
		const TCHAR* It = Text.GetData();
		const TCHAR* End = It + Text.Len();
		int32 Length = 0;
		while (It < End)
		{
			uint32 CodePoint;
			NextCodePoint(It, End, CodePoint);
			char Bytes[4];
			const int32 Count = PutUtf8(CodePoint, Bytes);
			if (Length + Count > Capacity)
			{
				break;
			}
			FMemory::Memcpy(Out + Length, Bytes, Count);
			Length += Count;
		}
		return Length;
	}

	struct FJsonWriter
	{
		char* Out;
		int32 Capacity;
		int32 Length = 0;
		bool bOverflow = false;

		void Put(const char* Bytes, int32 Count)
		{
			if (Length + Count > Capacity)
			{
				bOverflow = true;
				return;
			}
			FMemory::Memcpy(Out + Length, Bytes, Count);
			Length += Count;
		}

		void PutString(const FString& Text)
		{
			Put("\"", 1);
			const TCHAR* It = *Text;
			const TCHAR* End = It + Text.Len();
			while (It < End && !bOverflow)
			{
				uint32 CodePoint;
				NextCodePoint(It, End, CodePoint);
				char Bytes[8];
				int32 Count;
				if (CodePoint == '"' || CodePoint == '\\')
				{
					Bytes[0] = '\\';
					Bytes[1] = char(CodePoint);
					Count = 2;
				}
				else if (CodePoint < 0x20)
				{
					static const char Hex[] = "0123456789abcdef";
					FMemory::Memcpy(Bytes, "\\u00", 4);
					Bytes[4] = Hex[CodePoint >> 4];
					Bytes[5] = Hex[CodePoint & 0xF];
					Count = 6;
				}
				else
				{
					Count = PutUtf8(CodePoint, Bytes);
				}
				Put(Bytes, Count);
			}
			Put("\"", 1);
		}
	};

	static int32 ToJson(const TMap<FString, FString>& Data, char* Out, int32 Capacity)
	{
		FJsonWriter Writer{ Out, Capacity };
		Writer.Put("{", 1);
		bool bFirst = true;
		for (const TPair<FString, FString>& Pair : Data)
		{
			if (!bFirst)
			{
				Writer.Put(",", 1);
			}
			bFirst = false;
			Writer.PutString(Pair.Key);
			Writer.Put(":", 1);
			Writer.PutString(Pair.Value);
		}
		Writer.Put("}", 1);
		// Anything longer than the buffer can't fit a slot either; the full length makes the ring drop it and flag that.
		return Writer.bOverflow ? Capacity : Writer.Length;
	}

	static void Write(uint32 Lane, EBugSplatBreadcrumbLevel Level, FStringView Category, FStringView Message, const TMap<FString, FString>* Data)
	{
		FState& S = State();
		// Acquire, so a thread that sees breadcrumbs on also sees the buffer.
		if (!S.bEnabled.load(std::memory_order_acquire))
		{
			return;
		}

		char CategoryUtf8[MaxCategoryBytes];
		char MessageUtf8[MaxTextBytes];
		char DataUtf8[MaxTextBytes];
		const int32 CategoryLength = ToUtf8(Category, CategoryUtf8, MaxCategoryBytes);
		const int32 MessageLength = ToUtf8(Message, MessageUtf8, MaxTextBytes);
		const int32 DataLength = Data && Data->Num() > 0 ? ToJson(*Data, DataUtf8, MaxTextBytes) : 0;
		const uint8 LevelValue = uint8(FMath::Min(uint8(Level), uint8(EBugSplatBreadcrumbLevel::Fatal)));

		FCriticalSection& Lock = S.Locks[Lane];
		// A thread that crashed while holding the lock must not hang the crash's own log lines.
		if (GIsCriticalError)
		{
			if (!Lock.TryLock())
			{
				return;
			}
		}
		else
		{
			Lock.Lock();
		}

		// Sampled under the lock, so entries and repeat ranges in a lane stay in time order.
		const int64 Time = FBugSplatSessionClock::Now();
		const int Result = bsb1_add(S.Blob.load(std::memory_order_relaxed), Lane, Time, LevelValue, CategoryUtf8, CategoryLength, MessageUtf8, MessageLength, DataUtf8, DataLength, 1);
		if (Result >= 0)
		{
			const uint32 Slot = (S.LastWritten(Lane) - 1) % SlotCounts[Lane];
			S.Dirty[Lane][Slot / 64] |= uint64(1) << (Slot % 64);
		}
		Lock.Unlock();

		if (Result >= 0 && !GIsCriticalError && !S.bMapped.load(std::memory_order_relaxed))
		{
			if (FFileWriter* File = S.File.load())
			{
				File->Wake();
			}
		}
	}

	bool ReadEnabledSetting()
	{
		FState& S = State();
		if (!S.bSettingRead.load(std::memory_order_acquire) && GConfig && GConfig->IsReadyForUse())
		{
			FScopeLock Lock(&S.SettingLock);
			if (!S.bSettingRead.load(std::memory_order_relaxed))
			{
				// A project that never opened the settings page has no key, which means off.
				bool bValue = false;
				GConfig->GetBool(TEXT("/Script/BugSplatRuntime.BugSplatEditorSettings"), TEXT("bEnableBreadcrumbs"), bValue, GEngineIni);
				if (bValue)
				{
					S.Allocate();
				}
				S.bEnabled = bValue;
				S.bSettingRead.store(true, std::memory_order_release);
			}
		}
		return S.bEnabled;
	}

	static thread_local bool bInBeforeAdd = false;

	static void Filter(uint32 Lane, FStringView Message, FStringView Category, EBugSplatBreadcrumbLevel Level, const TMap<FString, FString>* Data)
	{
		FBugSplatBreadcrumb Entry;
		Entry.Message = FString(Message);
		Entry.Category = FString(Category);
		Entry.Level = Level;
		Entry.bIsLogLine = Lane == LogLane;
		if (Data)
		{
			Entry.Data = *Data;
		}

		bInBeforeAdd = true;
		const bool bKeep = FBugSplatBreadcrumbs::OnBeforeAdd.Execute(Entry);
		bInBeforeAdd = false;

		if (bKeep)
		{
			Write(Lane, Entry.Level, Entry.Category, Entry.Message, &Entry.Data);
		}
	}

	void AddBreadcrumb(FStringView Message, FStringView Category, EBugSplatBreadcrumbLevel Level, const TMap<FString, FString>* Data)
	{
		FState& S = State();
		if (!S.bSettingRead.load(std::memory_order_relaxed) && IsInGameThread())
		{
			ReadEnabledSetting();
		}
		if (!S.bEnabled.load(std::memory_order_relaxed))
		{
			return;
		}

		// Entries added by the filter itself, its log lines included, would skip it, so they are dropped.
		if (bInBeforeAdd)
		{
			return;
		}
		if (FBugSplatBreadcrumbs::OnBeforeAdd.IsBound())
		{
			Filter(BreadcrumbLane, Message, Category, Level, Data);
			return;
		}

		Write(BreadcrumbLane, Level, Category, Message, Data);
	}

	void AddLogLine(FName Category, EBugSplatBreadcrumbLevel Level, const TCHAR* Message)
	{
		if (!State().bEnabled.load(std::memory_order_relaxed))
		{
			return;
		}

		FNameBuilder CategoryText(Category);
		if (bInBeforeAdd)
		{
			return;
		}
		if (FBugSplatBreadcrumbs::OnBeforeAdd.IsBound())
		{
			Filter(LogLane, FStringView(Message), CategoryText.ToView(), Level, nullptr);
			return;
		}

		Write(LogLane, Level, CategoryText.ToView(), FStringView(Message), nullptr);
	}

	void StopFile()
	{
		if (FFileWriter* File = State().File.load())
		{
			// Stopped but never freed: another thread may still be waking it.
			File->StopAndWait();
		}
	}
}

void FBugSplatBreadcrumbs::Add(const FString& Message, const FString& Category, EBugSplatBreadcrumbLevel Level, const TMap<FString, FString>& Data)
{
	BugSplatBreadcrumbs::AddBreadcrumb(Message, Category, Level, &Data);
}

const TCHAR* FBugSplatBreadcrumbs::GetFileName()
{
	return TEXT("breadcrumbs.bsb");
}

bool FBugSplatBreadcrumbs::IsEnabled()
{
	return BugSplatBreadcrumbs::ReadEnabledSetting();
}

bool FBugSplatBreadcrumbs::HasEntries()
{
	if (!IsEnabled())
	{
		return false;
	}
	const BugSplatBreadcrumbs::FState& S = BugSplatBreadcrumbs::State();
	return S.LastWritten(BugSplatBreadcrumbs::BreadcrumbLane) > 0 || S.LastWritten(BugSplatBreadcrumbs::LogLane) > 0;
}

const void* FBugSplatBreadcrumbs::GetBuffer()
{
	return IsEnabled() ? BugSplatBreadcrumbs::State().Blob.load() : nullptr;
}

int64 FBugSplatBreadcrumbs::GetBufferSize()
{
	return IsEnabled() ? BugSplatBreadcrumbs::State().Size : 0;
}

FString FBugSplatBreadcrumbs::GetDirectory()
{
	BugSplatBreadcrumbs::FState& S = BugSplatBreadcrumbs::State();
	FString Directory;
	{
		FScopeLock Lock(&S.FileLock);
		Directory = S.Directory;
	}
	if (Directory.IsEmpty())
	{
		Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("BugSplat"), TEXT("Breadcrumbs"));
	}
	if (IsEnabled())
	{
		IFileManager::Get().MakeDirectory(*Directory, true);
	}
	return IFileManager::Get().ConvertToAbsolutePathForExternalAppForWrite(*Directory);
}

bool FBugSplatBreadcrumbs::SetDirectory(const FString& Directory)
{
	if (!IsEnabled())
	{
		return false;
	}

	BugSplatBreadcrumbs::FState& S = BugSplatBreadcrumbs::State();
	FScopeLock Lock(&S.FileLock);
	if (!S.FilePath.IsEmpty() || !IFileManager::Get().MakeDirectory(*Directory, true))
	{
		return false;
	}
	S.Directory = Directory;
	return true;
}

FString FBugSplatBreadcrumbs::EnableFile(float PreserveExistingSeconds)
{
	using namespace BugSplatBreadcrumbs;

	if (!IsEnabled())
	{
		return FString();
	}

	FState& S = State();
	const FString Directory = GetDirectory();
	FScopeLock Lock(&S.FileLock);
	if (!S.FilePath.IsEmpty())
	{
		return S.FilePath;
	}

	const FString Path = FPaths::Combine(Directory, GetFileName());
	FFileWriter* Writer = new FFileWriter(Path, PreserveExistingSeconds);
	if (!Writer->Start())
	{
		delete Writer;
		return FString();
	}
	S.File = Writer;
	S.FilePath = Path;
	// Entries added while the writer started were marked dirty with no writer to wake.
	if (!S.bMapped)
	{
		Writer->Wake();
	}
	return Path;
}

void FBugSplatBreadcrumbs::FlushFile()
{
	BugSplatBreadcrumbs::FState& S = BugSplatBreadcrumbs::State();
	if (S.bMapped)
	{
		return;
	}
	if (BugSplatBreadcrumbs::FFileWriter* Writer = S.File.load())
	{
		Writer->WriteNow();
	}
}

void UBugSplatBreadcrumbs::AddBreadcrumb(const FString& Message, const FString& Category, EBugSplatBreadcrumbLevel Level, const TMap<FString, FString>& Data)
{
	FBugSplatBreadcrumbs::Add(Message, Category, Level, Data);
}
