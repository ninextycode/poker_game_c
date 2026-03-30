"""Preflop 13×13 chart helpers for hand keys and export (matches ``strategy_mix_grid`` layout)."""

from __future__ import annotations

from collections.abc import Iterator

# Must match ``strategy_mix_grid.RANK_LABELS`` (rank index 0 = deuce, 12 = ace).
RANK_LABELS = ("2", "3", "4", "5", "6", "7", "8", "9", "T", "J", "Q", "K", "A")


def grid_cell_to_hand_key(i: int, j: int) -> str:
    """
    Map chart cell ``(i, j)`` to a standard preflop key.

    Same indexing as ``chart_cell_indices`` / ``plot_strategy_mix_grid``:
    ``(0,0)`` = AA, ``(12,12)`` = 22; upper triangle = suited, lower = offsuit.
    """
    if not (0 <= i < 13 and 0 <= j < 13):
        raise ValueError(f"cell indices must be in 0..12, got ({i}, {j})")
    if i == j:
        r = 12 - i
        rk = RANK_LABELS[r]
        return rk + rk
    if i < j:
        rh, rl = 12 - i, 12 - j
        return RANK_LABELS[rh] + RANK_LABELS[rl] + "s"
    rh, rl = 12 - j, 12 - i
    return RANK_LABELS[rh] + RANK_LABELS[rl] + "o"


def iter_all_hand_keys() -> Iterator[str]:
    """Row-major iteration over all 169 chart cells."""
    for i in range(13):
        for j in range(13):
            yield grid_cell_to_hand_key(i, j)


def parse_range_value(text: str) -> float | None:
    """
    Parse a user-entered weight in ``[0, 1]``.

    Accepts ``0.35``, ``35``, ``35%``, ``100%``. Returns ``None`` if empty or invalid.
    Values above 1 and at most 100 are treated as percents (e.g. ``50`` → ``0.5``).
    """
    s = text.strip()
    if not s:
        return None
    if s.endswith("%"):
        s = s[:-1].strip()
    try:
        v = float(s)
    except ValueError:
        return None
    if not (v == v):  # NaN
        return None
    if v < 0:
        return None
    if v > 1.0:
        if v <= 100.0:
            v = v / 100.0
        else:
            return None
    return float(min(1.0, max(0.0, v)))


def format_data_lines(data: dict[str, float]) -> str:
    """Emit ``data[\"KEY\"] = value`` lines for non-zero entries, keys sorted."""
    lines: list[str] = []
    for key in sorted(data.keys()):
        v = float(data[key])
        if v == 0.0:
            continue
        # Stable short decimal without float noise
        v = round(v, 10)
        if v == 0.0:
            continue
        if v == int(v):
            val_s = str(int(v))
        else:
            val_s = f"{v:.10g}".rstrip("0").rstrip(".")
        lines.append(f'data["{key}"] = {val_s}')
    return "\n".join(lines)
