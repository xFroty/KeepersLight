#pragma once

#include "CoreMinimal.h"

/** Something the storm does to the keeper's power during a night. */
enum class EKeeperStormEvent : uint8
{
	/** Lightning trips the breaker on the tower: every lamp goes out until it is reset. */
	BreakerTrips,
	/** Water gets into the generator: it stops until it is cranked again. */
	GeneratorStalls,
	/** Something is beating on it: fuel spills, and after a few blows it stops. */
	GeneratorBattered
};

/** The kinds of thing that come out of the sea. */
enum class EKeeperBreed : uint8
{
	/** Shaped like a man. It circles the light, and sometimes dares it. */
	Drowned,
	/** Small, quick and frail, and never alone. */
	Skitter,
	/** Big and slow. Light does not trouble it, and it goes for the generator. */
	Brute,
	/** What leads them, on the last night. It goes for the breaker and calls up others. */
	Captain
};

struct FKeeperBreed
{
	/** Heat it takes to destroy. */
	float Vitality;
	/** Times the night's hunting speed, and times the difficulty's blow. */
	float Speed;
	float Blow;
	/** Against a drowned. */
	float Size;
	/** Times how long light frightens it. Zero: light does not frighten it at all. */
	float Fear;
};

/** One party coming ashore together. */
struct FKeeperWave
{
	/** When, as a share of the night. */
	float At = 0.f;
	int32 Drowned = 0;
	int32 Skitters = 0;
	int32 Brutes = 0;
	bool bCaptain = false;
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
	/** Times the number that come ashore, and how soon they lose patience with a light. */
	float Crowd;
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
			{ TEXT("Calm"), 0.85f, 12.f, 1.5f, 75.f, 0.55f },
			{ TEXT("Keeper"), 1.f, 18.f, 0.f, 50.f, 1.f },
			{ TEXT("Storm"), 1.f, 28.f, -0.5f, 38.f, 1.35f },
		};
		return Levels[FMath::Clamp(Level, 0, Difficulties - 1)];
	}

	inline const FKeeperBreed& Breed(EKeeperBreed Kind)
	{
		static const FKeeperBreed Breeds[] = {
			{ 100.f, 1.f, 1.f, 1.f, 1.f },
			{ 35.f, 1.3f, 0.45f, 0.62f, 0.5f },
			{ 420.f, 0.6f, 1.8f, 1.45f, 0.f },
			{ 1200.f, 0.5f, 2.2f, 2.3f, 0.f },
		};
		return Breeds[static_cast<int32>(Kind)];
	}

	/** What comes ashore on a night, in order. */
	inline TArray<FKeeperWave> Waves(int32 Night, int32 Level)
	{
		TArray<FKeeperWave> Tide;
		switch (FMath::Clamp(Night, 1, 3))
		{
		case 1:
			Tide = { { 0.04f, 1 }, { 0.24f, 2 }, { 0.46f, 1, 4 }, { 0.68f, 3, 2 } };
			break;
		case 2:
			Tide = { { 0.03f, 3 }, { 0.18f, 2, 4 }, { 0.38f, 2, 0, 1 }, { 0.58f, 3, 4 }, { 0.76f, 2, 3, 1 } };
			break;
		default:
			Tide = { { 0.03f, 3, 3 }, { 0.17f, 2, 0, 1 }, { 0.32f, 2, 6 }, { 0.47f, 2, 0, 0, true }, { 0.65f, 3, 3, 1 }, { 0.78f, 3, 4 } };
			break;
		}
		const float Crowd = Difficulty(Level).Crowd;
		for (FKeeperWave& Wave : Tide)
		{
			// The common ones come in greater or smaller number; the big ones are as written.
			Wave.Drowned = Wave.Drowned ? FMath::Max(1, FMath::RoundToInt(Wave.Drowned * Crowd)) : 0;
			Wave.Skitters = Wave.Skitters ? FMath::Max(1, FMath::RoundToInt(Wave.Skitters * Crowd)) : 0;
		}
		return Tide;
	}

	/** How long one waits at the edge of a light before it will rush in. */
	inline float PatienceSeconds(int32 Night)
	{
		return 9.f - 1.5f * (FMath::Clamp(Night, 1, 3) - 1);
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
