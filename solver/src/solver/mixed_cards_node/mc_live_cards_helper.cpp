#include "solver/mixed_cards_node/mc_live_cards_helper.h"

#include <stdexcept>
#include <utility>

using namespace std;


namespace mixed_cards {

LiveCardsHelper::LiveCardsHelper(
    array<uint8_t, 3> flop
) :
    hands_(),
    frozen_flop_cards_(flop.begin(), flop.end())
{
    for (uint8_t card : frozen_flop_cards_) {
        if (postflop_dead_cards_[card]) {
            throw logic_error(
                "LiveCardsHelper::LiveCardsHelper: duplicate card - card is already dead"
            );
        }
        postflop_dead_cards_[card] = true;
    }
}


void LiveCardsHelper::setHands(vector<Hand> hands) {
    for (const Hand& prev_hand : hands_) {
        labelHandCardsDead(prev_hand, false);
    }
    hands_ = std::move(hands);
    for (const Hand& hand : hands_) {
        labelHandCardsDead(hand, true);
    }

    initTurnRiverLiveCards();
}


const vector<uint8_t>& LiveCardsHelper::getFlop() const {
    return frozen_flop_cards_;
}


const array<bool, 52>& LiveCardsHelper::getDeadCardsMask() const {
    return postflop_dead_cards_;
}


int LiveCardsHelper::getNumberOfLiveCards(Stage stage) const {
    if (stage == Stage::TURN) {
        return getNumberOfTurns();
    } else if (stage == Stage::RIVER) {
        return getNumberOfRivers();
    } else {
        throw invalid_argument("LiveCardsHelper::getNumberOfLiveCards: stage must be TURN or RIVER");
    }
}

int LiveCardsHelper::getNumberOfTurns() const {
    return 52 - 2 * int(hands_.size()) - 3;
}


int LiveCardsHelper::getNumberOfRivers() const {
    return 52 - 2 * int(hands_.size()) - 3 - 1;
}


Stage LiveCardsHelper::getStage(
    uint8_t turn_live_index,
    uint8_t river_live_index
) const {
    if (turn_live_index == Card::NOT_SET && river_live_index == Card::NOT_SET) {
        return Stage::FLOP;
    } else if (turn_live_index != Card::NOT_SET && river_live_index == Card::NOT_SET) {
        return Stage::TURN;
    } else if (turn_live_index != Card::NOT_SET && river_live_index != Card::NOT_SET) {
        return Stage::RIVER;
    } else {
        throw invalid_argument(
            "LiveCardsHelper::getStage: turn_live_index must be set if river_live_index is set"
        );
    }
}


uint8_t LiveCardsHelper::getCardByLiveIndex(
    uint8_t turn_live_index,
    uint8_t river_live_index
) const {
    if (river_live_index != Card::NOT_SET) {
        return getRiver(turn_live_index, river_live_index);
    } else {
        return getTurn(turn_live_index);
    }
}

uint8_t LiveCardsHelper::getTurn(uint8_t turn_live_index) const {
    if (turn_live_index == Card::NOT_SET) {
        throw invalid_argument(
            "LiveCardsHelper::getTurn: turn_live_index must be set"
        );
    }
    if (turn_live_index >= getNumberOfTurns()) {
        throw invalid_argument(
            "LiveCardsHelper::getTurn: turn_live_index out of range"
        );
    }

    return turn_live_cards_[turn_live_index];
}


uint8_t LiveCardsHelper::getRiver(
    uint8_t turn_live_index,
    uint8_t river_live_index
) const {

    if (turn_live_index == Card::NOT_SET) {
        throw invalid_argument(
            "LiveCardsHelper::getRiver: turn_live_index must be set"
        );
    }
    if (river_live_index == Card::NOT_SET) {
        throw invalid_argument(
            "LiveCardsHelper::getRiver: river_live_index must be set"
        );
    }
    if (turn_live_index >= getNumberOfTurns()) {
        throw invalid_argument(
            "LiveCardsHelper::getRiver: turn_live_index out of range"
        );
    }
    if (river_live_index >= getNumberOfRivers()) {
        throw invalid_argument(
            "LiveCardsHelper::getRiver: river_live_index out of range"
        );
    }

    const vector<uint8_t>& river_live_cards =
        river_live_cards_by_turn_live_index_[turn_live_index];
    return river_live_cards[river_live_index];
}


size_t LiveCardsHelper::getRiverDataStoreIndex(
    uint8_t turn_live_index,
    uint8_t river_live_index
) const {
    return turn_live_index * getNumberOfRivers() + river_live_index;
}


vector<uint8_t> LiveCardsHelper::getCommunityCards(
    uint8_t turn_live_index,
    uint8_t river_live_index
) const {
    vector<uint8_t> community_cards = frozen_flop_cards_;
    if (turn_live_index != Card::NOT_SET) {
        community_cards.push_back(getTurn(turn_live_index));
    }
    if (river_live_index != Card::NOT_SET) {
        community_cards.push_back(getRiver(turn_live_index, river_live_index));
    }
    return community_cards;
}

void LiveCardsHelper::labelHandCardsDead(const Hand& hand, bool is_dead) {
    if (hand == EMPTY_HAND) { return; }

    for (size_t i = 0; i < 2; ++i) {
        uint8_t card = hand[i];
        if (is_dead && postflop_dead_cards_[card]) {
            throw logic_error(
                "LiveCardsHelper::labelHandCardsDead: duplicate card - card is already dead"
            );
        }
        postflop_dead_cards_[card] = is_dead;
    }
}


void LiveCardsHelper::initTurnRiverLiveCards() {
    turn_live_cards_.clear();
    river_live_cards_by_turn_live_index_.clear();

    for (uint8_t turn_card = 0; turn_card < 52; ++turn_card) {
        if (postflop_dead_cards_[turn_card]) {
            continue;
        }
        turn_live_cards_.push_back(turn_card);

        vector<uint8_t> river_live_cards;
        for (uint8_t river_card = 0; river_card < 52; ++river_card) {
            if (postflop_dead_cards_[river_card] || river_card == turn_card) {
                continue;
            }
            river_live_cards.push_back(river_card);
        }
        river_live_cards_by_turn_live_index_.push_back(std::move(river_live_cards));
    }
}

}  // namespace mixed_cards
