import numpy as np
from file_utils import load_bytes, float_from_bytes
import tqdm


def read_river_equity_vs_clusters(
    byte_buffer,
    byteorder: str = "little",
    n_clusters: int = 8, 
    use_tqdm: bool = False
):
    if byteorder not in ("little", "big"):
        raise ValueError("byteorder must be 'little' or 'big'")

    mv = load_bytes(byte_buffer)

    block_size = 2 + 5 + 4 * n_clusters
    n_combinations = len(mv) // block_size

    hero_hands = np.zeros((n_combinations, 2), dtype=np.uint8)
    boards = np.zeros((n_combinations, 5), dtype=np.uint8)
    
    print(f"Reading {n_combinations} combinations")

    progress_bar = tqdm.tqdm(total=n_combinations, desc="Reading river cards", disable=not use_tqdm)

    equity_vs_clusters = np.zeros((n_combinations, n_clusters), dtype=np.float32)
    i_combination = 0
    while len(mv) > 0:
        hero_hand_bytes = mv[:2]
        board_bytes = mv[2:7]
        equity_vs_clusters_bytes = mv[7:7+4*n_clusters]
        mv = mv[block_size:]

        hero_hands[i_combination] = [
            int.from_bytes(hero_hand_bytes[i:i+1], byteorder=byteorder, signed=False)
            for i in range(2)
        ]
        boards[i_combination] = [
            int.from_bytes(board_bytes[i:i+1], byteorder=byteorder, signed=False)
            for i in range(5)
        ]
        equity_vs_clusters[i_combination] = [
            float_from_bytes(equity_vs_clusters_bytes[i*4:(i+1)*4], byteorder)
            for i in range(n_clusters)
        ]

        i_combination += 1
        progress_bar.update(1)
        
    return hero_hands, boards, equity_vs_clusters