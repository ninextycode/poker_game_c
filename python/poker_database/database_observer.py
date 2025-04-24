import game_model_py as gm
import sqlalchemy as sa
import logging
from sqlalchemy.orm import Session
import poker_database.schema as schema
from typing import Dict, List, Optional, Set, Tuple
from poker_database import config
from poker_database.utils import get_session
import time


logger = logging.getLogger(__name__)


class DatabaseObserver(gm.IObserver):
    """
    This class is an observer that records game events to a database.
    TODO # Get the ID without committing doesnt seem to work
    """
    def __init__(self, hand_group_name=None):
        """
        Initialize database observer.
        
        Args:
            hand_group_name: Optional string name for grouping hands together
        """
        super().__init__()
        self.hand_group_name = hand_group_name
        self.hand_group = None
        self.current_hand = None
        self.current_stage = None
        # This is a general Player object shared among hands
        self.player_cache = {}  # Cache player records to avoid repeated lookups
        # This is a record for information related to this specific player in this specific hand
        self.hand_player_cache = {}  # Cache HandPlayer records for current hand
        self.action_counter = 0  # To track the sequence of actions within a hand
        self._session = None
        self.bet_start_times = {}  # Add this to track when each player's turn starts
        self.small_blind = 0
        self.big_blind = 0

        
    def get_session(self):
        """Get or create a database session"""
        if self._session is None or not self._session.is_active:
            self._session = get_session()
        return self._session
    
    def _get_or_create_hand_group(self) -> schema.HandGroup:
        """Get or create a hand group by name"""
        if not self.hand_group_name:
            return None
            
        if self.hand_group is not None:
            return self.hand_group
            
        session = self.get_session()
        hand_group = session.query(schema.HandGroup).filter_by(
            name=self.hand_group_name
        ).first()
        
        if hand_group is None:
            hand_group = schema.HandGroup(
                name=self.hand_group_name,
                created_at=sa.func.now()
            )
            session.add(hand_group)
            session.flush()
            
        self.hand_group = hand_group
        return hand_group

    def _get_or_create_player(self, player_name: str) -> schema.Player:
        """Get a player from cache or create new if not exists"""
        if player_name in self.player_cache:
            return self.player_cache[player_name]
        
        session = self.get_session()
        player = session.query(schema.Player).filter_by(name=player_name).first()
        if player is None:
            player = schema.Player(name=player_name)
            session.add(player)
            session.flush()            
        self.player_cache[player_name] = player
        return player
    
    def _get_player_id(self, player_name: str) -> int:
        """Get player ID by name, creating if necessary"""
        return self._get_or_create_player(player_name).player_id

    def _get_hand_player(self, player_name: str) -> schema.HandPlayer:
        """
        Get a hand player from cache.
        """
        if not self.current_hand:
            logger.warning("Attempted to get HandPlayer with no active hand")
            return None
            
        # Create a cache key using player_name (we'll use player_id internally)
        player_id = self._get_player_id(player_name)
        return self.hand_player_cache[player_id]
        
    def _record_action(self, player_name: str, action_type: schema.ActionType, amount: int, decision_time_ms: Optional[int] = None) -> None:
        """Record a player action to the database"""
        if not self.current_hand:
            logger.warning("Attempted to record action with no active hand")
            return
            
        player_id = self._get_player_id(player_name)
        # player = self._get_or_create_player(player_name)
        session = self.get_session()
        
        action = schema.Action(
            hand_id=self.current_hand.hand_id,
            action_no=self.action_counter,
            player_id=player_id,
            stage=self.current_stage,
            action_type=action_type,
            amount=amount,
            decision_time_ms=decision_time_ms  # Include the decision time
        )
        session.add(action)
        self.action_counter += 1
        session.flush()


    def _create_pot_distributions(self, winning_pots: List[gm.SPot]) -> None:
        """Create pot distribution records for hand winners"""

            
        session = self.get_session()
        for pot_index, pot in enumerate(winning_pots):
            for player_name in pot.players:
                player_id = self._get_player_id(player_name)
                distribution = schema.PotDistribution(
                    hand_id=self.current_hand.hand_id,
                    player_id=player_id,
                    pot_amount_won=pot.amount,  # pot splitting is handled in the game model
                    pot_index=pot_index
                )
                session.add(distribution)

    def _update_hand_players_final_stacks(self, player_names: List[str], player_stacks: List[int]) -> None:
        """Update hand players with their final stacks"""
        for name, stack in zip(player_names, player_stacks):
            hand_player = self._get_hand_player(name)
            if hand_player:
                hand_player.final_stack = stack
                hand_player.net_change = stack - hand_player.starting_stack

    def _record_pots(self, pots: List[gm.SPot]) -> None:
        """Record pot data for the current stage"""
        if not self.current_hand:
            logger.warning("Attempted to record pots with no active hand")
            return
        
        session = self.get_session()
        
        for pot_index, pot in enumerate(pots):
            # Create pot record
            pot_record = schema.Pot(
                hand_id=self.current_hand.hand_id,
                stage=self.current_stage, 
                pot_index=pot_index,
                amount=pot.amount
            )
            session.add(pot_record)
            session.flush()  # Flush to get the pot_id
            
            # Add player associations for this pot
            for player_name in pot.players:
                player = self._get_or_create_player(player_name)
                pot_contestant = schema.PotContestant(
                    pot=pot_record,
                    player_id=player.player_id
                )
                session.add(pot_contestant)
        
        session.flush()

    # IObserver interface implementation
    def onGameStart(
            self, player_names: List[str], player_stacks: List[int],
            small_blind: int, big_blind: int
        ) -> None:
        """Record game start - ensure all players exist in database"""
        session = self.get_session()
        for name in player_names:
            self._get_or_create_player(name)
        self.small_blind = small_blind
        self.big_blind = big_blind
        session.commit()
            
    def onGameEnd(self, player_names: List[str], player_stacks: List[int]) -> None:
        """Record game end - commit any pending changes"""
        self.get_session().commit()

    def onHandStart(self, player_names: List[str], player_stacks: List[int]) -> None:
        """Create a new hand record and associated player records"""
        dealer_position = len(player_names) - 1  # Last player is dealer
        self._session = None  # Reset session to ensure new transaction
        session = self.get_session()
        
        # Create new hand
        self.current_hand = schema.Hand(
            small_blind=self.small_blind,
            big_blind=self.big_blind,
            dealer_seat=dealer_position,
            total_pot=0,
            reached_showdown=False,
        )
        session.add(self.current_hand)
        session.flush()
        
        # Create hand_player records
        for position, (name, stack) in enumerate(zip(player_names, player_stacks)):
            player_id = self._get_player_id(name)
            
            # Determine special positions
            is_dealer = (position == dealer_position)
            is_small_blind = (position == 0)  # First player is SB
            is_big_blind = (position == 1)    # Second player is BB
            
            hand_player = schema.HandPlayer(
                hand_id=self.current_hand.hand_id,
                player_id=player_id,
                seat_number=position,
                is_dealer=is_dealer,
                is_small_blind=is_small_blind,
                is_big_blind=is_big_blind,
                position=position,
                starting_stack=stack
            )
            session.add(hand_player)
            
            # Add to the cache using player_id as the key
            self.hand_player_cache[player_id] = hand_player
        
        # If this hand is part of a group, create the association
        if self.hand_group_name is not None:
            hand_group = self._get_or_create_hand_group()
            
            # Get the next index in the group
            max_index = session.query(sa.func.max(schema.HandGroupHand.hand_index)) \
                            .filter_by(hand_group_id=hand_group.id) \
                            .scalar() or -1
                            
            hand_group_hand = schema.HandGroupHand(
                hand_group_id=hand_group.id,
                hand_id=self.current_hand.hand_id,
                hand_index=max_index + 1
            )
            session.add(hand_group_hand)
            
        self.action_counter = 0
        session.flush()

    def onHandEnd(self, names: List[str], stacks: List[int], winning_pots: List[gm.SPot]) -> None:
        """Record hand end results"""        
        # Update final pot amount
        total_pot = sum(pot.amount for pot in winning_pots)
        self.current_hand.total_pot = total_pot

        # Update player final stacks
        self._update_hand_players_final_stacks(names, stacks)
        
        # Record pot distributions
        self._create_pot_distributions(winning_pots)        
        self.resetHandData()


    def resetHandData(self) -> None:
        """Reset for next hand"""
        self.get_session().commit()
        self.current_hand = None
        self.current_stage = None
        self.bet_start_times = {}  # Clear any leftover timing data
        self.hand_player_cache = {}  # Clear the hand player cache


    def onPreflopStart(self) -> None:
        """Record preflop start"""
        self.current_stage = schema.Stage.PREFLOP


    def onPreflopEnd(self, pots: List[gm.SPot]) -> None:
        """Record preflop pots and players contesting them"""
        self._record_pots(pots)


    def onFlopStart(self, card0: int, card1: int, card2: int) -> None:
        """Record flop cards"""
        self.current_stage = schema.Stage.FLOP
        self.current_hand.community_flop_0 = card0
        self.current_hand.community_flop_1 = card1
        self.current_hand.community_flop_2 = card2
        self.get_session().flush()


    def onFlopEnd(self, pots: List[gm.SPot]) -> None:
        """Record flop pots and players contesting them"""
        self._record_pots(pots)

    def onTurnStart(self, card: int) -> None:
        """Record turn card"""
        self.current_stage = schema.Stage.TURN
        self.current_hand.community_turn = card
        self.get_session().flush()


    def onTurnEnd(self, pots: List[gm.SPot]) -> None:
        """Record turn pots and players contesting them"""
        self._record_pots(pots)

    def onRiverStart(self, card: int) -> None:
        """Record river card"""            
        self.current_stage = schema.Stage.RIVER
        self.current_hand.community_river = card
        self.get_session().flush()


    def onRiverEnd(self, pots: List[gm.SPot]) -> None:
        """Record river pots and players contesting them"""
        self._record_pots(pots)


    def onShowdown(self, community_cards: List[int], player_names: List[str], player_hands: List[Tuple[int, int]]) -> None:
        """Record showdown details including hand combinations"""
        self.current_stage = schema.Stage.SHOWDOWN
        
        # Mark that this hand reached showdown
        self.current_hand.reached_showdown = True
        
        # Calculate hand combinations for all players
        combinations = gm.Combination.calculateCombinations(community_cards, player_hands)
        
        # Update player hands and combinations
        for player_name, hand, combination in zip(player_names, player_hands, combinations):
            hand_player = self._get_hand_player(player_name)
            # Mark if this player reached showdown (not folded)
            folded = (hand[0] == -1 or hand[1] == -1)
            hand_player.reached_showdown = not folded
            
            # Skip remaining processing if player folded
            if folded:
                continue
                
            # Update hole cards
            hand_player.hand_card_0 = hand[0] 
            hand_player.hand_card_1 = hand[1] 
            
            # Record combination information
            kickers = combination.getKickers()
            combo_type = combination.getType()
            
            # Map C++ enum to database enum
            hand_player.hand_combination_type = schema.HandCombinationType[combo_type.name]
            # Store best cards that make a combination
            hand_player.best_card_0 = kickers[0]
            hand_player.best_card_1 = kickers[1]
            hand_player.best_card_2 = kickers[2]
            hand_player.best_card_3 = kickers[3]
            hand_player.best_card_4 = kickers[4]
    
        self.get_session().flush()

    def onPlayerHandDealt(self, player_name: str, cards: Tuple[int, int]) -> None:
        """Record player's hole cards"""
        hand_player = self._get_hand_player(player_name)
        if hand_player:
            hand_player.hand_card_0 = cards[0] 
            hand_player.hand_card_1 = cards[1]  
            self.get_session().flush()

    def onPlayerBetTurn(self, player_name: str, total_stage_bet: int, to_call: int, 
                       min_raise: int, player_stack: int) -> None:
        """Record when it's player's turn to bet and start timing"""
        # Store the timestamp when the player's turn begins
        self.bet_start_times[player_name] = time.time()

    def onPlayerBetAccepted(self, player_name: str, bet_type: gm.BetType, current_bet: int, 
                           total_stage_bet: int, new_stack: int) -> None:
        """Record player bet action with timing information"""
        action_type = schema.ActionType[bet_type.name]
            
        # Check if player went all-in (stack is 0) and it's not a fold
        if new_stack == 0 and action_type != schema.ActionType.FOLD:
            # Get HandPlayer and set all-in flag immediately
            hand_player = self._get_hand_player(player_name)
            hand_player.was_all_in = True
        
        # Calculate decision time if we have a start time
        decision_time_ms = None
        if player_name in self.bet_start_times:
            start_time = self.bet_start_times.pop(player_name)
            decision_time_ms = int((time.time() - start_time) * 1000)
        
        # Record the action with timing information
        self._record_action(player_name, action_type, current_bet, decision_time_ms)

        self.current_hand.last_action_stage = self.current_stage
