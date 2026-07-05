import itertools
from collections import Counter
import tqdm
from functools import partial
import sys
import os
import numpy as np

build_path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build", "python_lib")
sys.path.append(build_path)
print(build_path)

import ompeval_cpp
import json


save_dir = "./poker_data/"

val_to_ordinal_str = json.load(open(os.path.join(save_dir, "value_to_ordinal.json")))
val_to_ordinal = {int(k): v for k, v in val_to_ordinal_str.items()}

val_to_ordinal_max = max(val_to_ordinal.keys())
val_to_ordinal_arr = np.full(val_to_ordinal_max + 1, -1, dtype=np.int32)
for _v, _o in val_to_ordinal.items():
    val_to_ordinal_arr[_v] = _o

he = ompeval_cpp.HandEvaluator()

fixed_flop_str = "5hTcAc"
fixed_flop = ompeval_cpp.CardRange.get_card_id_list(fixed_flop_str)
print(f"Fixed flop: {fixed_flop}")

def evaluate_7_ord(start2, board5):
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
    remaining = [c for c in deck if c not in start and c not in fixed_flop]
    rank_counter = Counter()
    tr_iter = itertools.combinations(remaining, 2)
    if max_boards_per_start is not None:
        tr_iter = itertools.islice(tr_iter, max_boards_per_start)

    for tr in tr_iter:
        board5 = fixed_flop + list(tr)
        val = evaluate_7_ord(start, board5)
        rank_counter[val] += 1

    return start, rank_counter

deck = list(range(52))
start_hand_rank_freq = {}

max_starting_hands = None
max_boards_per_start = None

deck_minus_flop = [c for c in deck if c not in fixed_flop]
starting_hands_iter = itertools.combinations(deck_minus_flop, 2)
if max_starting_hands is not None:
    starting_hands_iter = itertools.islice(starting_hands_iter, max_starting_hands)
starting_hands = list(starting_hands_iter)

print(f"Processing {len(starting_hands)} starting hands")

process_hand_partial = partial(
    process_starting_hand,
    deck=deck,
    max_boards_per_start=max_boards_per_start,
    fixed_flop=fixed_flop,
)

results = []
for start_hand in tqdm.tqdm(
    starting_hands,
    total=len(starting_hands),
    desc="Processing starting hands",
):
    results.append(process_hand_partial(start_hand))

start_hand_rank_freq = dict(results)

print("Computed starting hands:", len(start_hand_rank_freq))
first_hand, dist = next(iter(start_hand_rank_freq.items()))
print("Example starting hand:", first_hand, "distinct final ranks:", len(dist))

os.makedirs(save_dir, exist_ok=True)

out_name = f'start_hand_rank_freq_flop_{fixed_flop_str}.json'
with open(os.path.join(save_dir, out_name), 'w') as f:
    serializable_freq = {}
    for start_hand, counter in start_hand_rank_freq.items():
        hand_key = ompeval_cpp.CardRange.get_cards_string(start_hand)
        serializable_freq[hand_key] = {str(k): v for k, v in dict(counter).items()}
    json.dump(serializable_freq, f, indent=2)
    print(f"Saved {out_name} with {len(serializable_freq)} starting hands")

