#include "solver/mixed_cards_node/mc_cards_data.h"

#include <cassert>
#include <stdexcept>
#include <utility>

using namespace std;


namespace mixed_cards {

CardsData::CardsData(
    int n_players,
    const vector<int>& dead_players,
    array<uint8_t, 3> flop
) :
    sampled_hands_(),
    n_players_(n_players),
    alive_players_idx_(n_players, dead_players),
    live_cards_helper_(flop),
    player_flop_equity_store_(Stage::FLOP, Stage::FLOP),
    alive_player_turn_equity_stores_(),
    alive_player_river_equity_stores_(),
    player_preflop_canonical_cards_(),
    player_flop_canonical_cards_(),
    alive_player_turn_canonical_cards_(),
    alive_player_river_canonical_cards_()
{
    for (int i = 0; i < alive_players_idx_.nAlive(); ++i) {
        sampled_hands_.push_back(EMPTY_HAND);
    }
}


const Hand& CardsData::getHand(int player_index) const {
    return sampled_hands_[alive_players_idx_.aIdx(player_index)];
}

const Hand& CardsData::getAliveHand(int alive_idx) const {
    return sampled_hands_[alive_idx];
}

const vector<uint8_t>& CardsData::getFlop() const {
    return live_cards_helper_.getFlop();
}

const array<bool, 52>& CardsData::getDeadCardsMask() const {
    return live_cards_helper_.getDeadCardsMask();
}

vector<Hand> CardsData::getAllHands() const {
    vector<Hand> hands;
    for (int player_idx = 0; player_idx < n_players_; ++player_idx) {
        if (alive_players_idx_.isAlive(player_idx)) {
            hands.push_back(getHand(player_idx));
        } else {
            hands.push_back(EMPTY_HAND);
        }
    }
    return hands;
}

int CardsData::getNumberOfLiveCards(Stage stage) const {
    return live_cards_helper_.getNumberOfLiveCards(stage);
}

int CardsData::getNumberOfTurns() const {
    return live_cards_helper_.getNumberOfTurns();
}

int CardsData::getNumberOfRivers() const {
    return live_cards_helper_.getNumberOfRivers();
}

uint8_t CardsData::getCardByLiveIndex(
    uint8_t turn_live_index, uint8_t river_live_index
) const {
    return live_cards_helper_.getCardByLiveIndex(turn_live_index, river_live_index);
}

uint8_t CardsData::getTurn(uint8_t turn_live_index) const {
    return live_cards_helper_.getTurn(turn_live_index);
}

uint8_t CardsData::getRiver(uint8_t turn_live_index, uint8_t river_live_index) const {
    return live_cards_helper_.getRiver(turn_live_index, river_live_index);
}

void CardsData::setAliveHands(vector<Hand> hands) {
    sampled_hands_ = std::move(hands);
    live_cards_helper_.setHands(sampled_hands_);

    initPlayerEquityStores();
    initRoundCardsStores();
}


void CardsData::setAllHands(vector<Hand> hands) {
    for (int player_idx = 0; player_idx < n_players_; ++player_idx) {
        if (alive_players_idx_.isAlive(player_idx)) {
            assert(hands[player_idx] != EMPTY_HAND);
            size_t data_idx = alive_players_idx_.aIdx(player_idx);
            sampled_hands_[data_idx] = hands[player_idx];
        } else {
            assert(hands[player_idx] == EMPTY_HAND);
        }
    }

    live_cards_helper_.setHands(sampled_hands_);

    initPlayerEquityStores();
    initRoundCardsStores();
}

void CardsData::initPlayerEquityStores() {
    player_flop_equity_store_.updateCards(getAllHands(), getFlop());

    for (uint8_t turn_live_idx = 0; turn_live_idx < getNumberOfTurns(); ++turn_live_idx) {
        vector<uint8_t> turn_community_cards(getFlop());
        turn_community_cards.push_back(getTurn(turn_live_idx));

        PlayerEquityStore player_turn_equity_store(Stage::TURN, Stage::TURN);
        player_turn_equity_store.updateCards(getAllHands(), turn_community_cards);
        alive_player_turn_equity_stores_.push_back(std::move(player_turn_equity_store));

        for (uint8_t river_live_idx = 0; river_live_idx < getNumberOfRivers(); ++river_live_idx) {
            vector<uint8_t> river_community_cards(turn_community_cards);
            river_community_cards.push_back(getRiver(turn_live_idx, river_live_idx));

            PlayerEquityStore player_river_equity_store(Stage::RIVER, Stage::RIVER);
            player_river_equity_store.updateCards(getAllHands(), river_community_cards);
            alive_player_river_equity_stores_.push_back(std::move(player_river_equity_store));
        }
    }
}


void CardsData::initRoundCardsStores() {
    player_preflop_canonical_cards_.clear();
    player_flop_canonical_cards_.clear();
    alive_player_turn_canonical_cards_.clear();
    alive_player_river_canonical_cards_.clear();

    for (int alive_idx = 0; alive_idx < alive_players_idx_.nAlive(); ++alive_idx) {
        player_preflop_canonical_cards_.push_back(
            PlayerStageCanonicalCards(getAliveHand(alive_idx), {})
        );
        player_flop_canonical_cards_.push_back(
            PlayerStageCanonicalCards(getAliveHand(alive_idx), getFlop())
        );
    }

    for (uint8_t turn_live_idx = 0; turn_live_idx < getNumberOfTurns(); ++turn_live_idx) {
        vector<PlayerStageCanonicalCards> alive_players_turn_canonical_cards;

        vector<uint8_t> turn_community_cards(getFlop());
        turn_community_cards.push_back(getTurn(turn_live_idx));
        for (int alive_idx = 0; alive_idx < alive_players_idx_.nAlive(); ++alive_idx) {
            alive_players_turn_canonical_cards.push_back(
                PlayerStageCanonicalCards(getAliveHand(alive_idx), turn_community_cards)
            );
        }
        alive_player_turn_canonical_cards_.push_back(std::move(alive_players_turn_canonical_cards));
        
        for (uint8_t river_live_idx = 0; river_live_idx < getNumberOfRivers(); ++river_live_idx) {
            vector<PlayerStageCanonicalCards> alive_players_river_canonical_cards;
            vector<uint8_t> river_community_cards(turn_community_cards);
            river_community_cards.push_back(getRiver(turn_live_idx, river_live_idx));
            for (int alive_idx = 0; alive_idx < alive_players_idx_.nAlive(); ++alive_idx) {
                alive_players_river_canonical_cards.push_back(
                    PlayerStageCanonicalCards(getAliveHand(alive_idx), river_community_cards)
                );
            }
            alive_player_river_canonical_cards_.push_back(std::move(alive_players_river_canonical_cards));
        }
    }
}


vector<double> CardsData::getEquity(
    const vector<int>& players,
    uint8_t turn_live_index,
    uint8_t river_live_index
) {
    Stage stage = live_cards_helper_.getStage(turn_live_index, river_live_index);

    if (stage == Stage::FLOP) {
        PlayerEquityStore& equity_store = player_flop_equity_store_;
        return equity_store.getEquity(stage, players);
    } else if (stage == Stage::TURN) {
        const size_t turn_data_store_index = turn_live_index;
        PlayerEquityStore& equity_store = alive_player_turn_equity_stores_.at(turn_data_store_index);
        return equity_store.getEquity(stage, players);
    } else if (stage == Stage::RIVER) {
        const size_t river_data_store_index =
            live_cards_helper_.getRiverDataStoreIndex(turn_live_index, river_live_index);
        PlayerEquityStore& equity_store = alive_player_river_equity_stores_.at(river_data_store_index);
        return equity_store.getEquity(stage, players);
    } else {
        throw invalid_argument("CardsData::getEquity: invalid stage");
    }
}


const PlayerStageCanonicalCards& CardsData::getCanonicalCardsData(
    int player_index,
    uint8_t turn_live_index,
    uint8_t river_live_index
) const {

    Stage stage = live_cards_helper_.getStage(turn_live_index, river_live_index);

    int a_idx = alive_players_idx_.aIdx(player_index);

    if (stage == Stage::FLOP) {
        return player_flop_canonical_cards_[a_idx];
    } else if (stage == Stage::TURN) {
        return alive_player_turn_canonical_cards_[turn_live_index][a_idx];
    } else if (stage == Stage::RIVER) {
        const size_t river_store_idx =
            live_cards_helper_.getRiverDataStoreIndex(turn_live_index, river_live_index);
        return alive_player_river_canonical_cards_[river_store_idx][a_idx];
    } else {
        throw invalid_argument("CardsData::canonicalCardsAt: invalid stage");
    }
}

const vector<uint8_t>& CardsData::getCanonicalHand(int player_index) const {
    const int a_idx = alive_players_idx_.aIdx(player_index);
    return player_preflop_canonical_cards_[a_idx].getStageIndepCanonicalCards();
}

uint64_t CardsData::getCanonicalHandId(int player_index) const {
    const int a_idx = alive_players_idx_.aIdx(player_index);
    return player_preflop_canonical_cards_[a_idx].getStageIndepId();
}

const vector<uint8_t>& CardsData::getStageIndepCanonicalCards(
    int player_index,
    uint8_t turn_live_index,
    uint8_t river_live_index
) const {
    const PlayerStageCanonicalCards& slot = getCanonicalCardsData(
        player_index, turn_live_index, river_live_index
    );
    return slot.getStageIndepCanonicalCards();
}

const vector<uint8_t>& CardsData::getStageDepCanonicalCards(
    int player_index,
    uint8_t turn_live_index,
    uint8_t river_live_index
) const {
    const PlayerStageCanonicalCards& slot = getCanonicalCardsData(
        player_index, turn_live_index, river_live_index
    );
    return slot.getStageDepCanonicalCards();
}

uint64_t CardsData::getStateIndepId(
    int player_index,
    uint8_t turn_live_index,
    uint8_t river_live_index
) const {
    const PlayerStageCanonicalCards& slot = getCanonicalCardsData(
        player_index, turn_live_index, river_live_index
    );
    return slot.getStageIndepId();
}

uint64_t CardsData::getStateDepId(
    int player_index,
    uint8_t turn_live_index,
    uint8_t river_live_index
) const {
    const PlayerStageCanonicalCards& slot = getCanonicalCardsData(
        player_index, turn_live_index, river_live_index
    );
    return slot.getStageDepId();
}


// --- CardsDataView ---------------------------------------------------------------------------

CardsDataView::CardsDataView(
    const CardsData& cards_data,
    int player_index,
    Stage stage,
    uint8_t turn_live_index,
    uint8_t river_live_index
) :
    cards_data_(cards_data),
    player_index_(player_index),
    stage_(stage),
    turn_live_index_(turn_live_index),
    river_live_index_(river_live_index)
{
    raiseOnInvalidLiveIndex(stage, turn_live_index, river_live_index);
}

const Hand& CardsDataView::getHand() const {
    return cards_data_.getHand(player_index_);
}

vector<uint8_t> CardsDataView::getCommunityCards() const {
    return getCommunityCards(stage_);
}


void CardsDataView::raiseOnInvalidStage(Stage stage) const {
    if (stage > stage_) {
        throw invalid_argument(
            "CardsDataView::getCommunityCards: stage is greater than the stage of the view"
        );
    }
}

void CardsDataView::raiseOnInvalidLiveIndex(
    Stage stage,
    uint8_t turn_live_index,
    uint8_t river_live_index
) const {
    if (stage == Stage::TURN && turn_live_index == Card::NOT_SET) {
        throw invalid_argument(
            "CardsDataView::getCommunityCards: turn_live_index must be set if stage is TURN"
        );
    }
    if (stage == Stage::RIVER && (river_live_index == Card::NOT_SET || turn_live_index == Card::NOT_SET)) {
        throw invalid_argument(
            "CardsDataView::getCommunityCards: river_live_index and turn_live_index must be set if stage is RIVER"
        );
    }
}

vector<uint8_t> CardsDataView::getCommunityCards(Stage stage) const {
    raiseOnInvalidStage(stage);

    vector<uint8_t> community_cards;
    if (stage >= Stage::FLOP) {
        const vector<uint8_t>& flop = cards_data_.getFlop();
        community_cards.assign(flop.begin(), flop.end());
    }
    if (stage >= Stage::TURN) {
        const uint8_t turn = cards_data_.getTurn(turn_live_index_);
        community_cards.push_back(turn);
    }
    if (stage >= Stage::RIVER) {
        const uint8_t river = cards_data_.getRiver(turn_live_index_, river_live_index_);
        community_cards.push_back(river);
    }
    return community_cards;
}

Stage CardsDataView::getStage() const {
    return stage_;
}

int CardsDataView::getPlayerIndex() const {
    return player_index_;
}

const vector<uint8_t>& CardsDataView::getStageIndepCanonicalCards(Stage stage) const {
    raiseOnInvalidStage(stage);
    raiseOnInvalidLiveIndex(stage, turn_live_index_, river_live_index_);

    if (stage == Stage::PREFLOP) {
        return cards_data_.getCanonicalHand(player_index_);
    } else if (stage == Stage::FLOP) {
        return cards_data_.getStageIndepCanonicalCards(
            player_index_, Card::NOT_SET, Card::NOT_SET
        );
    } else if (stage == Stage::TURN) {
        return cards_data_.getStageIndepCanonicalCards(
            player_index_, turn_live_index_, Card::NOT_SET
        );
    } else if (stage == Stage::RIVER || stage == Stage::SHOWDOWN) {
        return cards_data_.getStageIndepCanonicalCards(
            player_index_, turn_live_index_, river_live_index_
        );
    } else {
        throw invalid_argument("CardsDataView::getStageIndepCanonicalCards: invalid stage");
    }
}

const vector<uint8_t>& CardsDataView::getStageDepCanonicalCards(Stage stage) const {
    raiseOnInvalidStage(stage);
    raiseOnInvalidLiveIndex(stage, turn_live_index_, river_live_index_);

    if (stage == Stage::PREFLOP) {
        return cards_data_.getCanonicalHand(player_index_);
    } else if (stage == Stage::FLOP) {
        return cards_data_.getStageDepCanonicalCards(
            player_index_, Card::NOT_SET, Card::NOT_SET
        );
    } else if (stage == Stage::TURN) {
        return cards_data_.getStageDepCanonicalCards(
            player_index_, turn_live_index_, Card::NOT_SET
        );
    } else if (stage == Stage::RIVER || stage == Stage::SHOWDOWN) {
        return cards_data_.getStageDepCanonicalCards(
            player_index_, turn_live_index_, river_live_index_
        );
    } else {
        throw invalid_argument("CardsDataView::getStageDepCanonicalCards: invalid stage");
    }
}

uint64_t CardsDataView::getStageIndepCanonicalId(Stage stage) const {
    raiseOnInvalidStage(stage);
    raiseOnInvalidLiveIndex(stage, turn_live_index_, river_live_index_);

    if (stage == Stage::PREFLOP) {
        return cards_data_.getCanonicalHandId(player_index_);
    } else if (stage == Stage::FLOP) {
        return cards_data_.getStateIndepId(player_index_, Card::NOT_SET, Card::NOT_SET);
    } else if (stage == Stage::TURN) {
        return cards_data_.getStateIndepId(player_index_, turn_live_index_, Card::NOT_SET);
    } else if (stage == Stage::RIVER || stage == Stage::SHOWDOWN) {
        return cards_data_.getStateIndepId(player_index_, turn_live_index_, river_live_index_);
    } else {
        throw invalid_argument("CardsDataView::getStageIndepCanonicalId: invalid stage");
    }
}

uint64_t CardsDataView::getStageDepCanonicalId(Stage stage) const {
    raiseOnInvalidStage(stage);
    raiseOnInvalidLiveIndex(stage, turn_live_index_, river_live_index_);

    if (stage == Stage::PREFLOP) {
        return cards_data_.getCanonicalHandId(player_index_);
    } else if (stage == Stage::FLOP) {
        return cards_data_.getStateDepId(player_index_, Card::NOT_SET, Card::NOT_SET);
    } else if (stage == Stage::TURN) {
        return cards_data_.getStateDepId(player_index_, turn_live_index_, Card::NOT_SET);
    } else if (stage == Stage::RIVER || stage == Stage::SHOWDOWN) {
        return cards_data_.getStateDepId(player_index_, turn_live_index_, river_live_index_);
    } else {
        throw invalid_argument("CardsDataView::getStageDepCanonicalId: invalid stage");
    }
}

}  // namespace mixed_cards
