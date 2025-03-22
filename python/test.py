import game_model_py as gm

class MyPlayer(gm.IPlayer):
    def __init__(self, name):
        super().__init__()
        self._name = name
        
    def getName(self):
        return self._name
        
    def onHandDealt(self, cards):
        print(f"{self._name} received cards: {cards[0]}, {cards[1]}")
        
    def onBetTurn(self):
        print(f"{self._name}'s turn to bet")
        # Make decision and place bet
        self.makeBetAttempt(10)  # Call or bet 10
        
    def onIllegalBetOrder(self, expected_player):
        print(f"Illegal bet order, expected {expected_player}")
        
    def onIllegalBetValue(self, to_call, min_raise, player_stack):
        print(f"Illegal bet value, to_call={to_call}, min_raise={min_raise}, stack={player_stack}")
        
    def onBetAccepted(self, player_name, bet_type, amount, new_stack):
        print(f"Bet accepted: {player_name} made {bet_type} of {amount}, new stack: {new_stack}")

# Similarly implement Observer class...

# Create game
players = [MyPlayer("Player1"), MyPlayer("Player2")]
game = gm.SimplePokerGame([1000, 1000], players, 5, 10)

# Control the game
launch_signal = game.getLaunchGameSignal()
launch_signal()  # Start the game