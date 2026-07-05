import numpy as np
from file_utils import load_bytes
import tqdm


def read_river_cards(byte_buffer, byteorder: str = "little", use_tqdm: bool = False):
    if byteorder not in ("little", "big"):
        raise ValueError("byteorder must be 'little' or 'big'")

    mv = load_bytes(byte_buffer)
    hero_hands = []
    boards = []
    
    n_combinations = len(mv) // 7
    print(f"Reading {n_combinations} combinations")

    progress_bar = tqdm.tqdm(total=n_combinations, desc="Reading river cards", disable=not use_tqdm)

    while len(mv) > 0:
        hero_hand_bytes = mv[:2]
        board_bytes = mv[2:7]
        mv = mv[7:]

        hero_hands.append(tuple(
            int.from_bytes(hero_hand_bytes[i:i+1], byteorder=byteorder, signed=False)
            for i in range(2)
        ))
        boards.append(tuple(
            int.from_bytes(board_bytes[i:i+1], byteorder=byteorder, signed=False)
            for i in range(5)
        ))
        
        progress_bar.update(1)
        
    return hero_hands, boards