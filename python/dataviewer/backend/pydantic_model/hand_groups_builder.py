from dataviewer.backend.pydantic_model import HandGroup, HandGroupsData
import poker_database.schema as orm_schema

class HandGroupsBuilder:
    def __init__(self, hand_groups: list[orm_schema.HandGroup], all_hand_ids: list[int]):
        self.hand_groups = hand_groups
        self.all_hand_ids = all_hand_ids
        
    def build(self):
        hand_group_list = []
        for hand_group in self.hand_groups:
            hand_group_list.append(
                HandGroup(
                    group_id=hand_group.id,
                    name=f"Group {hand_group.id}",
                    hand_ids=[hgh.hand_id for hgh in hand_group.hand_group_hands]
                )
            )

        return HandGroupsData(
            all_hand_ids=self.all_hand_ids,
            groups=hand_group_list
        )
        