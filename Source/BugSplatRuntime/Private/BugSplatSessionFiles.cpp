// Copyright BugSplat. All Rights Reserved.

#include "BugSplatSessionFiles.h"

#if PLATFORM_IOS || PLATFORM_ANDROID || WITH_DEV_AUTOMATION_TESTS

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/OutputDeviceFile.h"
#include "Misc/Paths.h"

#if PLATFORM_ANDROID
#include "Android/AndroidApplication.h"
#include "Android/AndroidJava.h"
#include "Android/AndroidJNI.h"
#endif

namespace BugSplatSessionFiles
{
	static bool IsSessionId(const FString& SessionId)
	{
		FGuid Guid;
		return FGuid::ParseExact(SessionId, EGuidFormats::DigitsWithHyphens, Guid);
	}

#if PLATFORM_ANDROID
	static FString GetNoBackupFolder()
	{
		JNIEnv* Env = FAndroidApplication::GetJavaEnv();
		const auto Context = NewScopedJavaObject(Env, Env->GetObjectClass(FJavaWrapper::GameActivityThis));
		const jmethodID GetNoBackupFilesDir = FJavaWrapper::FindMethod(Env, *Context, "getNoBackupFilesDir", "()Ljava/io/File;", false);
		const auto Folder = NewScopedJavaObject(Env, Env->CallObjectMethod(FJavaWrapper::GameActivityThis, GetNoBackupFilesDir));
		const auto FileClass = NewScopedJavaObject(Env, Env->FindClass("java/io/File"));
		const jmethodID GetAbsolutePath = FJavaWrapper::FindMethod(Env, *FileClass, "getAbsolutePath", "()Ljava/lang/String;", false);
		return FJavaHelper::FStringFromLocalRef(Env, (jstring)Env->CallObjectMethod(*Folder, GetAbsolutePath));
	}
#endif

	FString GetRoot()
	{
#if PLATFORM_ANDROID
		// By default Unreal puts Saved in shared storage, where a game built for a current Android SDK can't write. This
		// folder is always writable, and Android leaves it out of the player's backup.
		const FString Root = FPaths::Combine(GetNoBackupFolder(), TEXT("BugSplatUnreal"), TEXT("Sessions"));
		if (IFileManager::Get().MakeDirectory(*Root, true))
		{
			return Root;
		}
#endif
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

	bool LoadLog(const FString& LogFilePath, const FString& SessionId, TArray<uint8>& OutBytes, int32 MaxBackups)
	{
		if (!IsSessionId(SessionId))
		{
			return false;
		}

		// A backup is named <name>-backup-<date and time>.<extension>, so the newest sorts last.
		const FString Pattern = FPaths::GetBaseFilename(LogFilePath, false) + BACKUP_LOG_FILENAME_POSTFIX + TEXT("*") + FPaths::GetExtension(LogFilePath, true);
		TArray<FString> Backups;
		IFileManager::Get().FindFiles(Backups, *Pattern, true, false);
		Backups.Sort();

		// The engine writes the log as UTF-8, and the marker is ASCII.
		const FTCHARToUTF8 Marker(*GetLogMarker(SessionId));
		for (int32 Index = Backups.Num() - 1; Index >= 0 && Backups.Num() - Index <= MaxBackups; --Index)
		{
			TArray<uint8> Bytes;
			if (!FFileHelper::LoadFileToArray(Bytes, *FPaths::Combine(FPaths::GetPath(LogFilePath), Backups[Index]), FILEREAD_Silent))
			{
				continue;
			}

			const int32 Last = Bytes.Num() - Marker.Length();
			for (int32 Offset = 0; Offset <= Last; ++Offset)
			{
				if (FMemory::Memcmp(Bytes.GetData() + Offset, Marker.Get(), Marker.Length()) == 0)
				{
					OutBytes = MoveTemp(Bytes);
					return true;
				}
			}
		}
		return false;
	}

	FString NewSessionId()
	{
		FGuid Id = FGuid::NewGuid();
		Id.A = uint32(FDateTime::UtcNow().ToUnixTimestamp());
		return Id.ToString(EGuidFormats::DigitsWithHyphens).ToLower();
	}

	FString GetLiveFolder(const FString& Root, const FString& SessionId)
	{
		return FPaths::Combine(GetFolder(Root, SessionId), TEXT("Live"));
	}

	void PrepareForReports(const FString& Root, const TArray<FString>& FileNames, const TArray<FString>& RemoveFileNames,
		const FString& LogFilePath, const FString& LogName, int32 MaxRuns)
	{
		IFileManager& FileManager = IFileManager::Get();

		TArray<FString> Runs;
		FileManager.FindFiles(Runs, *FPaths::Combine(Root, TEXT("*")), false, true);
		Runs.RemoveAll([](const FString& Run) { return !IsSessionId(Run); });
		Runs.Sort([](const FString& A, const FString& B) { return A > B; });

		for (int32 Index = 0; Index < Runs.Num(); ++Index)
		{
			const FString Folder = FPaths::Combine(Root, Runs[Index]);
			if (Index >= MaxRuns)
			{
				FileManager.DeleteDirectory(*Folder, false, true);
				continue;
			}

			for (const FString& FileName : RemoveFileNames)
			{
				FileManager.Delete(*FPaths::Combine(Folder, FileName), false, true, true);
			}

			// Removed last, so a launch that dies in here is finished by the next one, and each log is searched for once.
			const FString Live = GetLiveFolder(Root, Runs[Index]);
			if (!FileManager.DirectoryExists(*Live))
			{
				continue;
			}

			TArray<uint8> Log;
			if (!LogFilePath.IsEmpty() && LoadLog(LogFilePath, Runs[Index], Log, MAX_int32))
			{
				FFileHelper::SaveArrayToFile(Log, *FPaths::Combine(Live, LogName));
			}

			TArray<FString> MoveFileNames = FileNames;
			MoveFileNames.Add(LogName);
			for (const FString& FileName : MoveFileNames)
			{
				const FString From = FPaths::Combine(Live, FileName);
				if (FileManager.FileExists(*From))
				{
					FileManager.Move(*FPaths::Combine(Folder, FileName), *From, true, true, false, true);
				}
			}
			FileManager.DeleteDirectory(*Live, false, true);
		}
	}
}

#endif
