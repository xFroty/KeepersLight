#pragma once

#include "CoreMinimal.h"

/** Something the keeper turns up at dawn and keeps for the rest of the run. */
enum class EKeeperUpgrade : uint8
{
	WiderLens,
	HotFilament,
	SpareCells,
	FlareSatchel,
	Oilskin,
	SeaLegs,
	DryTinder,
	Count
};

namespace KeeperUpgradeRules
{
	/** How many are laid out to pick from. */
	constexpr int32 Choices = 3;

	constexpr float LensWiden = 1.4f;
	constexpr float FilamentDamage = 1.4f;
	constexpr float CellsDrain = 0.65f;
	constexpr int32 SatchelFlares = 3;
	constexpr float OilskinDamage = 0.7f;
	constexpr float LegsBreath = 1.5f;
	constexpr float LegsSpeed = 1.1f;
	constexpr float TinderBurn = 1.5f;

	inline const TCHAR* Name(EKeeperUpgrade Upgrade)
	{
		static const TCHAR* Names[] = { TEXT("WIDER LENS"), TEXT("HOT FILAMENT"), TEXT("SPARE CELLS"), TEXT("FLARE SATCHEL"),
			TEXT("THICK OILSKIN"), TEXT("SEA LEGS"), TEXT("DRY TINDER") };
		return Names[static_cast<int32>(Upgrade)];
	}

	inline const TCHAR* Effect(EKeeperUpgrade Upgrade)
	{
		static const TCHAR* Effects[] = { TEXT("The torch and its beam spread much wider"), TEXT("The beam burns them far faster"),
			TEXT("The torch lasts half as long again"), TEXT("Carry three more flares, and take them now"),
			TEXT("Their blows hurt much less"), TEXT("Run faster, and for longer"), TEXT("The fire barrels burn far longer") };
		return Effects[static_cast<int32>(Upgrade)];
	}

	/** Up to Choices different upgrades the keeper does not have yet. Taken holds one bit for each. */
	inline TArray<EKeeperUpgrade> Offer(uint32 Taken, FRandomStream& Random)
	{
		TArray<EKeeperUpgrade> Left;
		for (int32 Index = 0; Index < static_cast<int32>(EKeeperUpgrade::Count); ++Index)
		{
			if (!(Taken & (1u << Index)))
			{
				Left.Add(static_cast<EKeeperUpgrade>(Index));
			}
		}
		TArray<EKeeperUpgrade> Laid;
		while (Laid.Num() < Choices && Left.Num() > 0)
		{
			const int32 Pick = Random.RandRange(0, Left.Num() - 1);
			Laid.Add(Left[Pick]);
			Left.RemoveAt(Pick);
		}
		return Laid;
	}
}
