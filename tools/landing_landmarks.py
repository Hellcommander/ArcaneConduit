"""Terrain silhouettes for the eight landable Chaos Anchorage overlays."""

from math import atan2, cos, exp, hypot, pi, sin


def veil_nursery(x, y):
    """Drowned hollows with raised rings of peat."""
    r = hypot(x + 74, y - 40)
    return -6 * exp(-((r - 54) / 12) ** 2) + 5 * exp(-((r - 76) / 10) ** 2)


def foldwake(x, y):
    """Offset folds that rise into repeating stone scarps."""
    fold = x + 18 * sin(y / 34) + y * 0.30
    return 15 * max(0, cos(fold / 12)) ** 4 - 2


def patchwork(x, y):
    """Raised and recessed plates with seams running in two directions."""
    return 6 * (cos(x * pi / 27) * cos(y * pi / 33) + 0.45 * sin((x + y) / 21))


def hollowmere(x, y):
    """Deep collapse basins with high, broken rims."""
    r = min(hypot(x - 92, y + 61), hypot(x + 89, y - 38), hypot(x - 12, y - 112))
    return 8 * exp(-((r - 34) / 10) ** 2) - 16 * exp(-(r / 25) ** 2)


def fluxmere(x, y):
    """Curving channels around a raised flow front."""
    r = hypot(x - 54, y + 48)
    arm = r / 13 + 2 * atan2(y + 48, x - 54)
    return 4.5 * sin(arm) - 3.5 * max(0, -sin(arm)) ** 3


def cryosil_prime(x, y):
    """Long cryogenic fins arranged in intersecting crystal bands."""
    a = max(0, cos((x + y * 0.56) / 12)) ** 6
    b = max(0, cos((y - x * 0.41) / 17)) ** 4
    return 14 * a * (0.25 + 0.75 * b) - 3 * b


def alkahest(x, y):
    """Dissolution gullies that braid across raised mineral shelves."""
    channel = x + 26 * sin(y / 30) + 8 * sin(y / 12)
    return 5 * cos(y / 28) - 12 * max(0, cos(channel / 17)) ** 5


def shattercrust(x, y):
    """Angular slabs tapering into two crossing fault lines."""
    fault = min(abs(x + y * 0.54 - 26), abs(y - x * 0.38 + 14))
    return 8 * cos(x / 29 + y / 52) - 15 * exp(-(fault / 9) ** 2)


LANDMARKS = {
    "VeilNursery": veil_nursery,
    "Foldwake": foldwake,
    "Patchwork": patchwork,
    "Hollowmere": hollowmere,
    "Fluxmere": fluxmere,
    "Pyrezero": cryosil_prime,
    "Alkahest": alkahest,
    "Shattercrust": shattercrust,
}
