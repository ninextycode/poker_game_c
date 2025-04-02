import game_model_py as gm
from ai_game.game_recorder import GameRecorder
from ai_game.openai_poker_chat import make_completion_request, get_assistant_message, system_prompt


class ManualPlayer(gm.IPlayer):
    def __init__(self, name):
        super().__init__()
        self.name = name
        self.recorder = GameRecorder(self.name)
        self.reset()


    def reset(self):
        self.recorder = GameRecorder(self.name)
        self.hand = []
        self.community_cards = []


    def getName(self):
        return self.name
        

    def onHandDealt(self, cards):
        self.hand = [gm.Card(cards[0]), gm.Card(cards[1])]
        self.recorder.onHandDealt(cards)


    def onBetTurn(self, total_stage_bet, to_call, min_raise, player_stack):
        self.recorder.onBetTurn(total_stage_bet, to_call, min_raise, player_stack)
        print(self.recorder.hand_event_blocks[-1][-1])  # print the last event - call for the player to bet
        # self.makeBetAttempt(-1)
        # self.makeBetAttempt should be called manually by the player object owner

    
    def onIllegalBetOrder(self, expected_player):
        self.recorder.record_event(f"Illegal bet order, expected {expected_player}")
        raise RuntimeError(f"Illegal bet order. Expected: {expected_player}, got: {self.getName()}")
    

    def onIllegalBetValue(self, attempted_bet, total_stage_bet, to_call, min_raise, player_stack):
        # Print warning
        print(f"Warning: Illegal bet value {attempted_bet} from stack of {player_stack}. Correcting bet.")
        # No automatic correction here, wait for the player owner to correct the bet


    def onBetAccepted(self, player_name, bet_type, current_bet, total_stage_bet, new_stack):
        self.recorder.onBetAccepted(player_name, bet_type, current_bet, total_stage_bet, new_stack)


    def onGameStart(self, player_names, player_stacks, small_blind, big_blind):
        self.recorder.onGameStart(player_names, player_stacks, small_blind, big_blind)


    def onGameEnd(self, player_names, player_stacks):
        self.recorder.onGameEnd(player_names, player_stacks)


    def onHandStart(self, player_names, player_stacks):
        self.reset()
        self.recorder.onHandStart(player_names, player_stacks)


    def onHandEnd(self, player_names, player_stacks, winning_pots):
        self.recorder.onHandEnd(player_names, player_stacks, winning_pots)


    def onPreflopStart(self):
        self.recorder.onPreflopStart()


    def onPreflopEnd(self, pots):
        self.recorder.onPreflopEnd(pots)


    def onFlopStart(self, card1, card2, card3):
        self.community_cards = [gm.Card(card1), gm.Card(card2), gm.Card(card3)]
        self.recorder.onFlopStart(card1, card2, card3)


    def onFlopEnd(self, pots):
        self.recorder.onFlopEnd(pots)


    def onTurnStart(self, card):
        self.community_cards.append(gm.Card(card))
        self.recorder.onTurnStart(card)


    def onTurnEnd(self, pots):
        self.recorder.onTurnEnd(pots)


    def onRiverStart(self, card):
        self.community_cards.append(gm.Card(card))
        self.recorder.onRiverStart(card)


    def onRiverEnd(self, pots):
        self.recorder.onRiverEnd(pots)


    def onShowdown(self, community_cards, player_names, player_hands):
        self.recorder.onShowdown(community_cards, player_names, player_hands)


