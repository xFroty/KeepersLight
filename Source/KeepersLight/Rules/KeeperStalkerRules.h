#pragma once

#include "CoreMinimal.h"

/** The one that does not burn: when it comes, how fast and how hard. Plain so it can be tested without a world. */
namespace KeeperStalkerRules
{
	/** How long after landing its blow before it comes out of the sea again. */
	constexpr float ReturnSoonest = 25.f;
	constexpr float ReturnLatest = 40.f;

	/** How long a light that is not the torch holds it before it gives that way up, and how long it stays under then. */
	constexpr float Patience = 6.f;
	constexpr float AwaySoonest = 12.f;
	constexpr float AwayLatest = 20.f;

	/** Share of the night at which it first comes ashore: half way on the first, early after that. */
	inline float ArrivesAt(int32 Night)
	{
		return Night <= 1 ? 0.5f : 0.08f;
	}

	/** Whether it comes again after its blow. On the first night it only visits once. */
	inline bool Returns(int32 Night)
	{
		return Night > 1;
	}

	/** Ground speed before the difficulty's share. The keeper walks at 380. */
	inline float Speed(int32 Night)
	{
		return 175.f + 20.f * (FMath::Clamp(Night, 1, 3) - 1);
	}

	/** Health its blow takes, for each difficulty. */
	inline float Blow(int32 Level)
	{
		static const float Blows[] = { 30.f, 45.f, 55.f };
		return Blows[FMath::Clamp(Level, 0, 2)];
	}
}
