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

/**
 * Stands in for the Android SDK: a run registers paths at its start, and a later launch reads whatever is at the
 * crashed run's paths, or at its own when it can't find the crashed run's.
 */
namespace BugSplatNextLaunchTest
{
	static const FString Breadcrumbs = FBugSplatBreadcrumbs::GetFileName();
	static const FString Replay = FBugSplatReplayModule::GetReplayFileName();
	static const FString LogName = TEXT("Game.log");

	struct FGame
	{
		explicit FGame(const TCHAR* Name)
			: Base(BugSplatSessionFilesTest::MakeRoot(Name))
			, Root(FPaths::Combine(Base, TEXT("Sessions")))
			, LogFilePath(FPaths::Combine(Base, TEXT("Logs"), LogName))
		{
		}

		~FGame()
		{
			IFileManager::Get().DeleteDirectory(*Base, false, true);
		}

		/** The engine backs up the last run's log and starts a new one before any plugin starts. */
		void RotateLog()
		{
			++Launches;
			if (bLog)
			{
				const FString Backup = FPaths::Combine(Base, TEXT("Logs"), FString::Printf(TEXT("Game-backup-2026.12.18-09.00.%02d.log"), Launches));
				if (IFileManager::Get().FileExists(*LogFilePath))
				{
					IFileManager::Get().Move(*Backup, *LogFilePath);
				}
				FFileHelper::SaveStringToFile(TEXT("LogInit: Display: Starting Game.\n"), *LogFilePath);
			}
		}

		/** A launch that reaches the plugin. Returns the new run's id. */
		FString Launch()
		{
			RotateLog();

			TArray<FString> On;
			TArray<FString> Off;
			(bReplay ? On : Off).Add(Replay);
			(bBreadcrumbs ? On : Off).Add(Breadcrumbs);
			BugSplatSessionFiles::PrepareForReports(Root, On, Off, bLog ? LogFilePath : FString(), LogName, MaxRuns);

			// Ids sort by the second they were made in, and these launches all happen in the same one.
			FGuid Guid = FGuid::NewGuid();
			Guid.A = uint32(Launches);
			const FString Id = Guid.ToString(EGuidFormats::DigitsWithHyphens).ToLower();
			const FString Live = BugSplatSessionFiles::GetLiveFolder(Root, Id);
			if (bLog)
			{
				IFileManager::Get().MakeDirectory(*Live, true);
				BugSplatSessionFilesTest::WriteLog(LogFilePath, *Id);
			}
			for (const FString& FileName : On)
			{
				FFileHelper::SaveStringToFile(FileName + TEXT(" of ") + Id, *FPaths::Combine(Live, FileName));
			}
			return Id;
		}

		/** What the SDK reads at a path the run registered. */
		FString Read(const FString& Id, const FString& FileName) const
		{
			FString Text;
			FFileHelper::LoadFileToString(Text, *FPaths::Combine(BugSplatSessionFiles::GetFolder(Root, Id), FileName), FFileHelper::EHashOptions::None, FILEREAD_Silent);
			return Text;
		}

		bool HasOwn(const FString& Id, const FString& FileName) const
		{
			return Read(Id, FileName) == FileName + TEXT(" of ") + Id;
		}

		bool HasOwnLog(const FString& Id) const
		{
			return Read(Id, LogName).EndsWith(FString::Printf(TEXT("Last line of %s\n"), *Id));
		}

		bool HasNothing(const FString& Id) const
		{
			return Read(Id, Replay).IsEmpty() && Read(Id, Breadcrumbs).IsEmpty() && Read(Id, LogName).IsEmpty();
		}

		int32 NumRuns() const
		{
			TArray<FString> Folders;
			IFileManager::Get().FindFiles(Folders, *FPaths::Combine(Root, TEXT("*")), false, true);
			return Folders.Num();
		}

		const FString Base;
		const FString Root;
		const FString LogFilePath;
		bool bReplay = true;
		bool bBreadcrumbs = true;
		bool bLog = true;
		int32 MaxRuns = 5;
		int32 Launches = 0;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBugSplatSessionFilesNextLaunchTest, "BugSplat.SessionFiles.NextLaunch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FBugSplatSessionFilesNextLaunchTest::RunTest(const FString& Parameters)
{
	using namespace BugSplatNextLaunchTest;

	FGame Game(TEXT("NextLaunch"));
	const FString First = Game.Launch();
	TestTrue(TEXT("The run that is recording has nothing at its registered paths"), Game.HasNothing(First));

	// Crashes twice in a row, with a launch in between that dies before the plugin starts.
	const FString Second = Game.Launch();
	Game.RotateLog();
	const FString Third = Game.Launch();
	for (const FString& Crashed : { First, Second })
	{
		TestTrue(TEXT("Replay is the crashed run's"), Game.HasOwn(Crashed, Replay));
		TestTrue(TEXT("Breadcrumbs are the crashed run's"), Game.HasOwn(Crashed, Breadcrumbs));
		TestTrue(TEXT("The log is the crashed run's"), Game.HasOwnLog(Crashed));
	}
	TestTrue(TEXT("The SDK's fallback to the current run's paths finds nothing"), Game.HasNothing(Third));

	// Offline launches. The files stay until MaxRuns later runs have started.
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Game.Launch();
	}
	TestTrue(TEXT("Files are kept while the report waits"), Game.HasOwn(First, Replay) && Game.HasOwnLog(First));
	Game.Launch();
	TestTrue(TEXT("A run past the limit is removed"), Game.HasNothing(First));
	TestTrue(TEXT("The run after it is kept"), Game.HasOwn(Second, Replay) && Game.HasOwnLog(Second));
	TestEqual(TEXT("Run folders, this run's included"), Game.NumRuns(), Game.MaxRuns + 1);

	// Crashes reported at crash time need no earlier run.
	Game.MaxRuns = 0;
	Game.Launch();
	TestEqual(TEXT("Run folders when none are kept"), Game.NumRuns(), 1);
	BugSplatSessionFiles::RemoveOthers(Game.Root, FString());
	TestFalse(TEXT("The sessions folder is kept with crash reporting off"), IFileManager::Get().DirectoryExists(*Game.Root));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBugSplatSessionFilesNextLaunchSettingsTest, "BugSplat.SessionFiles.NextLaunchSettings",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FBugSplatSessionFilesNextLaunchSettingsTest::RunTest(const FString& Parameters)
{
	using namespace BugSplatNextLaunchTest;

	for (int32 Mask = 0; Mask < 8; ++Mask)
	{
		FGame Game(TEXT("NextLaunchSettings"));
		Game.bReplay = (Mask & 1) != 0;
		Game.bBreadcrumbs = (Mask & 2) != 0;
		Game.bLog = (Mask & 4) != 0;
		const FString Crashed = Game.Launch();
		Game.Launch();
		TestEqual(FString::Printf(TEXT("Replay, mask %d"), Mask), Game.HasOwn(Crashed, Replay), Game.bReplay);
		TestEqual(FString::Printf(TEXT("Breadcrumbs, mask %d"), Mask), Game.HasOwn(Crashed, Breadcrumbs), Game.bBreadcrumbs);
		TestEqual(FString::Printf(TEXT("Log, mask %d"), Mask), Game.HasOwnLog(Crashed), Game.bLog);
		TestEqual(FString::Printf(TEXT("Nothing left behind, mask %d"), Mask), Game.HasNothing(Crashed), Mask == 0);
	}

	// Replay is turned off while one report waits with its files already moved, and another crash is new.
	FGame Game(TEXT("NextLaunchTurnedOff"));
	const FString Waiting = Game.Launch();
	const FString Crashed = Game.Launch();
	Game.bReplay = false;
	Game.Launch();
	for (const FString& Run : { Waiting, Crashed })
	{
		TestTrue(TEXT("Replay is removed once it is off"), Game.Read(Run, Replay).IsEmpty());
		TestTrue(TEXT("Breadcrumbs are kept"), Game.HasOwn(Run, Breadcrumbs));
		TestTrue(TEXT("The log is kept"), Game.HasOwnLog(Run));
	}
	TestFalse(TEXT("The replay that was never moved is kept"), IFileManager::Get().FileExists(*FPaths::Combine(BugSplatSessionFiles::GetLiveFolder(Game.Root, Crashed), Replay)));

	const FString Id = BugSplatSessionFiles::NewSessionId();
	TestFalse(TEXT("A new session id has a folder"), BugSplatSessionFiles::GetFolder(Game.Root, Id).IsEmpty());
	TestEqual(TEXT("A new session id starts with the time"), Id.Left(6), FString::Printf(TEXT("%08x"), uint32(FDateTime::UtcNow().ToUnixTimestamp())).Left(6));
	return true;
}

#endif
