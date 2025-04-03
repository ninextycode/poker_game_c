from pass_player import PassPlayer


class CallPlayer(PassPlayer):
    def __init__(self, name):
        super().__init__(name)
 
    def onBetTurn(self, total_stage_bet, to_call, min_raise, player_stack):
        self.makeBetAttempt(min(to_call, player_stack))
    
    def onIllegalBetValue(self, attempted_bet, total_stage_bet, to_call, min_raise, player_stack):
        print(f"Warning: Illegal bet value {attempted_bet} from stack of {player_stack}.")
        self.makeBetAttempt(min(to_call, player_stack))
        

class AllinPlayer(PassPlayer):
    def __init__(self, name):
        super().__init__(name)
 
    def onBetTurn(self, total_stage_bet, to_call, min_raise, player_stack):
        self.makeBetAttempt(player_stack)
    
    def onIllegalBetValue(self, attempted_bet, total_stage_bet, to_call, min_raise, player_stack):
        raise RuntimeError()