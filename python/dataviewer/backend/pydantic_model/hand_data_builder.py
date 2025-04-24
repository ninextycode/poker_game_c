from .objects import *
import poker_database.schema as db_schema
import logging


logger = logging.getLogger('uvicorn.error')


class HandStateBuilder:
    def __init__(self, orm_hand_data: db_schema.Hand):
        self.orm_hand_data = orm_hand_data
        self.player_names = None


    def build(self) -> HandHistoryResponse:
        self.player_names = [
            p.name for p in self.orm_hand_data.hand_players
        ]
        response = HandHistoryResponse(
            info=self._build_hand_info(),
            states=self._build_hand_states()
        )
        return response


    def _build_hand_states(self):
        hand_state_list: list[HandState]  = []

        stage = db_schema.Stage.PREFLOP
        zero_stage_bets = [
            Decimal(0) for _ in self.orm_hand_data.hand_players
        ]
        first_state = HandState(
            player_stacks=[
                p.starting_stack
                for p in self.orm_hand_data.hand_players
            ],
            player_folded=set(),
            stage=stage,
            stage_bets=list(zero_stage_bets),
            last_action=None
        )

        hand_state_list.append(first_state)

        hand_state = first_state
        for orm_action in self.orm_hand_data.actions:
            action = self.action_from_db_schema(orm_action)
            new_hand_states = self._apply_action(hand_state, action)
            hand_state_list.extend(new_hand_states)
            hand_state = new_hand_states[-1]

        if self.orm_hand_data.reached_showdown:
            # Before showdown, some betting stages might have been skipped due to all-in situations
            # where no further actions were taken. We need to add hand states for these skipped stages
            # as they won't be created when iterating through actions, but cards were still dealt
            last_state = hand_state_list[-1]
            while last_state.stage.value < db_schema.Stage.RIVER.value:
                next_stage = db_schema.Stage(last_state.stage.value + 1)
                last_state = self._update_stage(last_state, next_stage)
                hand_state_list.append(last_state)

        final_state = hand_state_list[-1].copy()
        final_state.player_stacks = [
            p.final_stack if p.final_stack is not None else 0
            for p in self.orm_hand_data.hand_players
        ]
        final_state.stage_bets = list(zero_stage_bets)

        hand_state_list.append(final_state)

        return hand_state_list


    def _apply_action(self, hand_state: HandState, new_action: Action) -> list[HandState]:
        """
        Apply an action to a hand state
        Return the list of new states that result from the action.
        """
        new_states = []
        
        # will clear old last_action value
        new_state = hand_state.copy()

        # create new HandState just for the betting stage transition
        if new_state.stage != new_action.stage :
            new_state = self._update_stage(hand_state, new_action.stage)
            new_states.append(new_state)
            new_state = new_state.copy()
            
        new_state.last_action = new_action
        
        player_idx = new_action.player_idx

        if new_action.action_type == db_schema.ActionType.FOLD:
            new_state.player_folded.add(player_idx)
        else:
            new_state.stage_bets[player_idx] += Decimal(new_action.amount)
            new_state.player_stacks[player_idx] -= Decimal(new_action.amount)
        
        new_states.append(new_state)

        return new_states


    def _update_stage(self, hand_state: HandState, new_stage: db_schema.Stage) -> HandState:
        """Update hand state after the game moved to next betting stage"""
        hand_state = hand_state.copy()
        hand_state.stage = new_stage
        hand_state.stage_bets = [
            Decimal(0) for _ in self.player_names
        ]
        return hand_state

    def _build_hand_info(self) -> HandInfo:
        dealer_position = self.orm_hand_data.dealer_seat
        player_cards = [
            (p.hand_card_0, p.hand_card_1)
            for p in self.orm_hand_data.hand_players
        ]

        community_cards = []
        if self.orm_hand_data.reached_showdown:
            last_stage = db_schema.Stage.SHOWDOWN
        else:
            last_stage = self.orm_hand_data.last_action_stage
        
        logger.debug('this is a debug message')
        print("last_stage", last_stage)
        if last_stage.value >= db_schema.Stage.FLOP.value:
            community_cards.extend([
                # TODO remove this check for 0 card that used to be missing
                self.orm_hand_data.community_flop_0 if self.orm_hand_data.community_flop_0 is not None else -1,
                self.orm_hand_data.community_flop_1,
                self.orm_hand_data.community_flop_2
            ])
        if last_stage.value >= db_schema.Stage.TURN.value:
            community_cards.append(
                self.orm_hand_data.community_turn
            )
        if last_stage.value >= db_schema.Stage.RIVER.value:
            community_cards.append(
                self.orm_hand_data.community_river
            )
    
        pots_after_stage = {}
        for pot in self.orm_hand_data.pots:
            pot_amount = Decimal(pot.amount)
            pot_players = [
                self.player_names.index(p.name) for p in pot.contestants
            ]
            if pot.stage not in pots_after_stage:
                pots_after_stage[pot.stage] = []
            pots_after_stage[pot.stage].append(
                Pot(amount=pot_amount, players_idx=pot_players)
            )
        
        pots_after_stage_list = []
        for stage in db_schema.Stage:
            if stage in pots_after_stage:
                pots_after_stage_list.append(pots_after_stage[stage])
            else:
                break

        winning_pots = []
        for pot in self.orm_hand_data.winning_pots:
            pot_amount = Decimal(pot.pot_amount_won)
            pot_player = self.player_names.index(pot.player.name)
            winning_pots.append(
                PotWinning(
                    amount=pot_amount,
                    player_idx=pot_player,
                    pot_idx=pot.pot_index
                )
            )
        
        hand_combinations = []
        for player in self.orm_hand_data.hand_players:
            if player.hand_combination_type is None:
                hand_combinations.append(None)
            else:
                hand_combinations.append(
                    HandCombination(
                        combination_type=player.hand_combination_type.name,
                        sorted_cards=(
                            player.best_card_0,
                            player.best_card_1,
                            player.best_card_2,
                            player.best_card_3,
                            player.best_card_4
                        )
                    )
                )

        hand_info = HandInfo(
            hand_id=self.orm_hand_data.hand_id,
            player_names=self.player_names,
            dealer_position=dealer_position,
            player_cards=player_cards,
            community_cards=community_cards,
            pots_after_stage=pots_after_stage_list,
            hand_combinations=hand_combinations,
            winning_pots=winning_pots
        )
        return hand_info


    def action_from_db_schema(self, db_action: db_schema.Action):
        action = Action(
            player_idx=self.player_names.index(
                db_action.player.name
            ),
            stage=db_action.stage,
            action_no=db_action.action_no,
            action_type=db_action.action_type,
            amount=db_action.amount
        )
        return action