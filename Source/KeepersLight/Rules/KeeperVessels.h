#pragma once

#include "CoreMinimal.h"
#include "Rules/KeeperNight.h"

/** What the keeper does about a call from the water, or does not. */
enum class EKeeperAnswer : uint8
{
	Guided,
	Burned,
	Ignored
};

/** One call over the radio during a night. */
struct FKeeperCall
{
	/** When, as a share of the night. */
	float At = 0.f;
	/** A boat in trouble, or something that only shows lamps. */
	bool bReal = true;
};

/** What an answer brings. */
struct FKeeperAnswerResult
{
	/** Flares handed over at once. */
	int32 Flares = 0;
	/** A crate washes ashore. */
	bool bCrate = false;
	/** Added to the time the lamp has been dark tonight. */
	float Darkness = 0.f;
	/** What comes ashore from that side; empty when nothing does. */
	FKeeperWave Party;

	bool Lands() const { return Party.Drowned + Party.Skitters + Party.Brutes > 0; }
};

/**
 * The great lamp, drawn into a beam, runs hot. Held too long it burns out and is
 * dark until it has cooled.
 */
struct FKeeperLampHeat
{
	/** Seconds of burning from cold to burnt out, seconds dark after that, and seconds to cool unhurt. */
	static constexpr float BurnSeconds = 8.f;
	static constexpr float DarkSeconds = 6.f;
	static constexpr float CoolSeconds = 10.f;

	/** 0 cold, 1 burnt out. */
	float Heat = 0.f;
	bool bBurntOut = false;

	/** Returns true at the moment it burns out. */
	bool Advance(float Seconds, bool bBurning)
	{
		if (bBurntOut)
		{
			Heat = FMath::Max(0.f, Heat - Seconds / DarkSeconds);
			bBurntOut = Heat > 0.f;
			return false;
		}
		if (!bBurning)
		{
			Heat = FMath::Max(0.f, Heat - Seconds / CoolSeconds);
			return false;
		}
		Heat = FMath::Min(1.f, Heat + Seconds / BurnSeconds);
		bBurntOut = Heat >= 1.f;
		return bBurntOut;
	}

	/** Seconds of darkness still to sit out. */
	float DarkLeft() const { return bBurntOut ? Heat * DarkSeconds : 0.f; }
};

/** The great lamp as a weapon, and the vessels it is asked to judge. */
namespace KeeperVesselRules
{
	/** Heat the beam puts into one of the drowned each second, and how wide of the mark it still burns. */
	constexpr float LampDamage = 75.f;
	constexpr float LampSpread = 3.f;

	/** How long a call waits for an answer. */
	constexpr float WaitSeconds = 40.f;
	/** The light held on one this long shows what it is. */
	constexpr float IdentifySeconds = 2.f;
	/** The beam held on one that has been seen for this long destroys it. */
	constexpr float ScuttleSeconds = 3.f;
	/** Burning a real boat counts against the lamp like this much darkness. */
	constexpr float WreckDarkness = 12.f;
	constexpr int32 CrateFlares = 3;
	constexpr int32 CrateFuel = 1;
	/** How far out from the middle of the island they lie. */
	constexpr float NearDistance = 6000.f;
	constexpr float FarDistance = 9500.f;
	constexpr int32 Nights = 3;

	inline int32 CallsOn(int32 Night)
	{
		return Night <= 1 ? 1 : 2;
	}

	/**
	 * The calls of a whole run, night by night. Which are real is dealt from a
	 * mixed bag, so that one answer says nothing sure about the next.
	 */
	inline TArray<TArray<FKeeperCall>> Plan(FRandomStream& Luck)
	{
		TArray<bool> Bag = { true, true, false, false, Luck.RandRange(0, 1) == 0 };
		for (int32 Index = Bag.Num() - 1; Index > 0; --Index)
		{
			Bag.Swap(Index, Luck.RandRange(0, Index));
		}
		// Never near the end of a night: the keeper must have time to answer. The
		// first night's comes early, so it is learnt before the tide goes out.
		const float Times[Nights][2] = { { 0.14f, 0.f }, { 0.10f, 0.52f }, { 0.12f, 0.55f } };
		TArray<TArray<FKeeperCall>> Run;
		int32 Dealt = 0;
		for (int32 Night = 0; Night < Nights; ++Night)
		{
			TArray<FKeeperCall>& Calls = Run.AddDefaulted_GetRef();
			for (int32 Index = 0; Index < CallsOn(Night + 1); ++Index)
			{
				const float At = Times[Night][Index] + static_cast<float>(Luck.FRandRange(-0.025f, 0.025f));
				Calls.Add({ At, Bag[Dealt++] });
			}
		}
		return Run;
	}

	inline FKeeperAnswerResult Answer(bool bReal, EKeeperAnswer Given, int32 Night, int32 Level)
	{
		FKeeperAnswerResult Result;
		if (bReal)
		{
			Result.bCrate = Given == EKeeperAnswer::Guided;
			Result.Darkness = Given == EKeeperAnswer::Burned ? WreckDarkness : 0.f;
			return Result;
		}
		if (Given == EKeeperAnswer::Burned)
		{
			Result.Flares = 1;
			return Result;
		}
		const int32 Late = FMath::Clamp(Night, 1, Nights) - 1;
		// Shown the way in, they come in strength; left alone, only a few drift ashore.
		if (Given == EKeeperAnswer::Guided)
		{
			Result.Party.Drowned = Late > 0 ? 3 : 2;
			Result.Party.Skitters = Late > 0 ? 3 : 2;
			Result.Party.Brutes = Late > 1 ? 1 : 0;
		}
		else
		{
			Result.Party.Drowned = Late;
			Result.Party.Skitters = 2;
		}
		const float Crowd = KeeperNightRules::Difficulty(Level).Crowd;
		for (int32* Common : { &Result.Party.Drowned, &Result.Party.Skitters })
		{
			*Common = *Common ? FMath::Max(1, FMath::RoundToInt(*Common * Crowd)) : 0;
		}
		return Result;
	}

	/** The compass point a yaw faces: north is +Y and east is -X, as the game mode has it. */
	inline const TCHAR* Compass(float Yaw)
	{
		static const TCHAR* Names[] = { TEXT("west"), TEXT("north-west"), TEXT("north"), TEXT("north-east"),
			TEXT("east"), TEXT("south-east"), TEXT("south"), TEXT("south-west") };
		return Names[FMath::RoundToInt(FRotator::ClampAxis(Yaw) / 45.f) % 8];
	}
}
