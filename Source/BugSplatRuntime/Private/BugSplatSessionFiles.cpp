// Copyright BugSplat. All Rights Reserved.

#include "BugSplatSessionFiles.h"

#if PLATFORM_IOS || WITH_DEV_AUTOMATION_TESTS

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/OutputDeviceFile.h"
#include "Misc/Paths.h"

namespace BugSplatSessionFiles
{
	static bool IsSessionId(const FString& SessionId)
	{
		FGuid Guid;
		return FGuid::ParseExact(SessionId, EGuidFormats::DigitsWithHyphens, Guid);
	}

	FString GetRoot()
	{
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("BugSplat"), TEXT("Sessions"));
	}

	FString GetFolder(const FString& Root, const FString& SessionId)
	{
		// Lower case, so the name doesn't depend on how the id was printed.
		return IsSessionId(SessionId) ? FPaths::Combine(Root, SessionId.ToLower()) : FString();
	}

	bool Load(const FString& Root, const FString& SessionId, const TCHAR* FileName, TArray<uint8>& OutBytes)
	{
		const FString Folder = GetFolder(Root, SessionId);
		return !Folder.IsEmpty()
			&& FFileHelper::LoadFileToArray(OutBytes, *FPaths::Combine(Folder, FileName), FILEREAD_Silent)
			&& OutBytes.Num() > 0;
	}

	void RemoveOthers(const FString& Root, const FString& KeepSessionId)
	{
		IFileManager& FileManager = IFileManager::Get();
		const FString Keep = FPaths::GetCleanFilename(GetFolder(Root, KeepSessionId));

		TArray<FString> Folders;
		FileManager.FindFiles(Folders, *FPaths::Combine(Root, TEXT("*")), false, true);
		for (const FString& Folder : Folders)
		{
			// Only folders this code named are removed.
			if (IsSessionId(Folder) && Folder != Keep)
			{
				FileManager.DeleteDirectory(*FPaths::Combine(Root, Folder), false, true);
			}
		}

		// Not a tree delete, so it only succeeds once nothing is left in Root.
		FileManager.DeleteDirectory(*Root, false, false);
	}

	FString GetLogMarker(const FString& SessionId)
	{
		return FString::Printf(TEXT("BugSplat session %s"), *SessionId.ToLower());
	}

	bool LoadLog(const FString& LogFilePath, const FString& SessionId, TArray<uint8>& OutBytes)
	{
		if (!IsSessionId(SessionId))
		{
			return false;
		}

		// A backup is named <name>-backup-<date and time>.<extension>, so the newest sorts last.
		const FString Pattern = FPaths::GetBaseFilename(LogFilePath, false) + BACKUP_LOG_FILENAME_POSTFIX + TEXT("*") + FPaths::GetExtension(LogFilePath, true);
		TArray<FString> Backups;
		IFileManager::Get().FindFiles(Backups, *Pattern, true, false);
		if (Backups.Num() == 0)
		{
			return false;
		}
		Backups.Sort();

		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *FPaths::Combine(FPaths::GetPath(LogFilePath), Backups.Last()), FILEREAD_Silent))
		{
			return false;
		}

		// The engine writes the log as UTF-8, and the marker is ASCII.
		const FTCHARToUTF8 Marker(*GetLogMarker(SessionId));
		const int32 Last = Bytes.Num() - Marker.Length();
		for (int32 Offset = 0; Offset <= Last; ++Offset)
		{
			if (FMemory::Memcmp(Bytes.GetData() + Offset, Marker.Get(), Marker.Length()) == 0)
			{
				OutBytes = MoveTemp(Bytes);
				return true;
			}
		}
		return false;
	}
}

#endif
