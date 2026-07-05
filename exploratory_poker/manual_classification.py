# poker_groupings.py

from typing import Tuple, Dict, List
import enum

RANKS = ['2','3','4','5','6','7','8','9','T','J','Q','K','A']  # index 0..12
RANK_TO_IDX = {r:i for i, r in enumerate(RANKS)}


def id_to_rank_suit(cid: int) -> Tuple[int, int]:
    if not (0 <= cid <= 51):
        raise ValueError(f"Card id {cid} out of range 0..51")
    rank = cid // 4        # 0..12 (2..A)
    suit = cid % 4         # 0..3 (suit order arbitrary/irrelevant for grouping)
    return rank, suit


def normalize(id1: int, id2: int) -> Tuple[str, Tuple[int, int], bool]:
    """
    Return (hand_code, (hi_rank_idx, lo_rank_idx), suited_bool).
    hand_code examples: 'AKs', 'AQo', '77'
    """
    r1, s1 = id_to_rank_suit(id1)
    r2, s2 = id_to_rank_suit(id2)
    if id1 == id2:
        raise ValueError("Duplicate card ids (same card) are not allowed.")

    suited = (s1 == s2)
    hi, lo = (r1, r2) if r1 > r2 else (r2, r1)
    code = f"{RANKS[hi]}{RANKS[lo]}"
    if r1 != r2:
        code += "s" if suited else "o"
    return code, (hi, lo), suited


# ---------- Strength grouping ----------

class StrengthTier(enum.IntEnum):
    FOLD_MOSTLY = 0
    MARGINAL_SITUATIONAL = 1
    PLAYABLE_SPECULATIVE = 2
    STRONG = 3
    PREMIUM = 4
    
    def __str__(self) -> str:
        return {
            self.FOLD_MOSTLY: 'Fold mostly',
            self.MARGINAL_SITUATIONAL: 'Marginal/Situational',
            self.PLAYABLE_SPECULATIVE: 'Playable/Speculative',
            self.STRONG: 'Strong',
            self.PREMIUM: 'Premium'
        }[self]

def group_strength(id1: int, id2: int) -> StrengthTier:
    """
    Return a high-level strength tier:
      StrengthTier.PREMIUM (4)
      StrengthTier.STRONG (3)
      StrengthTier.PLAYABLE_SPECULATIVE (2)
      StrengthTier.MARGINAL_SITUATIONAL (1)
      StrengthTier.FOLD_MOSTLY (0)
    """
    code, (hi, lo), suited = normalize(id1, id2)

    # Exact-code set helpers
    def pairs(*ranks: str) -> List[str]:
        return [r+r for r in ranks]

    # Build code sets
    premium = set(pairs('A','K','Q')) | {'AKs'}
    strong  = set(pairs('J','T')) | {'AQs','AJs','KQs','AKo','AQo'}
    playable = set(pairs('9','8','7'))

    # Add suited aces A2s–ATs (AJs/AQs are already in STRONG)
    for low in ['T','9','8','7','6','5','4','3','2']:
        playable.add(f"A{low}s")

    # Suited broadways & strong suited connectors
    playable |= {'KJs','KTs','QJs','QTs','JTs'}
    # Suited connectors 54s–T9s
    low_idx_4 = RANK_TO_IDX['4']  # index of '4'
    for low_i in range(low_idx_4, RANK_TO_IDX['T']+1):  # '4'..'T'
        hi_i = low_i + 1
        if hi_i < len(RANKS):
            playable.add(f"{RANKS[hi_i]}{RANKS[low_i]}s")

    # Common suited gappers (1- and 2-gappers) down to 64s
    playable |= {'QTs','J9s','T8s','97s','86s','75s','64s','J8s','T7s','96s','85s','74s','63s'}

    marginal = set(pairs('6','5','4','3','2')) | {
        'ATo','A9o','A8o','A7o','A6o','A5o','A4o','A3o','A2o',
        'KJo','KTo','QJo','T9o','KQo'
    }

    # Decide tier
    if code in premium:
        return StrengthTier.PREMIUM
    if code in strong:
        return StrengthTier.STRONG
    if code in playable:
        return StrengthTier.PLAYABLE_SPECULATIVE
    if code in marginal:
        return StrengthTier.MARGINAL_SITUATIONAL
    return StrengthTier.FOLD_MOSTLY

# ---------- Structural grouping ----------

class Tags(enum.IntEnum):
    SUITED = 0
    OFFSUIT = 1
    ACE_BLOCKER = 2
    WHEEL_POTENTIAL = 3
    SUITED_ACE = 4
    SUITED_KX = 5
    SUITED_QX = 6
    SUITED_JX = 7
    POCKET_PAIR = 8
    BROADWAY = 9
    CONNECTOR = 10
    ONE_GAPPER = 11
    TWO_GAPPER = 12
    DISCONNECTED = 13
    
    def __str__(self) -> str:
        return {
            self.SUITED: 'Suited',
            self.OFFSUIT: 'Offsuit',
            self.ACE_BLOCKER: 'Ace blocker',
            self.WHEEL_POTENTIAL: 'Wheel potential',
            self.SUITED_ACE: 'Suited Ace',
            self.SUITED_KX: 'Suited Kx',
            self.SUITED_QX: 'Suited Qx',
            self.SUITED_JX: 'Suited Jx',
            self.POCKET_PAIR: 'Pocket Pair',
            self.BROADWAY: 'Broadway',
            self.CONNECTOR: 'Connector',
            self.ONE_GAPPER: 'One-Gapper',
            self.TWO_GAPPER: 'Two-Gapper',
            self.DISCONNECTED: 'Disconnected'
        }[self]


def group_structure(id1: int, id2: int) -> Dict[str, object]:
    """
    Return a descriptive structural grouping:
    {
      'hand': 'AKs',
      'primary': ['Broadway', 'Suited'],
      'tags': ['Suited', 'Broadway', 'Ace blocker']
    }
    """
    code, (hi, lo), suited = normalize(id1, id2)
    tags: List[Tags] = []
    primary: List[Tags] = []

    is_pair = (hi == lo)
    is_broadway = (hi >= RANK_TO_IDX['T'] and lo >= RANK_TO_IDX['T'])  # both T or higher
    gap = -1 if is_pair else (hi - lo - 1)

    if not is_pair:
        tags.append(Tags.SUITED if suited else Tags.OFFSUIT)

    if 'A' in code:
        tags.append(Tags.ACE_BLOCKER)
        if suited and (RANKS[lo] in ['2','3','4','5']):
            tags.append(Tags.WHEEL_POTENTIAL)
        if suited and not is_pair and RANKS[lo] != 'A':
            tags.append(Tags.SUITED_ACE)

    if suited and not is_pair and RANKS[hi] in ['K','Q','J'] and RANKS[lo] not in ['A','K','Q','J']:
        if RANKS[hi] == 'K':
            tags.append(Tags.SUITED_KX)
        elif RANKS[hi] == 'Q':
            tags.append(Tags.SUITED_QX)
        elif RANKS[hi] == 'J':
            tags.append(Tags.SUITED_JX)
        
    if is_broadway:
        tags.append(Tags.BROADWAY)

    # Primary category
    if is_pair:
        primary.append(Tags.POCKET_PAIR)
    elif is_broadway:
        primary.append(Tags.BROADWAY)
    else:
        if gap == 0:
            primary.append(Tags.CONNECTOR)
        elif gap == 1:
            primary.append(Tags.ONE_GAPPER)
        elif gap == 2:
            primary.append(Tags.TWO_GAPPER)
        else:
            primary.append(Tags.DISCONNECTED)
    if suited:
        primary.append(Tags.SUITED)
    else: 
        primary.append(Tags.OFFSUIT)

    return {
        'hand': code,
        'primary': [str(p) for p in primary],
        'tags': [str(tag) for tag in tags]
    }

# ---------- CLI helper (optional) ----------

if __name__ == "__main__":
    import sys
    if len(sys.argv) != 3:
        print("Usage: python poker_groupings.py <card_id_1> <card_id_2>")
        sys.exit(1)
    c1, c2 = int(sys.argv[1]), int(sys.argv[2])
    try:
        print("Hand strength:", group_strength(c1, c2))
        print("Structure:", group_structure(c1, c2))
    except ValueError as e:
        print("Error:", e)
