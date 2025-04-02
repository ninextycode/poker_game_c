import game_model_py as gm


class PassPlayer(gm.IPlayer):
    def __init__(self, name):
        super().__init__()
        self.name = name

    def getName(self):
        return self.name
        

    def onHandDealt(self, cards):
        pass

    def onBetTurn(self, total_stage_bet, to_call, min_raise, player_stack):
        raise NotImplementedError()

    def onIllegalBetValue(self, attempted_bet, total_stage_bet, to_call, min_raise, player_stack):
        raise NotImplementedError()

    def onIllegalBetOrder(self, expected_player):
        self.recorder.record_event(f"Illegal bet order, expected {expected_player}")
        raise RuntimeError(f"Illegal bet order. Expected: {expected_player}, got: {self.getName()}")
    
    def onBetAccepted(self, player_name, bet_type, current_bet, total_stage_bet, new_stack):
        pass

    def onGameStart(self, player_names, player_stacks, small_blind, big_blind):
        pass

    def onGameEnd(self, player_names, player_stacks):
        pass

    def onHandStart(self, player_names, player_stacks):
        pass

    def onHandEnd(self, player_names, player_stacks, winning_pots):
        pass

    def onPreflopStart(self):
        pass

    def onPreflopEnd(self, pots):
        pass

    def onFlopStart(self, card1, card2, card3):
        pass

    def onFlopEnd(self, pots):
        pass

    def onTurnStart(self, card):
        pass

    def onTurnEnd(self, pots):
        pass

    def onRiverStart(self, card):
        pass

    def onRiverEnd(self, pots):
        pass

    def onShowdown(self, community_cards, player_names, player_hands):
        pass
