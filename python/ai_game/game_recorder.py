from abc import ABC, abstractmethod
import game_model_py as gm


class GameRecorder:
    # This class is an internal helper that records game events for a single player

    def __init__(self, player_name):
        self.player_name = player_name
        self.hand_event_blocks = [[]]
    
    def record_event(self, event):
        self.hand_event_blocks[-1].append(event)

    def hand_events_block_ended(self):
        self.hand_event_blocks.append([])    

    def _card_to_string(self, card_index):
        if card_index == -1:
            return "Unknown"
        return gm.Card.cardIndexToString(card_index)

    def _hand_to_string(self, hand):
        if hand[0] == -1:
            return "[not dealt]"
        return f"[{self._card_to_string(hand[0])}, {self._card_to_string(hand[1])}]"
    
    def onGameStart(self, player_names, player_stacks, small_blind, big_blind):
        player_info = []
        for i in range(len(player_names)):
            player_info.append(f"{player_names[i]}:{player_stacks[i]}")
        
        players_str = ", ".join(player_info)
        event = f"Game Start: players=[{players_str}]"
        event += f", small blind: {small_blind}, big blind: {big_blind}"
        self.record_event(event)

    def onGameEnd(self, player_names, player_stacks):
        player_info = []
        for i in range(len(player_names)):
            player_info.append(f"{player_names[i]}:{player_stacks[i]}")
        
        players_str = ", ".join(player_info)
        event = f"Game End: players=[{players_str}]"
        self.record_event(event)
        
    def onHandStart(self, player_names, player_stacks):
        self.hand_event_blocks = [[]]  # Reset records for new hand

        player_info = []
        for i in range(len(player_names)):
            player_info.append(f"{player_names[i]}:{player_stacks[i]}")
        
        players_str = ", ".join(player_info)
        event = f"Hand Start: players=[{players_str}]"
        self.hand_event_blocks[-1].append(event)

    def onPreflopStart(self):
        event = "Preflop Start"
        self.record_event(event)
    
    def onPreflopEnd(self, pots):
        pots_str = self._format_pots(pots)
        event = f"Preflop End: pots=[{pots_str}]"
        self.record_event(event)

    def onFlopStart(self, card1, card2, card3):
        cards_str = f"{self._card_to_string(card1)}, {self._card_to_string(card2)}, {self._card_to_string(card3)}"
        event = f"Flop Start: [{cards_str}]"
        self.record_event(event)
    
    def onFlopEnd(self, pots):
        pots_str = self._format_pots(pots)
        event = f"Flop End: pots=[{pots_str}]"
        self.record_event(event)

    def onTurnStart(self, card):
        event = f"Turn Start: {self._card_to_string(card)}"
        self.record_event(event)
    
    def onTurnEnd(self, pots):
        pots_str = self._format_pots(pots)
        event = f"Turn End: pots=[{pots_str}]"
        self.record_event(event)

    def onRiverStart(self, card):
        event = f"River Start: {self._card_to_string(card)}"
        self.record_event(event)
    
    def onRiverEnd(self, pots):
        pots_str = self._format_pots(pots)
        event = f"River End: pots=[{pots_str}]"
        self.record_event(event)

    def onHandDealt(self, cards):
        event = f"{self.player_name} hand dealt: {self._hand_to_string(cards)}"
        self.record_event(event)

    def onBetTurn(self, total_stage_bet, to_call, min_raise, player_stack):
        event = f"{self.player_name}'s turn: " + \
            f"Stack: {player_stack}, " + \
            f"To call, need to bet {to_call} more, " + \
            f"Minimum raise is by {min_raise} (to {min_raise + total_stage_bet}), " + \
            f"{self.player_name} total bet on this betting round is {total_stage_bet}"
        self.record_event(event)

    def onBetAccepted(self, player_name, bet_type, current_bet, total_stage_bet, new_stack):
        # Convert bet_type enum to a readable string
        bet_type_str = bet_type.name
        
        event = f"{player_name} {bet_type_str}: "
        if current_bet > 0:
            event += f"Bet {current_bet}, "
            event += f"Total bet: {total_stage_bet}, New stack: {new_stack}"
        self.record_event(event)
    
    def onShowdown(self, community_cards, player_names, player_hands):
        # Format community cards
        community = ", ".join(self._card_to_string(card) for card in community_cards)
        
        # Format player data
        players = []
        for i in range(len(player_names)):
            players.append(f"{player_names[i]}:{self._hand_to_string(player_hands[i])}")
        
        players_str = ", ".join(players)
        
        event = f"Showdown: community=[{community}], players=[{players_str}]"
        self.record_event(event)
    
    def onHandEnd(self, player_names, player_stacks, winning_pots):
        # Format player stacks
        players = []
        for i in range(len(player_names)):
            players.append(f"{player_names[i]}:{player_stacks[i]}")
        
        # Format winning pots
        pots = []
        for pot in winning_pots:
            winners = ", ".join(pot.players)
            pots.append(f"Pot({pot.amount}):[{winners}]")
        
        players_str = ", ".join(players)
        pots_str = ", ".join(pots)
        
        event = f"Hand End: players=[{players_str}], pots=[{pots_str}]"
        self.record_event(event)
    
    def _format_pots(self, pots):
        """Helper method to format pots consistently"""
        formatted_pots = []
        for pot in pots:
            # Format player indices
            players_str = ", ".join(str(idx) for idx in pot.players)
            formatted_pots.append(f"Pot({pot.amount}):[{players_str}]")
        
        return ", ".join(formatted_pots)
