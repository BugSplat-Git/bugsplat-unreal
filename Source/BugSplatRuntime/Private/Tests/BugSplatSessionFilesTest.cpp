// Copyright BugSplat. All Rights Reserved.

#include "BugSplatSessionFiles.h"

#include "BugSplatBreadcrumbs.h"
#include "BugSplatReplayModule.h"

#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace BugSplatSessionFilesTest
{
	// Upper case, the way the iOS framework prints a session id.
	static const TCHAR* const CrashedRun = TEXT("11111111-AAAA-4AAA-8AAA-111111111111");
	static const TCHAR* const RunThatDiedEarly = TEXT("22222222-BBBB-4BBB-8BBB-222222222222");
	static const TCHAR* const ThisRun = TEXT("33333333-CCCC-4CCC-8CCC-333333333333");
	static const TCHAR* const RunThatRecordedNothing = TEXT("44444444-DDDD-4DDD-8DDD-444444444444");

	static FString MakeRoot(const TCHAR* Name)
	{
		const FString Root = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("BugSplat"), TEXT("SessionFilesTest"), Name);
		IFileManager::Get().DeleteDirectory(*Root, false, true);
		return Root;
	}

	static void Record(const FString& Root, const TCHAR* SessionId, const TCHAR* FileName, const TCHAR* Text)
	{
		FFileHelper::SaveStringToFile(Text, *FPaths::Combine(BugSplatSessionFiles::GetFolder(Root, SessionId), FileName), FFileHelper::EEncodingOptions::ForceAnsi);
	}

	static FString ToText(const TArray<uint8>& Bytes)
	{
		FString Text;
		FFileHelper::BufferToString(Text, Bytes.GetData(), Bytes.Num());
		return Text;
	}

	/** What a report about SessionId is given for FileName, or an empty string when it is given nothing. */
	static FString Attached(const FString& Root, const FString& SessionId, const TCHAR* FileName)
	{
		TArray<uint8> Bytes;
		return BugSplatSessionFiles::Load(Root, SessionId, FileName, Bytes) ? ToText(Bytes) : FString();
	}

	/** Writes a log the way the engine does, with the line a run of SessionId writes at startup. */
	static void WriteLog(const FString& Path, const TCHAR* SessionId)
	{
		const FString Text = FString::Printf(TEXT("LogInit: Display: Starting Game.\nLogBugsplat: %s\nLogTemp: Last line of %s\n"), *BugSplatSessionFiles::GetLogMarker(SessionId), SessionId);
		FFileHelper::SaveStringToFile(Text, *Path, FFileHelper::EEncodingOptions::ForceUTF8);
	}

	/** The last line of the log a report about SessionId is given, or an empty string when it is given no log. */
	static FString AttachedLog(const FString& LogFilePath, const FString& SessionId)
	{
		TArray<uint8> Bytes;
		if (!BugSplatSessionFiles::LoadLog(LogFilePath, SessionId, Bytes))
		{
			return FString();
		}

		TArray<FString> Lines;
		ToText(Bytes).ParseIntoArrayLines(Lines);
		return Lines.Num() > 0 ? Lines.Last() : FString();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBugSplatSessionFilesOwnRunOnlyTest, "BugSplat.SessionFiles.OwnRunOnly",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FBugSplatSessionFilesOwnRunOnlyTest::RunTest(const FString& Parameters)
{
	using namespace BugSplatSessionFilesTest;

	IFileManager& FileManager = IFileManager::Get();
	const TCHAR* Breadcrumbs = FBugSplatBreadcrumbs::GetFileName();
	const TCHAR* Replay = FBugSplatReplayModule::GetReplayFileName();
	const FString Root = MakeRoot(TEXT("OwnRunOnly"));

	// Run 1 crashed. Run 2 recorded, then died before the crash reporter started, so run 1's report was not
	// handled and nothing was cleaned up. Run 3 is the launch that is asked for the files of run 1's report.
	Record(Root, CrashedRun, Breadcrumbs, TEXT("run 1 breadcrumbs"));
	Record(Root, CrashedRun, Replay, TEXT("run 1 replay"));
	Record(Root, RunThatDiedEarly, Breadcrumbs, TEXT("run 2 breadcrumbs"));
	Record(Root, RunThatDiedEarly, Replay, TEXT("run 2 replay"));
	Record(Root, ThisRun, Breadcrumbs, TEXT("run 3 breadcrumbs"));
	Record(Root, ThisRun, Replay, TEXT("run 3 replay"));

	TestEqual(TEXT("Breadcrumbs for run 1's report"), Attached(Root, CrashedRun, Breadcrumbs), FString(TEXT("run 1 breadcrumbs")));
	TestEqual(TEXT("Replay for run 1's report"), Attached(Root, CrashedRun, Replay), FString(TEXT("run 1 replay")));
	TestEqual(TEXT("Breadcrumbs for run 1's report, id in lower case"), Attached(Root, FString(CrashedRun).ToLower(), Breadcrumbs), FString(TEXT("run 1 breadcrumbs")));

	// A report that can't be matched to a run gets no file.
	TestEqual(TEXT("Breadcrumbs for a report with no session id"), Attached(Root, FString(), Breadcrumbs), FString());
	TestEqual(TEXT("Breadcrumbs for a report from a run that recorded nothing"), Attached(Root, RunThatRecordedNothing, Breadcrumbs), FString());
	TestEqual(TEXT("Breadcrumbs for a session id that is a path"), Attached(Root, FString(TEXT("../")) + FString(CrashedRun).ToLower(), Breadcrumbs), FString());
	TestTrue(TEXT("A session id that isn't a UUID has no folder"), BugSplatSessionFiles::GetFolder(Root, TEXT("..")).IsEmpty());

	// What the launch does once the reporter has copied what the reports need.
	const FString NotASession = FPaths::Combine(Root, TEXT("NotASession"));
	FileManager.MakeDirectory(*NotASession, true);
	BugSplatSessionFiles::RemoveOthers(Root, ThisRun);
	TestFalse(TEXT("Run 1's folder is kept"), FileManager.DirectoryExists(*BugSplatSessionFiles::GetFolder(Root, CrashedRun)));
	TestFalse(TEXT("Run 2's folder is kept"), FileManager.DirectoryExists(*BugSplatSessionFiles::GetFolder(Root, RunThatDiedEarly)));
	TestEqual(TEXT("Run 3's breadcrumbs after the cleanup"), Attached(Root, ThisRun, Breadcrumbs), FString(TEXT("run 3 breadcrumbs")));
	TestTrue(TEXT("A folder that isn't a session's is left alone"), FileManager.DirectoryExists(*NotASession));

	// A launch with both features off has no folder of its own, so nothing is left.
	FileManager.DeleteDirectory(*NotASession, false, true);
	BugSplatSessionFiles::RemoveOthers(Root, RunThatRecordedNothing);
	TestFalse(TEXT("The sessions folder is kept once it is empty"), FileManager.DirectoryExists(*Root));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBugSplatSessionFilesLogTest, "BugSplat.SessionFiles.Log",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FBugSplatSessionFilesLogTest::RunTest(const FString& Parameters)
{
	using namespace BugSplatSessionFilesTest;

	const FString Root = MakeRoot(TEXT("Log"));
	const FString LogFilePath = FPaths::Combine(Root, TEXT("Game.log"));

	// The log at LogFilePath is the new run's, so with no backup there is no log for any report.
	WriteLog(LogFilePath, ThisRun);
	TestEqual(TEXT("Log for run 1's report before a backup exists"), AttachedLog(LogFilePath, CrashedRun), FString());
	TestEqual(TEXT("Log for a report about the run that is writing the log"), AttachedLog(LogFilePath, ThisRun), FString());

	// The engine backed up run 1's log when the new run opened its own.
	WriteLog(FPaths::Combine(Root, TEXT("Game-backup-2026.12.17-09.00.00.log")), CrashedRun);
	TestEqual(TEXT("Log for run 1's report"), AttachedLog(LogFilePath, CrashedRun), FString(TEXT("LogTemp: Last line of ")) + CrashedRun);
	TestEqual(TEXT("Log for a report with no session id"), AttachedLog(LogFilePath, FString()), FString());

	// A newer backup belongs to a later run. Only the newest backup is looked at, so run 1's report gets no log.
	WriteLog(FPaths::Combine(Root, TEXT("Game-backup-2026.12.18-09.00.00.log")), RunThatDiedEarly);
	TestEqual(TEXT("Log for run 1's report once a later run's log is the newest backup"), AttachedLog(LogFilePath, CrashedRun), FString());
	TestEqual(TEXT("Log for run 2's report"), AttachedLog(LogFilePath, RunThatDiedEarly), FString(TEXT("LogTemp: Last line of ")) + RunThatDiedEarly);

	// A run that ended before it wrote its session line, or a build from before this rule, left a log nobody can place.
	FFileHelper::SaveStringToFile(TEXT("LogInit: Display: Starting Game.\n"), *FPaths::Combine(Root, TEXT("Game-backup-2026.12.19-09.00.00.log")), FFileHelper::EEncodingOptions::ForceUTF8);
	TestEqual(TEXT("Log for run 2's report once the newest backup has no session line"), AttachedLog(LogFilePath, RunThatDiedEarly), FString());

	IFileManager::Get().DeleteDirectory(*Root, false, true);
	return true;
}

#endif
