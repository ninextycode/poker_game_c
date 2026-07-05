import numpy as np
import json
import ompeval_py
from file_utils import load_bytes


def read_dist_bin(
    byte_buffer, byteorder: str = "little"
):
    """
    Read a single CombinationDist binary block written by C++:
    Layout: [4-byte n][1-byte count-bytes][n * u16 ids][n * (u16 or u32) counts]
    - count-bytes is 2 or 4, indicating the width of counts.
    - byteorder controls endianness when interpreting integers.
    """
    if byteorder not in ("little", "big"):
        raise ValueError("byteorder must be 'little' or 'big'")

    mv = load_bytes(byte_buffer)
   
    if len(mv) < 5:
        raise ValueError("Buffer too small to contain header (need at least 5 bytes)")

    n = int.from_bytes(mv[:4].tobytes(), byteorder=byteorder, signed=False)
    count_bytes = mv[4]
    if count_bytes not in (2, 4):
        raise ValueError(f"Invalid count-bytes value {count_bytes}, expected 2 or 4")

    expected_size = 4 + 1 + 2 * n + count_bytes * n
    if len(mv) != expected_size:
        raise ValueError(
            f"Buffer size {len(mv)} does not match expected {expected_size} for n={n}, count_bytes={count_bytes}"
        )

    endian = "<" if byteorder == "little" else ">"
    key_dtype = np.dtype(endian + "u2")
    val_dtype = np.dtype(endian + ("u2" if count_bytes == 2 else "u4"))

    keys_offset = 5
    vals_offset = keys_offset + 2 * n

    keys = np.frombuffer(mv, dtype=key_dtype, offset=keys_offset, count=n)
    vals = np.frombuffer(mv, dtype=val_dtype, offset=vals_offset, count=n)

    return {int(k): int(v) for k, v in zip(keys, vals)}



def read_dist_json(
    path
):
    data = json.load(open(path, "r"))
    dist = {}
    for k, v in zip(data["ids"], data["counts"]):
        dist[k] = v
    return dist



def read_merged_dist(bytes, byteorder: str = "little"):
    """
    Read the merged multi-hand binary format created by writeCombinationDistVectorToBinaryFile.

    Layout:
      [4-byte s]
      [1-byte tag length t]
      repeated s times: [t-byte hand_id][8-byte offset]
      followed by s concatenated per-hand blocks (each parseable by read_dist_bin)

    Returns a dict mapping (hi_byte, lo_byte) -> {id: count, ...}
    """
    if byteorder not in ("little", "big"):
        raise ValueError("byteorder must be 'little' or 'big'")

    mv = load_bytes(bytes)

    if len(mv) < 4:
        raise ValueError("Buffer too small to contain merged header (need at least 4 bytes)")

    s = int.from_bytes(mv[:4].tobytes(), byteorder=byteorder, signed=False)
    t = int.from_bytes(mv[4:5].tobytes(), byteorder=byteorder, signed=False)
    header_len = 4 + 1 + s * (t + 8)
    if len(mv) < header_len:
        raise ValueError(f"Buffer too small for header: have {len(mv)}, need {header_len}")

    tag_keys = []  # list of tags as int lists
    offsets = []    # list of int

    base = 5
    for i in range(s):
        p = base + i * (t + 8)
        cards = []
        for card_i in range(t):
            card = int.from_bytes(
                mv[p:p+1].tobytes(),
                byteorder=byteorder, 
                signed=False
            )
            cards.append(card)
            p = p + 1
        cards = sorted(cards)

        off = int.from_bytes(mv[p:p+8].tobytes(), byteorder=byteorder, signed=False)
        tag_keys.append(cards)
        offsets.append(off)

    # Compute block sizes
    sizes = []
    for i in range(s):
        start = offsets[i]
        end = offsets[i+1] if i+1 < s else len(mv)
        if end < start:
            raise ValueError(f"Non-monotonic offsets at index {i}: {start}>{end}")
        sizes.append(end - start)

    result = {}
    for tag_list, start, size in zip(tag_keys, offsets, sizes):
        block = mv[start:start+size]
        tag = ompeval_py.CardRange.get_cards_string(tag_list)
        result[tag] = read_dist_bin(block, byteorder=byteorder)

    return result