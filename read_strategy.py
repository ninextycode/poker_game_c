import json

def parse_key(key):
    """Parse a strategy key into readable components."""
    parts = key.split('_')
    player = int(parts[0][1])  # Extract player number from 'p0' or 'p1'
    card_num = int(parts[1][1])  # Extract card number from 'c0', 'c1', 'c2'
    history = parts[2][1:]  # Extract history from 'h...'
    
    # Map card numbers to card names
    card_map = {0: 'Jack', 1: 'Queen', 2: 'King'}
    card = card_map[card_num]
    
    # Convert history to readable format (1=bet, 0=check)
    history_readable = history.replace('1', 'B').replace('0', 'C')
    
    return player, card, history_readable

def normalize_strategy(values):
    """Normalize strategy values to percentages."""
    total = sum(values)
    if total == 0:
        return [0.0, 0.0]
    return [round(v / total * 100, 2) for v in values]

def read_and_display_strategy(filepath):
    """Read strategy JSON and display in human-readable format."""
    with open(filepath, 'r') as f:
        strategy = json.load(f)
    
    print("Kuhn Poker Strategy (Normalized to Percentages)")
    print("=" * 60)
    print("Format: Player X with CARD at history HISTORY")
    print("Actions: [Check%, Bet%]")
    print("History: C=Check, B=Bet")
    print("-" * 60)
    
    # Sort by player, then card, then history
    sorted_keys = sorted(strategy.keys(), key=lambda x: (x[1], x[3], x[5:]))
    
    current_player = None
    for key in sorted_keys:
        player, card, history = parse_key(key)
        normalized = normalize_strategy(strategy[key])
        
        if current_player != player:
            if current_player is not None:
                print()
            print(f"PLAYER {player}:")
            current_player = player
        
        print(f"  {card:5} at {history:4} -> Check: {normalized[0]:6.2f}%, Bet: {normalized[1]:6.2f}%")

if __name__ == "__main__":
    filepath = "/home/maxim/Programming/poker_bot/game_model_c/build/bin/kuhnStrategy.json"
    read_and_display_strategy(filepath)
