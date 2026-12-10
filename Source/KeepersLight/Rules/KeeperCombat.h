#pragma once

#include "CoreMinimal.h"

/** The arithmetic of fighting back. Plain so it can be tested without a world. */
namespace KeeperCombatRules
{
	/** Heat the focused beam puts into one of the drowned each second. */
	constexpr float BeamDamage = 60.f;
	constexpr float BeamRange = 1600.f;
	/** How wide of the mark the beam still burns, in degrees. */
	constexpr float BeamSpread = 3.5f;
	/** The held beam eats the cell this many times faster than the plain torch. */
	constexpr float BeamDrain = 3.f;

	/**
	 * Whether a beam from Eye along Aim passes through a body: an upright capsule
	 * with its axis from Low to High. The spread lets it widen with distance.
	 */
	inline bool BeamHits(const FVector& Eye, const FVector& Aim, const FVector& Low, const FVector& High,
		float Radius, float Range, float SpreadDegrees)
	{
		FVector OnBeam;
		FVector OnBody;
		FMath::SegmentDistToSegmentSafe(Eye, Eye + Aim.GetSafeNormal() * Range, Low, High, OnBeam, OnBody);
		const float Allowed = Radius + FVector::Dist(Eye, OnBeam) * FMath::Tan(FMath::DegreesToRadians(SpreadDegrees));
		return FVector::DistSquared(OnBeam, OnBody) <= FMath::Square(Allowed);
	}
}
