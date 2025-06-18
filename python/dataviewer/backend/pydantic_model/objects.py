from decimal import Decimal
from pydantic import BaseModel, ConfigDict
import poker_database.schema as db_schema
import enum

HandCombinationTypeStr = enum.Enum(
    "HandCombinationTypeStr", 
    [(c_t.name, c_t.name) for c_t in db_schema.HandCombinationType]
)


class BaseModelValidate(BaseModel, validate_assignment=True):
    pass


class Pot(BaseModelValidate):
    amount: Decimal
    players_idx: list[int]


class PotWinning(BaseModelValidate):
    amount: Decimal
    player_idx: int
    pot_idx: int


class Action(BaseModelValidate):
    player_idx: int
    stage: db_schema.Stage
    action_no: int
    action_type: db_schema.ActionType
    amount: int


class HandState(BaseModelValidate):
    stage: db_schema.Stage
    player_stacks: list[Decimal]
    player_folded: set[int]
    stage_bets: list[Decimal]
    last_action: Action | None

    def copy(self) -> "HandState":
        # sets last_action to None - as intended 
        self_copy = self.model_copy(deep=True)
        self_copy.last_action = None
        return self_copy


class HandCombination(BaseModelValidate):
    combination_type: HandCombinationTypeStr # type: ignore
    sorted_cards: tuple[int, int, int, int, int]


class HandInfo(BaseModelValidate):
    hand_id: int
    player_names: list[str]
    dealer_position: int
    player_cards: list[tuple[int | None, int | None]]
    community_cards: list[int]
    # there is an error related to using int-valued enum as dict key 
    # use a list for pots from after preflop to after river 
    pots_after_stage: list[list[Pot]]
    winning_pots: list[PotWinning]
    hand_combinations: list[HandCombination | None]
    

class HandHistoryResponse(BaseModelValidate):
    info: HandInfo
    states: list[HandState]


class HandGroup(BaseModelValidate):
    name: str
    group_id: int
    hand_ids: list[int]


class HandGroupsData(BaseModelValidate):
    all_hand_ids: list[int]
    groups: list[HandGroup]
