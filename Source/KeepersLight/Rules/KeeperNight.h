#pragma once

#include "CoreMinimal.h"

/** Something the storm does to the keeper's power during a night. */
enum class EKeeperStormEvent : uint8
{
	/** Lightning trips the breaker on the tower: every lamp goes out until it is reset. */
	BreakerTrips,
	/** Water gets into the generator: it stops until it is cranked again. */
	GeneratorStalls
};

struct FKeeperStormBeat
{
	/** When it happens, as a share of the night. */
	float At = 0.f;
	EKeeperStormEvent Event = EKeeperStormEvent::BreakerTrips;
};

/** What the player's choice of difficulty changes. */
struct FKeeperDifficulty
{
	const TCHAR* Name;
	/** Times the creatures' hunting speed. */
	float Speed;
	/** Health one blow takes. */
	float Blow;
	/** Added to the seconds a frightened creature keeps backing off. */
	float Fright;
	/** How long the great lamp may stay dark in one night before the ship is lost. */
	float DarkAllowance;
};

/** How hard each night is. Plain data so it can be tested without a world. */
namespace KeeperNightRules
{
	constexpr int32 Difficulties = 3;
	/** The one the game is balanced for. */
	constexpr int32 NormalDifficulty = 1;

	inline const FKeeperDifficulty& Difficulty(int32 Level)
	{
		static const FKeeperDifficulty Levels[Difficulties] = {
			{ TEXT("Calm"), 0.85f, 14.f, 1.5f, 75.f },
			{ TEXT("Keeper"), 1.f, 22.f, 0.f, 50.f },
			{ TEXT("Storm"), 1.f, 34.f, -0.5f, 38.f },
		};
		return Levels[FMath::Clamp(Level, 0, Difficulties - 1)];
	}

	inline int32 Creatures(int32 Night)
	{
		return FMath::Clamp(Night, 1, 3);
	}

	/** Ground speed of a hunting creature. The keeper walks at 380 and runs at 620. */
	inline float HuntSpeed(int32 Night)
	{
		return 300.f + 40.f * (FMath::Clamp(Night, 1, 3) - 1);
	}

	/**
	 * How long a creature keeps backing off after the light leaves it. This is the
	 * keeper's window to crank the generator or throw the breaker.
	 */
	inline float FrightSeconds(int32 Night)
	{
		return 4.f - 0.75f * (FMath::Clamp(Night, 1, 3) - 1);
	}

	inline TArray<FKeeperStormBeat> Storm(int32 Night)
	{
		using E = EKeeperStormEvent;
		switch (FMath::Clamp(Night, 1, 3))
		{
		case 1:
			return { { 0.45f, E::BreakerTrips } };
		case 2:
			return { { 0.28f, E::GeneratorStalls }, { 0.66f, E::BreakerTrips } };
		default:
			return { { 0.18f, E::BreakerTrips }, { 0.47f, E::GeneratorStalls }, { 0.74f, E::BreakerTrips } };
		}
	}
}
