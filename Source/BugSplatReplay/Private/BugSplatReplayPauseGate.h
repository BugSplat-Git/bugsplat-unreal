// Copyright BugSplat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include <atomic>

/**
 * Decides whether replay may capture a frame. A pause blocks capture at once. A resume unblocks it later, on the
 * render thread, once the frames queued during the pause are behind it, and only if neither Pause nor BeginResume
 * was called in the meantime. The whole state is one atomic value, so a resume that finishes late can't undo a
 * newer pause.
 */
class FBugSplatReplayPauseGate
{
public:
	/** Blocks capture now. */
	void Pause()
	{
		Advance(Blocked | Paused);
	}

	/** Starts a resume. Capture stays blocked until FinishResume is called with the returned ticket. */
	uint32 BeginResume()
	{
		return Advance(Blocked);
	}

	/** Unblocks capture, unless Pause or BeginResume was called after this ticket was handed out. */
	bool FinishResume(uint32 Ticket)
	{
		return State.compare_exchange_strong(Ticket, Ticket & ~Blocked);
	}

	/** True when the latest call was Pause. */
	bool IsPaused() const
	{
		return (State.load() & Paused) != 0;
	}

	/** True while no frame may be captured: during a pause, and after it until the resume has finished. */
	bool IsBlocked() const
	{
		return (State.load() & Blocked) != 0;
	}

private:
	static constexpr uint32 Blocked = 1u;
	static constexpr uint32 Paused = 2u;
	static constexpr uint32 Step = 4u;

	// The bits above the two flags count the calls, so a ticket equals the state only while its call is the latest.
	uint32 Advance(uint32 Flags)
	{
		uint32 Old = State.load();
		uint32 New;
		do
		{
			New = ((Old & ~(Step - 1u)) + Step) | Flags;
		}
		while (!State.compare_exchange_weak(Old, New));
		return New;
	}

	std::atomic<uint32> State{ 0 };
};
