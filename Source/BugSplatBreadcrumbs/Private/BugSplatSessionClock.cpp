// Copyright BugSplat. All Rights Reserved.

#include "BugSplatSessionClock.h"

#include "Misc/App.h"
#include <chrono>

namespace BugSplatSessionClock
{
	struct FSession
	{
		int64 StartWall;
		std::chrono::steady_clock::time_point StartMonotonic;
		uint8 Id[16];
	};

	static void PutUint32(uint8* Out, uint32 Value)
	{
		Out[0] = uint8(Value);
		Out[1] = uint8(Value >> 8);
		Out[2] = uint8(Value >> 16);
		Out[3] = uint8(Value >> 24);
	}

	static FSession MakeSession()
	{
		FSession Session;
		Session.StartMonotonic = std::chrono::steady_clock::now();
		Session.StartWall = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
		const FGuid SessionId = FApp::GetSessionId();
		PutUint32(Session.Id, SessionId.A);
		PutUint32(Session.Id + 4, SessionId.B);
		PutUint32(Session.Id + 8, SessionId.C);
		PutUint32(Session.Id + 12, SessionId.D);
		return Session;
	}

	static const FSession& Get()
	{
		static const FSession Session = MakeSession();
		return Session;
	}
}

int64 FBugSplatSessionClock::Now()
{
	const BugSplatSessionClock::FSession& Session = BugSplatSessionClock::Get();
	return Session.StartWall + std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - Session.StartMonotonic).count();
}

int64 FBugSplatSessionClock::GetSessionStart()
{
	return BugSplatSessionClock::Get().StartWall;
}

void FBugSplatSessionClock::GetSessionId(uint8 OutSessionId[16])
{
	FMemory::Memcpy(OutSessionId, BugSplatSessionClock::Get().Id, 16);
}
