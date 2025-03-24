import game_model_py as gm
import random
import time

class MyPlayer(gm.IPlayer):
    def __init__(self, name, verbose=False):
        super().__init__()
        self._name = name
        self._verbose = verbose
        
    def getName(self):
        return self._name
        
    def onHandDealt(self, cards):
        if self._verbose:
            print(f"{self._name} received cards: {cards[0]}, {cards[1]}")
        
    def onBetTurn(self, total_bet, to_call, min_raise, player_stack):
        if self._verbose:
            print(f"{self._name}'s turn to bet")
        
        # Generate a random decision similar to the C++ implementation
        decision = random.randint(0, 99)
        
        if decision < 20:
            # Try to fold even if can call
            self.makeBetAttempt(-1)
        elif decision < 60:
            # Call
            call_amount = to_call - total_bet
            self.makeBetAttempt(call_amount)
        elif decision < 80:
            # Raise by random valid amount
            if player_stack > (min_raise - total_bet):
                min_raise_by_amount = min_raise
                max_raise_by_amount = player_stack
                
                # Generate random raise between min and max
                random_additional = random.randint(0, max_raise_by_amount - min_raise_by_amount)
                raise_amount = min_raise_by_amount + random_additional
                self.makeBetAttempt(raise_amount)
            else:
                # Can't raise, so allin instead
                self.makeBetAttempt(player_stack)
        else:
            # All-in
            self.makeBetAttempt(player_stack)
        
    def onIllegalBetOrder(self, expected_player):
        if self._verbose:
            print(f"Illegal bet order, expected {expected_player}")
        raise RuntimeError(f"Illegal bet order. Expected: {expected_player}, got: {self._name}")
        
    def onIllegalBetValue(self, total_bet, to_call, min_raise, player_stack):
        to_call_amount = min(to_call - total_bet, player_stack)
        
        if self._verbose:
            print(f"Illegal bet value: to_call={to_call}, min_raise={min_raise}, stack={player_stack}")
            print(f"to_call_amount {to_call_amount}")
            
        self.makeBetAttempt(to_call_amount)
        
    def onBetAccepted(self, player_name, bet_type, current_bet, total_bet, new_stack):
        if self._verbose:
            bet_type_str = "UNKNOWN"
            action_info = ""
            
            if bet_type == gm.BetType.FOLD:
                bet_type_str = "FOLD"
            elif bet_type == gm.BetType.CHECK:
                bet_type_str = "CHECK"
            elif bet_type == gm.BetType.CALL:
                bet_type_str = "CALL"
                action_info = f" {current_bet}"
            elif bet_type == gm.BetType.BET:
                bet_type_str = "BET"
                action_info = f" {total_bet}"
            elif bet_type == gm.BetType.RAISE:
                bet_type_str = "RAISE"
                action_info = f" to {total_bet}"
            elif bet_type == gm.BetType.SMALL_BLIND:
                bet_type_str = "SMALL_BLIND"
                action_info = f" {current_bet}"
            elif bet_type == gm.BetType.BIG_BLIND:
                bet_type_str = "BIG_BLIND"
                action_info = f" {current_bet}"
            elif bet_type == gm.BetType.ALLIN_CALL:
                bet_type_str = "ALL-IN CALL"
                action_info = f" {current_bet}"
            elif bet_type == gm.BetType.ALLIN_BET:
                bet_type_str = "ALL-IN BET"
                action_info = f" {total_bet}"
            elif bet_type == gm.BetType.ALLIN_RAISE:
                bet_type_str = "ALL-IN RAISE"
                action_info = f" to {total_bet}"
            
            print(f"Bet accepted: {player_name} {bet_type_str}{action_info}", end="")
            if bet_type != gm.BetType.FOLD:
                print(f", new stack: {new_stack}")
            else:
                print()

    def onShowdown(self, community_cards, player_names, player_hands):
        if self._verbose:
            print("onShowdown")


class MyObserver(gm.IObserver):
    def __init__(self):
        super().__init__()
        
    def onGameStart(self, player_names, player_stacks):
        print("Game started with players: ", end="")
        for i in range(len(player_names)):
            print(f"{player_names[i]} ({player_stacks[i]} chips)", end="")
            if i < len(player_names) - 1:
                print(", ", end="")
        print()
        
    def onGameEnd(self, player_names, player_stacks):
        print("Game ended with final stacks: ", end="")
        for i in range(len(player_names)):
            print(f"{player_names[i]} ({player_stacks[i]} chips)", end="")
            if i < len(player_names) - 1:
                print(", ", end="")
        print()
        
    def onHandStart(self, player_names, player_stacks):
        print("Hand started with players: ", end="")
        for i in range(len(player_names)):
            print(f"{player_names[i]}", end="")
            if i == len(player_names) - 1:
                print(" (dealer)", end="")
            print(f" ({player_stacks[i]} chips)", end="")
            if i < len(player_names) - 1:
                print(", ", end="")
        print()
        
    def onHandEnd(self, names, stacks, winning_pots):
        print("Hand ended with stacks: ", end="")
        for i in range(len(names)):
            print(f"{names[i]} ({stacks[i]} chips)", end="")
            if i < len(names) - 1:
                print(", ", end="")
        print()
        
        print("Winning pots:")
        for pot in winning_pots:
            print(f"  Pot of {pot.amount} chips won by: ", end="")
            for i in range(len(pot.players)):
                print(f"{pot.players[i]}", end="")
                if i < len(pot.players) - 1:
                    print(", ", end="")
            print()
            
    def onPreflopStart(self):
        print("Preflop round started")
        
    def onPreflopEnd(self):
        print("Preflop round ended")
        
    def onFlopStart(self, card1, card2, card3):
        # Assuming Card.cardIndexToString is not available directly in Python
        print(f"Flop: {card1}, {card2}, {card3}")
        
    def onFlopEnd(self):
        print("Flop round ended")
        
    def onTurnStart(self, card):
        print(f"Turn: {card}")
        
    def onTurnEnd(self):
        print("Turn round ended")
        
    def onRiverStart(self, card):
        print(f"River: {card}")
        
    def onRiverEnd(self):
        print("River round ended")
        
    def onShowdown(self, community_cards, player_names, player_hands):
        print("Showdown!")
        print(f"Community cards: {', '.join(str(card) for card in community_cards)}")
        print("Player hands:")
        for i in range(len(player_names)):
            print(f"  {player_names[i]}: ", end="")
            if player_hands[i][0] != -1:
                print(f"{player_hands[i][0]} {player_hands[i][1]}")
            else:
                print("(folded)")
                
    def onPlayerHandDealt(self, player_name, cards):
        print(f"Player {player_name} was dealt: {cards[0]} {cards[1]}")
        
    def onPlayerBetTurn(self, player_name, total_bet, to_call, min_raise, player_stack):
        print(f"It's {player_name}'s turn to bet")
        
    def onPlayerBetAccepted(self, player_name, bet_type, current_bet, total_bet, new_stack):
        bet_type_str = "UNKNOWN"
        action_info = ""
        
        if bet_type == gm.BetType.FOLD:
            bet_type_str = "FOLD"
        elif bet_type == gm.BetType.CHECK:
            bet_type_str = "CHECK"
        elif bet_type == gm.BetType.SMALL_BLIND:
            bet_type_str = "SMALL_BLIND"
            action_info = f" {current_bet}"
        elif bet_type == gm.BetType.BIG_BLIND:
            bet_type_str = "BIG_BLIND"
            action_info = f" {current_bet}"
        elif bet_type == gm.BetType.BET:
            bet_type_str = "BET"
            action_info = f" {total_bet}"
        elif bet_type == gm.BetType.ALLIN_BET:
            bet_type_str = "ALL-IN BET"
            action_info = f" {total_bet}"
        elif bet_type == gm.BetType.CALL:
            bet_type_str = "CALL"
            action_info = f" with {current_bet} to {total_bet}"
        elif bet_type == gm.BetType.ALLIN_CALL:
            bet_type_str = "ALL-IN CALL"
            action_info = f" with {current_bet} to {total_bet}"
        elif bet_type == gm.BetType.RAISE:
            bet_type_str = "RAISE"
            action_info = f" with {current_bet} to {total_bet}"
        elif bet_type == gm.BetType.ALLIN_RAISE:
            bet_type_str = "ALL-IN RAISE"
            action_info = f" with {current_bet} to {total_bet}"
            
        print(f"Bet accepted: {player_name} {bet_type_str}{action_info}", end="")
        if bet_type != gm.BetType.FOLD:
            print(f", new stack: {new_stack}")
        else:
            print()


def main():
    # Set random seeds for reproducibility, similar to C++ version
    seed_rand = int(time.time())
    seed_deck = int(time.time() * 2 + 123)
    
    # For testing, use fixed seeds matching the C++ example
    seed_rand = 1742775151
    seed_deck = 3485550425
    
    print(f"Using seed_rand {seed_rand}")
    print(f"Using seed_deck {seed_deck}")
    
    # Set the random seed
    random.seed(seed_rand)
    
    # Create players
    player1 = MyPlayer("Player1", verbose=False)
    player2 = MyPlayer("Player2", verbose=False)
    player3 = MyPlayer("Player3", verbose=False)
    players = [player1, player2, player3]
    
    # Create an observer
    observer = MyObserver()
    observers = [observer]
    
    # Create initial stacks
    stacks = [1000, 1000, 1000]
    
    # Create the game with small blind 5, big blind 10
    game = gm.SimplePokerGame(stacks, players, 5, 10, observers)
    
    # Get signal for controlling the game
    launch_signal = game.getLaunchGameSignal()
    
    # Launch the game
    print("Starting the game...")
    launch_signal()
    
    stop_signal = game.getStopGameSignal()
    next_hand_signal = game.getNextHandSignal()
    
    # Play a few hands
    for i in range(300):
        print(f"\nAdvancing to hand {i+1}")
        next_hand_signal()
        
        if game.gameFinished():
            print("Game finished")
            break
        time.sleep(0.1)
    
    # Stop the game
    time.sleep(1)
    print("\nStopping the game...")
    stop_signal()


if __name__ == "__main__":
    main()