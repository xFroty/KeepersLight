#pragma once

#include "CoreMinimal.h"

enum class EKeeperCreatureMood : uint8
{
	/** The creature stands in light and backs away. */
	Flee,
	/** The player is safe in light, so the creature circles outside it. */
	Stalk,
	/** The player is in the dark and out of reach. */
	Hunt,
	/** The player is in the dark and within reach. */
	Attack
};

namespace KeeperCreatureRules
{
	inline EKeeperCreatureMood Decide(bool bCreatureLit, bool bPlayerLit, float Distance, float AttackRange)
	{
		if (bCreatureLit)
		{
			return EKeeperCreatureMood::Flee;
		}
		if (bPlayerLit)
		{
			return EKeeperCreatureMood::Stalk;
		}
		return Distance <= AttackRange ? EKeeperCreatureMood::Attack : EKeeperCreatureMood::Hunt;
	}

	/**
	 * Whether Point is inside a light at Origin. A half angle of 180 degrees is an
	 * all-round light; anything smaller is a cone along Forward.
	 */
	inline bool IsInLight(const FVector& Point, const FVector& Origin, const FVector& Forward, float Radius, float HalfAngleDegrees)
	{
		const FVector ToPoint = Point - Origin;
		if (HalfAngleDegrees >= 180.f)
		{
			// Lamps hang above the ground, so reach is measured on the ground plane.
			return ToPoint.SizeSquared2D() <= FMath::Square(Radius);
		}
		if (ToPoint.SizeSquared() > FMath::Square(Radius))
		{
			return false;
		}
		const float Cosine = FVector::DotProduct(ToPoint.GetSafeNormal(), Forward.GetSafeNormal());
		return Cosine >= FMath::Cos(FMath::DegreesToRadians(HalfAngleDegrees));
	}
}
