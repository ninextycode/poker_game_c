import sqlalchemy as sa
from sqlalchemy.orm import relationship, DeclarativeBase, Mapped
from sqlalchemy.orm.collections import mapped_collection
import enum
from datetime import datetime, timezone
from sqlalchemy.ext.associationproxy import association_proxy
import sqlalchemy.dialects.postgresql as psql
import logging


logging.getLogger("sqlalchemy").setLevel(logging.WARNING)


naming_convention = {
    "ix": "ix_%(column_0_label)s",
    "uq": "uq_%(table_name)s_%(column_0_name)s",
    "ck": "ck_%(table_name)s_%(constraint_name)s",
    "fk": "fk_%(table_name)s_%(column_0_name)s_%(referred_table_name)s",
    "pk": "pk_%(table_name)s"
}


class Base(DeclarativeBase):
    metadata = sa.MetaData(naming_convention=naming_convention)

    def __repr__(self):
        data = {col.name: getattr(self, col.name, None) for col in self.__table__.columns}
        return f"{self.__class__.__name__}({", ".join(f"{k}={v!r}" for k, v in data.items())})"


# Enums for consistent types
# The sequence has natural ordering, so we can use Integer values
class Stage(enum.Enum):
    PREFLOP = 0
    FLOP = 1
    TURN = 2
    RIVER = 3
    SHOWDOWN = 4


class ActionType(enum.Enum):
    FOLD = "FOLD"
    SMALL_BLIND = "SMALL_BLIND"
    BIG_BLIND = "BIG_BLIND"
    SMALL_BLIND_ALLIN = "SMALL_BLIND_ALLIN"
    BIG_BLIND_ALLIN = "BIG_BLIND_ALLIN"
    CHECK = "CHECK"
    CALL = "CALL"
    BET = "BET"
    RAISE = "RAISE"
    ALLIN_CALL = "ALLIN_CALL"
    ALLIN_BET = "ALLIN_BET"
    ALLIN_RAISE = "ALLIN_RAISE"


class HandCombinationType(enum.Enum):
    HIGH_CARD = 0
    PAIR = 1
    TWO_PAIR = 2
    THREE_OF_A_KIND = 3
    STRAIGHT = 4
    FLUSH = 5
    FULL_HOUSE = 6
    FOUR_OF_A_KIND = 7
    STRAIGHT_FLUSH = 8
    ROYAL_FLUSH = 9


class Player(Base):
    """
    Represents a poker player in the system.
    Stores basic player information and maintains relationships to hands played
    """
    __tablename__ = "players"
    
    player_id = sa.Column(sa.Integer, primary_key=True)
    name = sa.Column(sa.String(100), nullable=False, index=True)
    
    # Relationships
    hands_played: Mapped[list["HandPlayer"]] = relationship("HandPlayer", back_populates="player")


class Hand(Base):
    """
    Represents a single poker hand (play from preflop to showdown) in a game session.
    This class stores information about a specific hand played in a poker game,
    including blind amounts, community cards, pot information, and timestamps.
    """
    __tablename__ = "hands"
    
    __table_args__ = (
        sa.CheckConstraint("0 <= community_flop_0 AND community_flop_0 <= 51", name="check_flop_0_range"),
        sa.CheckConstraint("0 <= community_flop_1 AND community_flop_1 <= 51", name="check_flop_1_range"),
        sa.CheckConstraint("0 <= community_flop_2 AND community_flop_2 <= 51", name="check_flop_2_range"),
        sa.CheckConstraint("0 <= community_turn AND community_turn <= 51", name="check_turn_range"),
        sa.CheckConstraint("0 <= community_river AND community_river <= 51", name="check_river_range")
    )

    # Bet amounts are stored as integer number of "chips"
    # Single "chip" value is stored as a Numeric entry in the database

    hand_id = sa.Column(sa.Integer, primary_key=True)
    timestamp = sa.Column(sa.DateTime, default=lambda : datetime.now(timezone.utc), nullable=False, index=True)
    
    # may be unnecessary as dealer is always the last player
    dealer_seat = sa.Column(sa.Integer, nullable=False)

    small_blind = sa.Column(sa.Integer, nullable=False)
    big_blind = sa.Column(sa.Integer, nullable=False)

    ante = sa.Column(sa.Integer, nullable=True)
    chip_value = sa.Column(sa.Numeric(10, 2), nullable=False, default=1)  # Value of a single chip in the currency of the game
    
    # Community cards
    community_flop_0 = sa.Column(sa.Integer, nullable=True)
    community_flop_1 = sa.Column(sa.Integer, nullable=True)
    community_flop_2 = sa.Column(sa.Integer, nullable=True)
    community_turn = sa.Column(sa.Integer, nullable=True)
    community_river = sa.Column(sa.Integer, nullable=True)
    
    total_pot = sa.Column(sa.Integer, nullable=False, default=0)
    rake = sa.Column(sa.Integer, nullable=True)
    
    last_action_stage = sa.Column(psql.ENUM(Stage), nullable=True)
    reached_showdown = sa.Column(sa.Boolean, default=False)
    
    # Relationships
    hand_players: Mapped[list["HandPlayer"]] = relationship(
        "HandPlayer", back_populates="hand", lazy="joined",
        cascade="all, delete-orphan", order_by="HandPlayer.seat_number"
    )
    actions: Mapped[list["Action"]] = relationship(
        "Action", back_populates="hand", order_by="Action.action_no", lazy="joined",
        cascade="all, delete-orphan"
    )
    pots: Mapped[list["Pot"]] = relationship(
        "Pot", back_populates="hand",
        order_by="Pot.pot_index", cascade="all, delete-orphan",
        lazy="joined"
    )
    winning_pots: Mapped[list["PotDistribution"]] = relationship(
        "PotDistribution", back_populates="hand",
        order_by="PotDistribution.pot_index", cascade="all, delete-orphan",
        lazy="joined"
    )


class HandPlayer(Base):
    """
    Association class linking players to hands with detailed player-specific information.
    Acts as a join table with additional attributes beyond the basic relationship.
    """
    __tablename__ = "hand_players"
    
    __table_args__ = (
        sa.CheckConstraint("0 <= hand_card_0 AND hand_card_0 <= 51", name="check_hand_card_0_range"),
        sa.CheckConstraint("0 <= hand_card_1 AND hand_card_1 <= 51", name="check_hand_card_1_range"),
        sa.CheckConstraint("best_card_0 IS NULL OR (0 <= best_card_0 AND best_card_0 <= 51)", name="check_best_card_0_range"),
        sa.CheckConstraint("best_card_5 IS NULL OR (0 <= best_card_1 AND best_card_1 <= 51)", name="check_best_card_1_range"),
        sa.CheckConstraint("best_card_2 IS NULL OR (0 <= best_card_2 AND best_card_2 <= 51)", name="check_best_card_2_range"),
        sa.CheckConstraint("best_card_3 IS NULL OR (0 <= best_card_3 AND best_card_3 <= 51)", name="check_best_card_3_range"),
        sa.CheckConstraint("best_card_4 IS NULL OR (0 <= best_card_4 AND best_card_4 <= 51)", name="check_best_card_4_range"),
        sa.UniqueConstraint("hand_id", "player_id", name="unique_player_per_hand"),
        sa.UniqueConstraint("hand_id", "seat_number", name="unique_seat_per_hand"),
    )

    id = sa.Column(sa.Integer, primary_key=True)
    hand_id = sa.Column(sa.Integer, sa.ForeignKey("hands.hand_id"), nullable=False)
    player_id = sa.Column(sa.Integer, sa.ForeignKey("players.player_id"), nullable=False)
    seat_number = sa.Column(sa.Integer, nullable=False)
    is_dealer = sa.Column(sa.Boolean, default=False)
    is_small_blind = sa.Column(sa.Boolean, default=False)
    is_big_blind = sa.Column(sa.Boolean, default=False)
    position = sa.Column(sa.Integer, nullable=False)  # Position at the table (0 = small blind, 1 = big blind,... last = dealer)
    starting_stack = sa.Column(sa.Integer, nullable=False)
    hand_card_0 = sa.Column(sa.Integer, nullable=True)
    hand_card_1 = sa.Column(sa.Integer, nullable=True)
    final_stack = sa.Column(sa.Integer, nullable=True) # TODO change to false
    net_change = sa.Column(sa.Integer, nullable=True)
    
    # Showdown information
    best_card_0 = sa.Column(sa.Integer, nullable=True)
    best_card_1 = sa.Column(sa.Integer, nullable=True)
    best_card_2 = sa.Column(sa.Integer, nullable=True)
    best_card_3 = sa.Column(sa.Integer, nullable=True)
    best_card_4 = sa.Column(sa.Integer, nullable=True)
    hand_combination_type = sa.Column(psql.ENUM(HandCombinationType), nullable=True)
    was_all_in = sa.Column(sa.Boolean, default=False)
    reached_showdown = sa.Column(sa.Boolean, default=False)

    # Relationships
    hand: Mapped["Hand"] = relationship("Hand", back_populates="hand_players")
    player: Mapped["Player"] = relationship("Player", back_populates="hands_played")
    
    # Proxy property to access player name directly
    name = association_proxy("player", "name")


class Action(Base):
    """
    Represents a single player action during a poker hand.
    Records the type of action (fold, check, bet, etc.), the amount involved,
    and the stage of the hand when the action occurred.
    Actions are ordered by action number within each hand.
    """
    __tablename__ = "actions"
    
    hand_id = sa.Column(sa.Integer, sa.ForeignKey("hands.hand_id"), nullable=False, primary_key=True)
    action_no = sa.Column(sa.Integer, nullable=False, primary_key=True)
    player_id = sa.Column(sa.Integer, sa.ForeignKey("players.player_id"), nullable=False)
    stage = sa.Column(psql.ENUM(Stage), nullable=False)
    action_type = sa.Column(psql.ENUM(ActionType), nullable=False)
    # Bet amount in chips, -1 for fold, 0 for check, positive for bet/call/raise
    amount = sa.Column(sa.Integer, nullable=False) 
    
    # Relationships
    hand: Mapped["Hand"] = relationship("Hand", back_populates="actions")
    player: Mapped["Player"] = relationship("Player", lazy="joined")
    # Optional timing information - how long the action took in milliseconds
    decision_time_ms = sa.Column(sa.Integer, nullable=True)
    

class PotDistribution(Base):
    """
    Tracks how pot money is distributed to winners at the end of a hand.
    Useful for complex scenarios with multiple pots, split pots, or partial wins.
    Records which players won which amount of chips and from which pot.
    """
    __tablename__ = "pot_distributions"
    
    id = sa.Column(sa.Integer, primary_key=True)
    hand_id = sa.Column(sa.Integer, sa.ForeignKey("hands.hand_id"), nullable=False)
    player_id = sa.Column(sa.Integer, sa.ForeignKey("players.player_id"), nullable=False)
    pot_amount_won = sa.Column(sa.Integer, nullable=False)
    pot_index = sa.Column(sa.Integer, nullable=False)  # 0 - "main", 1... - "side"
    
    # Relationships
    hand: Mapped["Hand"] = relationship("Hand", back_populates="winning_pots")
    player: Mapped["Player"] = relationship("Player")


class HandGroup(Base):
    """
    A collection of poker hands grouped together for analysis or organization.
    Allows hands to be arranged in a specific order and labeled for easier reference.
    """
    __tablename__ = 'hand_groups'
    id = sa.Column(sa.Integer, primary_key=True)
    name = sa.Column(sa.String, nullable=True)  # Optional, for labeling the group
    created_at = sa.Column(sa.DateTime, default=lambda : datetime.now(timezone.utc))
    
    # Relationship to associate hands in a specific order
    hand_group_hands: Mapped[list["HandGroupHand"]] = relationship(
        "HandGroupHand",
        back_populates="hand_group",
        cascade="all, delete-orphan",
        order_by="HandGroupHand.hand_index",
        lazy="joined",
    )


class HandGroupHand(Base):
    """
    Association class linking hands to hand groups with an ordering index.
    Allows the same hand to belong to multiple groups while maintaining
    a specific order within each group.
    """
    __tablename__ = "hand_group_hands"
    hand_group_id = sa.Column(sa.Integer, sa.ForeignKey('hand_groups.id'), primary_key=True)
    hand_id = sa.Column(sa.Integer, sa.ForeignKey('hands.hand_id'), primary_key=True)
    hand_index = sa.Column(sa.Integer, nullable=False)  # Defines the order within the group
    
    hand_group: Mapped["HandGroup"] = relationship("HandGroup", back_populates="hand_group_hands")
    hand: Mapped["Hand"] = relationship("Hand")


class Pot(Base):
    """
    Represents a pot of chips in a poker hand that players compete for.
    Tracks main pot and side pots separately with their amounts and eligible players.
    Records which betting stage created the pot.
    Folded players are not considered as contestants for the pot.
    """
    __tablename__ = "pots"
    
    id = sa.Column(sa.Integer, primary_key=True)
    hand_id = sa.Column(sa.Integer, sa.ForeignKey("hands.hand_id"), nullable=False, index=True)
    # Indicates the betting round that just ended (e.g. Stage.PREFLOP, Stage.FLOP, etc.)
    stage = sa.Column(psql.ENUM(Stage), nullable=False)
    pot_index = sa.Column(sa.Integer, nullable=False)  # 0 for main pot, 1+ for side pots
    amount = sa.Column(sa.Integer, nullable=False)  # Total chips in this pot
    
    # Relationships
    hand: Mapped["Hand"] = relationship("Hand", back_populates="pots")
        
    # Relationship to PotContestant as a private collection.
    _pot_contestants: Mapped[list["PotContestant"]] = relationship("PotContestant", back_populates="pot", cascade="all, delete-orphan")
    # Association proxy gives you a list of Player objects from the PotContestant entries.
    contestants = association_proxy("_pot_contestants", "player")


class PotContestant(Base):
    """
    Association class linking players to pots they're eligible to win.
    Used to track which players have contributed to and contest to win which pot.
    Folded players are not present in this association.
    """
    __tablename__ = "pot_contestants"
    pot_id = sa.Column(sa.Integer, sa.ForeignKey("pots.id"), primary_key=True)
    player_id = sa.Column(sa.Integer, sa.ForeignKey("players.player_id"), primary_key=True)
    
    # Relationships back to Pot and Player
    pot: Mapped["Pot"] = relationship("Pot", back_populates="_pot_contestants")
    player: Mapped["Player"] = relationship("Player")
