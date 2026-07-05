from file_utils import load_bytes, float_from_bytes
import numpy as np


def read_equity_distribution(
    file_path,
    n_board_cards: int,
    byteorder: str = "little"
):
    """
    Read a equity distribution binary blocks written by C++:
    """
    if byteorder not in ("little", "big"):
        raise ValueError("byteorder must be 'little' or 'big'")

    mv = load_bytes(file_path)
    
    hero_hands = []
    boards = []
    equity_dists = []

    while len(mv) > 0:
        hero_hand, board, equity_dist, end_idx = \
            read_equity_distribution_block(
                mv, n_board_cards, byteorder
            )

        mv = mv[end_idx:]

        hero_hands.append(hero_hand)
        boards.append(board)
        equity_dists.append(equity_dist)

        
    return hero_hands, boards, equity_dists


def read_equity_distribution_block(
    mv: memoryview,
    n_board_cards: int,
    byteorder: str = "little"
):
    """
    Single block layout:
        [2-byte hero hand]
        [n-byte board]
        [4-byte equity distribution size]
        [4-byte each equity value as float32]
    """
    start_idx = 0
    end_idx = start_idx + 2
    
    hero_hand_bytes = mv[start_idx:end_idx].tobytes()
    hero_hand = tuple(
        int.from_bytes(hero_hand_bytes[i:i+1], byteorder=byteorder, signed=False)
        for i in range(2)
    )

    start_idx = end_idx
    end_idx += n_board_cards

    board_bytes = mv[start_idx:end_idx].tobytes()
    board = tuple(
        int.from_bytes(board_bytes[i:i+1], byteorder=byteorder, signed=False)
        for i in range(n_board_cards)    
    )

    start_idx = end_idx
    end_idx += 4

    equity_dist_size_bytes = mv[start_idx:end_idx].tobytes()
    equity_dist_size = int.from_bytes(
        equity_dist_size_bytes,
        byteorder=byteorder,
        signed=False
    )

    eq_start_idx = end_idx
    equity_dist = np.zeros(equity_dist_size, dtype=np.float32)
    for value_idx in range(equity_dist_size):
        start_idx = eq_start_idx + value_idx * 4
        end_idx = start_idx + 4
        value_bytes = mv[start_idx:end_idx].tobytes()
        value = float_from_bytes(value_bytes, byteorder)
        equity_dist[value_idx] = value

    return hero_hand, board, equity_dist, end_idx

