// Copyright BugSplat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * The one clock for every time BugSplat writes in this process, so breadcrumbs and session replay frames
 * line up. The wall clock is read once, on first use; later times advance with a monotonic clock, so a
 * clock change during the session can't reorder anything.
 */
class BUGSPLATBREADCRUMBS_API FBugSplatSessionClock
{
public:
	/** Now, in Unix microseconds UTC. Safe from any thread. */
	static int64 Now();

	/** The wall clock time of the first use, in Unix microseconds UTC. */
	static int64 GetSessionStart();

	/** The 16-byte session id that every BugSplat file written by this process carries. */
	static void GetSessionId(uint8 OutSessionId[16]);
};
