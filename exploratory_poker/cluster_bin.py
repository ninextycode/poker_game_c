"""Python cluster assignment binary format (flat records, no hash map).

Written by ``distributions/*_distribution.ipynb`` and ``write_cluster_assignments``.
Converted to solver gtl maps by ``clusters_python_bin_to_gtl_explore_exec``.

Binary layout (little-endian, repeated back-to-back for each row):

    [hero_0: u8][hero_1: u8]
    [board_0: u8] ... [board_{N-1}: u8]   # N = n_board_cards (3 flop, 4 turn, 5 river)
    [cluster_id: u32]

Record size = 2 + n_board_cards + 4 bytes.

- Card bytes are stage-independent canonical form indices (0..51), one byte per card.
  They are NOT base-52 keys; base-52 encoding happens in the C++ gtl converter.
- ``cluster_id`` is an unsigned 32-bit integer (written with ``signed=False``).
- Typical output files: ``flop_clusters.bin``, ``turn_clusters.bin``, ``river_clusters.bin``.

Solver maps (``{stage}_clusters_k{num_clusters}.bin``, e.g. ``flop_clusters_k256.bin``) are gtl phmap dumps
keyed by ``CanonicalFormCards::getCardsFormId`` on the same canonical card bytes.

Legacy byte-keyed gtl maps: ``legacy_clusters_rekey_base52_explore_exec``.
"""

from __future__ import annotations

from pathlib import Path
from typing import BinaryIO, Literal, Sequence

HAND_CARDS = 2
CLUSTER_INDEX_BYTES = 4


def record_size_bytes(n_board_cards: int) -> int:
    return HAND_CARDS + n_board_cards + CLUSTER_INDEX_BYTES


def write_cluster_assignments(
    path: Path | str,
    hero_hands: Sequence[tuple[int, ...]],
    boards: Sequence[tuple[int, ...]],
    clusters: Sequence[int],
    n_board_cards: int,
    byteorder: Literal["little", "big"] = "little",
) -> None:
    """Write flat python cluster bin records (see module docstring)."""
    if not (len(hero_hands) == len(boards) == len(clusters)):
        raise ValueError("hero_hands, boards, and clusters must have the same length")
    path = Path(path)
    with path.open("wb") as f:
        for hand, board, cluster in zip(hero_hands, boards, clusters, strict=True):
            if len(hand) != HAND_CARDS:
                raise ValueError(f"expected hero hand of {HAND_CARDS} cards, got {len(hand)}")
            if len(board) != n_board_cards:
                raise ValueError(
                    f"expected board of {n_board_cards} cards, got {len(board)}"
                )
            _write_record(f, hand, board, int(cluster), byteorder)


def _write_record(
    f: BinaryIO,
    hand: tuple[int, ...],
    board: tuple[int, ...],
    cluster: int,
    byteorder: Literal["little", "big"],
) -> None:
    for c in hand:
        f.write(int(c).to_bytes(1, byteorder=byteorder))
    for c in board:
        f.write(int(c).to_bytes(1, byteorder=byteorder))
    f.write(cluster.to_bytes(CLUSTER_INDEX_BYTES, byteorder=byteorder, signed=False))


def read_cluster_assignments(
    path: Path | str,
    n_board_cards: int,
    byteorder: Literal["little", "big"] = "little",
) -> dict[tuple[tuple[int, ...], tuple[int, ...]], int]:
    """Load (hero hand, board) -> cluster id from a python cluster bin file."""
    path = Path(path)
    rec = record_size_bytes(n_board_cards)
    data = path.read_bytes()
    if len(data) % rec != 0:
        raise ValueError(
            f"file size {len(data)} is not a multiple of record size {rec} "
            f"(n_board_cards={n_board_cards})"
        )
    out: dict[tuple[tuple[int, ...], tuple[int, ...]], int] = {}
    for offset in range(0, len(data), rec):
        chunk = data[offset : offset + rec]
        hand = tuple(int(b) for b in chunk[:HAND_CARDS])
        board = tuple(
            int(b) for b in chunk[HAND_CARDS : HAND_CARDS + n_board_cards]
        )
        cluster = int.from_bytes(
            chunk[HAND_CARDS + n_board_cards :],
            byteorder=byteorder,
            signed=False,
        )
        out[(hand, board)] = cluster
    return out
