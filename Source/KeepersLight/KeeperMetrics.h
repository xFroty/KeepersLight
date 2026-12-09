#pragma once

/** Measurements more than one file has to agree on. */
namespace KeeperMetrics
{
	/** The keeper's eyes above the middle of the body. */
	constexpr float EyeHeight = 68.f;
	/** Anything below this has gone off the island into the sea. */
	constexpr float SeaDepth = -60.f;
}
