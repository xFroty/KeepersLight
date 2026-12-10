"""The shape of the island, shared by the Blender model and the level script.

All numbers are Unreal centimetres. The coastline is a sum of sines so that the
sea material can repeat it exactly when it draws foam.
"""
import math

SEA_LEVEL = 40.0
GROUND = 100.0

# The keeper's shed. Its roof is measured from this point: across in x, and "depth" from
# the back wall out toward the generator (+y). The rain material keeps the inside dry.
SHED = (250, -830)
SHED_SINK = 4.0
ROOF_ACROSS = (-290.0, 275.0)
ROOF_DEPTH = (-25.0, 235.0)
ROOF_BACK = 235.0
ROOF_RISE = 0.157

# (amplitude, lobes, phase)
COAST = ((190.0, 3, 1.3), (130.0, 5, 0.4), (70.0, 11, 2.2))
COAST_RADIUS = 4150.0

# Places that must stay level: (x, y, radius)
FLAT = (
    (900, 0, 650), (250, -560, 520), (-700, 0, 350),
    (-900, 900, 300), (-1500, -800, 300), (400, 1800, 300),
)

# Ways worn bare by the keepers' boots: the ground material browns them and no grass grows there.
PATHS = (
    ((-700, 0), (640, 0)), ((-700, 0), (230, -470)), ((230, -470), (250, -780)), ((640, 0), (320, -470)),
    ((-700, 0), (-3550, 80)), ((-700, 0), (-890, 860)), ((-700, 0), (-1470, -780)), ((640, 60), (410, 1760)),
)


def path_distance(x, y):
    best = 1e9
    for (ax, ay), (bx, by) in PATHS:
        dx, dy = bx - ax, by - ay
        t = min(1.0, max(0.0, ((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy)))
        best = min(best, math.hypot(x - ax - dx * t, y - ay - dy * t))
    return best


def coast_radius(angle):
    return COAST_RADIUS + sum(a * math.sin(n * angle + p) for a, n, p in COAST)


def _hash(ix, iy):
    value = math.sin(ix * 127.1 + iy * 311.7) * 43758.5453
    return value - math.floor(value)


def noise(x, y):
    ix, iy = math.floor(x), math.floor(y)
    fx, fy = x - ix, y - iy
    fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
    bottom = _hash(ix, iy) * (1 - fx) + _hash(ix + 1, iy) * fx
    top = _hash(ix, iy + 1) * (1 - fx) + _hash(ix + 1, iy + 1) * fx
    return (bottom * (1 - fy) + top * fy) * 2 - 1


def _smooth(t):
    t = min(1.0, max(0.0, t))
    return t * t * (3 - 2 * t)


def height(x, y):
    radius = math.hypot(x, y)
    coast = coast_radius(math.atan2(y, x))

    bumps = noise(x / 700.0, y / 700.0) * 38 + noise(x / 230.0, y / 230.0) * 12
    rough = 1.0
    for fx, fy, fr in FLAT:
        rough = min(rough, _smooth((math.hypot(x - fx, y - fy) - fr * 0.6) / (fr * 0.8)))
    land = GROUND + bumps * rough

    # The shore falls away into the sea, then the bed keeps sinking slowly.
    shore = _smooth((radius - (coast - 600)) / 1100.0)
    depth = land * (1 - shore) + (-260.0) * shore
    deeper = _smooth((radius - coast - 500) / 1500.0)
    return depth - 500.0 * deeper + noise(x / 140.0, y / 140.0) * 14 * shore
