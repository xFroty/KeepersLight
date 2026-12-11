"""Where the wreck of the Constance lies and how the low-tide sandbar runs out to her.

All numbers are Unreal centimetres in the island's frame, turned so that +x runs
from the island's middle out along the wreck's bearing, +y to the side of it and
z is the world's height. Source/KeepersLight/Rules/KeeperTide.h repeats the
numbers the game needs; keep the two the same.
"""
import math

import island_shape as island

# Degrees round the island, as Unreal measures yaw. The way out here is clear of rocks.
BEARING = 186.0
# Top of the sand and of the reef. The sea stands at island.SEA_LEVEL and drops to SEA_EBB.
BAR_TOP = 58.0
SEA_EBB = -30.0
# How far the sandbar lies below its low-tide place while the water is in.
BAR_SINK = 150.0

COAST = island.coast_radius(math.radians(BEARING))
# The sandbar starts buried in the turf and ends under the lip of the reef.
BAR_START = COAST - 640.0
REEF_AT = COAST + 1720.0
# Half the reef's size: towards the shore, towards the open sea and to either side.
REEF_NEAR, REEF_FAR, REEF_SIDE = 900.0, 640.0, 1050.0
BAR_END = REEF_AT - REEF_NEAR + 200.0


def bend(r):
    """How far to one side the middle of the sandbar runs at distance r."""
    t = min(1.0, max(0.0, (r - BAR_START) / (BAR_END - BAR_START)))
    return 120.0 * math.sin(t * math.tau) * math.sin(t * math.pi)


def to_world(r, side):
    a = math.radians(BEARING)
    return r * math.cos(a) - side * math.sin(a), r * math.sin(a) + side * math.cos(a)


def ground(r, side):
    """The island's own height under a point of the turned frame."""
    return island.height(*to_world(r, side))
