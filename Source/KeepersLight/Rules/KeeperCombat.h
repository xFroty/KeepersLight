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
	/** The held beam eats the cell this many times faster than the plain torch: half a minute from full. */
	constexpr float BeamDrain = 8.f;
	/** A flare that strikes; enough for any of the common ones. */
	constexpr float FlareDamage = 150.f;
	/** Per second, standing over a flare on the ground. */
	constexpr float FlareGroundDamage = 25.f;
	/** Per second, inside the circle of a burning barrel. */
	constexpr float FireDamage = 22.f;
	/** A barrel that a flare is shot into goes up all at once. */
	constexpr float FireBurstDamage = 140.f;
	constexpr float FireBurstRadius = 650.f;
	/** A drum of lamp spirit going up: what it does to them, and to a keeper standing too close. */
	constexpr float KegDamage = 600.f;
	constexpr float KegRadius = 750.f;
	constexpr float KegHurt = 45.f;
	constexpr float KegHurtRadius = 500.f;

	/** Whether something moving from From to To comes within Radius of the axis Low to High. */
	inline bool Passes(const FVector& From, const FVector& To, const FVector& Low, const FVector& High, float Radius)
	{
		FVector OnPath;
		FVector OnBody;
		FMath::SegmentDistToSegmentSafe(From, To, Low, High, OnPath, OnBody);
		return FVector::DistSquared(OnPath, OnBody) <= FMath::Square(Radius);
	}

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
