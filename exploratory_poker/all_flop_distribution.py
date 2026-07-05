# Cell: For each 2-card starting hand, build a dictionary mapping final 7-card rank values to frequencies.
# FULL computation is enormous: 1326 * C(50,5)= ~2.8B evaluations (impractical here).
# This cell offers:
#   - Optional limits (max_starting_hands, max_boards) for experimentation.
#   - Data structures:
#       start_hand_rank_freq[(h1,h2)] = Counter({rank_value: count})
# To run full enumeration remove the limits (NOT recommended in Python).
import itertools
from collections import Counter
import tqdm
from functools import partial
import multiprocessing as mp
import sys
import os
import numpy as np

# Add the project build's python_lib (repo root build) to the path
build_path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build", "python_lib")
sys.path.append(build_path)
print(build_path)

import ompeval_cpp
import json
from utils import hand_id_unordered
from utils import flop_id_cnk, Coo3Builder, CNK_F_DIM


save_dir = "./poker_data/"

val_to_ordinal_str = json.load(open(os.path.join(save_dir, "value_to_ordinal.json")))
val_to_ordinal = {int(k): v for k, v in val_to_ordinal_str.items()}

# Dense mapping for faster value -> ordinal lookup
val_to_ordinal_max = max(val_to_ordinal.keys())
val_to_ordinal_arr = np.full(val_to_ordinal_max + 1, -1, dtype=np.int32)
for _v, _o in val_to_ordinal.items():
    val_to_ordinal_arr[_v] = _o

he = ompeval_cpp.HandEvaluator()

def evaluate_7_ord(start2, board5):
    # Bind locals to reduce global lookups in the hot path
    Hand = ompeval_cpp.Hand
    he_eval = he.evaluate
    v2o = val_to_ordinal_arr

    h = Hand.empty()
    for ci in start2:
        h += Hand(ci)
    for ci in board5:
        h += Hand(ci)
    return int(v2o[he_eval(h)])

def process_starting_hand(start, deck, max_boards_per_start, fixed_flop):
    """Process a single starting hand on a fixed flop and return its rank distribution."""
    # Exclude the fixed flop and the starting hand from remaining deck
    remaining = [c for c in deck if c not in start and c not in fixed_flop]
    rank_counter = Counter()
    # Enumerate only turn+river combos (2 cards), since flop is fixed
    tr_iter = itertools.combinations(remaining, 2)
    if max_boards_per_start is not None:
        tr_iter = itertools.islice(tr_iter, max_boards_per_start)

    for tr in tr_iter:
        board5 = fixed_flop + tr  # 3-card flop + 2-card turn/river
        val = evaluate_7_ord(start, board5)
        rank_counter[val] += 1

    return start, rank_counter

deck = list(range(52))
start_hand_rank_freq = {}

# Limits (tune or set to None)
max_flops = None       # None for all C(52,3)=22100 flops; set small for testing
max_starting_hands = None
max_boards_per_start = None

# Prepare builder for 3D sparse tensor with compact flop id axis (C(52,3)=22100)
n_cols = len(val_to_ordinal)  # expected 7462
F_DIM = CNK_F_DIM             # 22100
coo3 = Coo3Builder(n_flop_dim=F_DIM, n_cols=n_cols, n_hands=1326, dtype=np.int32, f_dtype=np.uint16)

# Helper to convert one flop's dict to COO rows
def _append_flop_to_coo(flop, start_hand_rank_freq):
    fid = flop_id_cnk(*flop)
    for (a, b), counter in start_hand_rank_freq.items():
        hid = hand_id_unordered(a, b)
        if not counter:
            continue
        cols = np.fromiter((int(k) for k in counter.keys()), dtype=np.int64)
        vals = np.fromiter((int(v) for v in counter.values()), dtype=np.int64)
        if cols.size > 1:
            order = np.argsort(cols)
            cols = cols[order]
            vals = vals[order]
        coo3.add_row(fid, hid, cols, vals)

# Iterate over flops (unordered triplets)
flops_iter = itertools.combinations(range(52), 3)

# Determine progress bar total and optionally cap the iterator
if max_flops is None:
    total_flops = CNK_F_DIM  # 52 choose 3 = 22100
else:
    total_flops = min(int(max_flops), CNK_F_DIM)
    flops_iter = itertools.islice(flops_iter, total_flops)

for fixed_flop in tqdm.tqdm(flops_iter, total=total_flops, desc="Flops"):
    # Build starting hands for this flop
    deck = list(range(52))
    deck_minus_flop = [c for c in deck if c not in fixed_flop]
    starting_hands_iter = itertools.combinations(deck_minus_flop, 2)
    if max_starting_hands is not None:
        starting_hands_iter = itertools.islice(starting_hands_iter, max_starting_hands)
    starting_hands = list(starting_hands_iter)

    # Parallel evaluation per starting hand for this flop
    process_hand_partial = partial(
        process_starting_hand,
        deck=deck,
        max_boards_per_start=max_boards_per_start,
        fixed_flop=fixed_flop,
    )

    n_processes = mp.cpu_count() or 8
    chunksize = max(1, len(starting_hands) // (n_processes * 8)) or 1
    with mp.Pool(processes=n_processes) as pool:
        results = pool.imap_unordered(process_hand_partial, starting_hands, chunksize=chunksize)
        # Collect into dict[(a,b)] = Counter
        start_hand_rank_freq = dict(results)

    # Append this flop’s rows to the 3D COO builder
    _append_flop_to_coo(fixed_flop, start_hand_rank_freq)

# Ensure output dir exists
os.makedirs(save_dir, exist_ok=True)

# Save the 3D sparse tensor
all_npz = os.path.join(save_dir, "all_flops_rank_freq_coo3_cnk.npz")
coo3.save_npz(all_npz, compressed=True)
print(f"Saved 3D sparse COO to {all_npz}")

