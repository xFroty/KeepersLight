#pragma once

#include "CoreMinimal.h"

enum class EKeeperPhase : uint8
{
	Day,
	Night
};

/**
 * The day/night schedule of one run. Plain data so it can be tested without a world.
 * A run starts at day 1 and is won when the last night ends.
 */
struct FKeeperClock
{
	float DayLength = 150.f;
	float NightLength = 140.f;
	int32 NightsToSurvive = 3;

	EKeeperPhase Phase = EKeeperPhase::Day;
	int32 DayNumber = 1;
	float PhaseElapsed = 0.f;
	bool bSurvived = false;

	float PhaseLength() const
	{
		return Phase == EKeeperPhase::Day ? DayLength : NightLength;
	}

	float PhaseRemaining() const
	{
		return FMath::Max(0.f, PhaseLength() - PhaseElapsed);
	}

	float PhaseAlpha() const
	{
		return PhaseLength() > 0.f ? FMath::Clamp(PhaseElapsed / PhaseLength(), 0.f, 1.f) : 1.f;
	}

	/** Skips ahead until only this much of the phase is left. Never goes back. */
	void HurryTo(float Remaining)
	{
		PhaseElapsed = FMath::Max(PhaseElapsed, PhaseLength() - Remaining);
	}

	/** Moves time forward. Returns true when the phase changed or the run was won. */
	bool Advance(float Seconds)
	{
		if (bSurvived || Seconds <= 0.f)
		{
			return false;
		}

		PhaseElapsed += Seconds;
		if (PhaseElapsed < PhaseLength())
		{
			return false;
		}

		// A long frame never skips a whole phase: the next one starts from zero.
		PhaseElapsed = 0.f;
		if (Phase == EKeeperPhase::Day)
		{
			Phase = EKeeperPhase::Night;
		}
		else if (DayNumber >= NightsToSurvive)
		{
			bSurvived = true;
			Phase = EKeeperPhase::Day;
		}
		else
		{
			Phase = EKeeperPhase::Day;
			++DayNumber;
		}
		return true;
	}
};
