import itertools
from collections import Counter
import tqdm
from functools import partial
import sys
import os


# Add the project build's python_lib (repo root build) to the path
build_path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build", "python_lib")
sys.path.append(build_path)
print(build_path)

import ompeval_cpp
import json


save_dir = "./poker_data/"

val_to_ordinal_str = json.load(open(os.path.join(save_dir, "value_to_ordinal.json")))
val_to_ordinal = {int(k): v for k, v in val_to_ordinal_str.items()}

he = ompeval_cpp.HandEvaluator()

def evaluate_7_ord(start2, board5):
    h = ompeval_cpp.Hand.empty()
    for ci in start2:
        h += ompeval_cpp.Hand(ci)
    for ci in board5:
        h += ompeval_cpp.Hand(ci)
    return val_to_ordinal[he.evaluate(h)]

def process_starting_hand(start_hand, deck, max_boards_per_start):
    """Process a single starting hand and return its rank distribution"""
    remaining = [c for c in deck if c not in start_hand]
    rank_counter = Counter()
    boards_iter = itertools.combinations(remaining, 5)
    if max_boards_per_start is not None:
        boards_iter = itertools.islice(boards_iter, max_boards_per_start)
    
    for board in boards_iter:
        val = evaluate_7_ord(start_hand, board)
        rank_counter[val] += 1
    
    return start_hand, rank_counter

deck = list(range(52))
start_hand_rank_freq = {}

# Limits (tune or set to None)
max_starting_hands = 5   
max_boards_per_start = None 

# Get all starting hands
starting_hands_iter = itertools.combinations(deck, 2)
if max_starting_hands is not None:
    starting_hands_iter = itertools.islice(starting_hands_iter, max_starting_hands)
starting_hands = list(starting_hands_iter)

print(f"Processing {len(starting_hands)} starting hands")


process_hand_partial = partial(
    process_starting_hand, 
    deck=deck, 
    max_boards_per_start=max_boards_per_start
)

results = []
for start_hand in tqdm.tqdm(
    starting_hands,
    total=len(starting_hands),
    desc="Processing starting hands"
):
    result = process_hand_partial(start_hand)
    results.append(result)
    
start_hand_rank_freq = dict(results)

print("Computed starting hands:", len(start_hand_rank_freq))
first_hand, dist = next(iter(start_hand_rank_freq.items()))
print("Example starting hand:", first_hand, "distinct final ranks:", len(dist))
 
 
output_fname = "start_hand_rank_freq"
if max_starting_hands is not None:
    output_fname += f"_first_{max_starting_hands}"

with open(os.path.join(save_dir, output_fname + ".json"), 'w') as f:
    serializable_freq = {}
    for start_hand, counter in start_hand_rank_freq.items():
        # Convert tuple key to string representation
        hand_key = ompeval_cpp.CardRange.get_cards_string(start_hand)
        # Convert Counter to regular dict with string keys
        serializable_freq[hand_key] = {str(k): v for k, v in dict(counter).items()}
    
    json.dump(serializable_freq, f, indent=2)
    print(f"Saved start_hand_rank_freq.json with {len(serializable_freq)} starting hands")