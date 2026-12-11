#pragma once

#include "CoreMinimal.h"

/**
 * When the tide draws out each night and where the wreck it uncovers lies.
 * Plain data so it can be tested without a world.
 */
namespace KeeperTideRules
{
	/** Shares of a night between which the water is out. */
	constexpr float OutAt = 0.3f;
	constexpr float BackAt = 0.75f;
	/** Seconds the water takes to draw off, and to come back. */
	constexpr float EbbSeconds = 8.f;
	constexpr float FloodSeconds = 5.f;
	/** Warnings given this long before it turns. */
	constexpr float WarnSeconds = 15.f;
	constexpr float LastSeconds = 6.f;
	/** What a keeper caught out there loses. The wave never takes the last of it. */
	constexpr float WashDamage = 35.f;
	constexpr float WashSpares = 8.f;

	// The rest repeats Tools/wreck_shape.py: the models are made to these numbers.

	/** Degrees round the island at which she lies. */
	constexpr float Bearing = 186.f;
	/** Height of the sea with the tide in and out. */
	constexpr float SeaIn = 40.f;
	constexpr float SeaOut = -30.f;
	/** Top of the sandbar and the reef, and how far under the bar lies while the tide is in. */
	constexpr float SandTop = 58.f;
	constexpr float SandSink = 150.f;
	/** Distance from the island's middle to the middle of the reef. */
	constexpr float ReefAt = 5591.f;

	/** The island's coast, as Tools/island_shape.py draws it. */
	inline float CoastRadius(float Radians)
	{
		return 4150.f + 190.f * FMath::Sin(3.f * Radians + 1.3f) + 130.f * FMath::Sin(5.f * Radians + 0.4f)
			+ 70.f * FMath::Sin(11.f * Radians + 2.2f);
	}

	/** A point in the wreck's own frame: along her bearing from the middle of the island, aside of it, and up. */
	inline FVector Place(float Along, float Aside, float Height)
	{
		return FRotator(0.f, Bearing, 0.f).RotateVector(FVector(Along, Aside, 0.f)) + FVector(0.f, 0.f, Height);
	}

	/** Whether a spot is out where the returning water will have it: past the shore, on the wreck's side. */
	inline bool IsOut(const FVector& At)
	{
		const FVector Local = FRotator(0.f, Bearing, 0.f).UnrotateVector(At);
		return Local.X > 0.f && FMath::Abs(Local.Y) < 1400.f
			&& At.Size2D() > CoastRadius(FMath::Atan2(At.Y, At.X)) - 210.f;
	}
}
