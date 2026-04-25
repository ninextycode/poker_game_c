#include "solver/round_cards/player_round_cards.h"
#include "solver/straregy_key/cards_cluster_map.h"
#include "hand_data/card.h"
#include "round_view/canonical_form_cards.h"

#include <algorithm>
#include <stdexcept>
#include <utility>
#include <vector>

using namespace std;

namespace {

size_t nCanonicalPackedCards(Stage stage) {
    switch (stage) {
        case Stage::PREFLOP:
            return 2;
        case Stage::FLOP:
            return 5;
        case Stage::TURN:
            return 6;
        case Stage::RIVER:
        case Stage::SHOWDOWN:
            return 7;
        default:
            throw invalid_argument("nCanonicalPackedCards: invalid stage");
    }
}

} // namespace

PlayerStageCanonicalCards::PlayerStageCanonicalCards(
    const Hand& hand, const vector<uint8_t>& community_cards
) {
    Stage stage = stageFromNCards(static_cast<int>(community_cards.size()));

    vector<uint8_t> cards;
    cards.reserve(2 + community_cards.size());
    cards.insert(cards.end(), hand.begin(), hand.end());
    cards.insert(cards.end(), community_cards.begin(), community_cards.end());

    stage_indep_canonical_cards_ = CanonicalFormCards::cardsToCanonicalForm(
        cards, CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
    );
    stage_indep_id_ = CardsClusterMap::cardsToKey(stage_indep_canonical_cards_.data(), stage);

    if (stage == Stage::TURN || stage == Stage::RIVER) {
        stage_dep_canonical_cards_ = CanonicalFormCards::cardsToCanonicalForm(
            cards, CanonicalFormCards::CanonicalFormType::STAGE_DEPENDENT
        );
        stage_dep_id_ = CardsClusterMap::cardsToKey(stage_dep_canonical_cards_->data(), stage);
    } else {
        stage_dep_canonical_cards_ = nullopt;
        stage_dep_id_ = stage_indep_id_;
    }
}

const vector<uint8_t>& PlayerStageCanonicalCards::getStageIndepCanonicalCards() const {
    return stage_indep_canonical_cards_;
}

const vector<uint8_t>& PlayerStageCanonicalCards::getStageDepCanonicalCards() const {
    if (stage_dep_canonical_cards_.has_value()) {
        return stage_dep_canonical_cards_.value();
    }
    return stage_indep_canonical_cards_;
}

uint64_t PlayerStageCanonicalCards::getStageIndepId() const {
    return stage_indep_id_;
}

uint64_t PlayerStageCanonicalCards::getStageDepId() const {
    return stage_dep_id_;
}

PlayerRoundCards::PlayerRoundCards()
 : hand_(EMPTY_HAND), community_cards_(5, Card::NOT_SET) {}

bool PlayerRoundCards::isHandSet() const {
    return hand_[0] != Card::NOT_SET && hand_[1] != Card::NOT_SET;
}

bool PlayerRoundCards::isFlopSet() const {
    return (
        community_cards_.size() >= 3
        && community_cards_[0] != Card::NOT_SET
        && community_cards_[1] != Card::NOT_SET
        && community_cards_[2] != Card::NOT_SET
    );
}

bool PlayerRoundCards::isTurnSet() const {
    return community_cards_.size() >= 4 && community_cards_[3] != Card::NOT_SET;
}

bool PlayerRoundCards::isRiverSet() const {
    return community_cards_.size() >= 5 && community_cards_[4] != Card::NOT_SET;
}

bool PlayerRoundCards::cardsSetUpToStage(Stage stage) const {
    switch (stage) {
        case Stage::PREFLOP:
            return isHandSet();
        case Stage::FLOP:
            return isFlopSet() && cardsSetUpToStage(Stage::PREFLOP);
        case Stage::TURN:
            return isTurnSet() && cardsSetUpToStage(Stage::FLOP);
        case Stage::RIVER:
        case Stage::SHOWDOWN:
            return isRiverSet() && cardsSetUpToStage(Stage::TURN);
        default:
            throw invalid_argument("PlayerRoundCards::cardsSetUpToStage: invalid stage");
    }
}

void PlayerRoundCards::rebuildStageCanonicals() {
    for (int si = 0; si <= static_cast<int>(Stage::RIVER); ++si) {
        Stage st = static_cast<Stage>(si);
        if (!cardsSetUpToStage(st)) {
            stage_canonical_cards_[static_cast<size_t>(si)] = nullopt;
            continue;
        }

        vector<uint8_t> comm;
        switch (st) {
            case Stage::PREFLOP:
                break;
            case Stage::FLOP:
                comm.assign(community_cards_.begin(), community_cards_.begin() + 3);
                break;
            case Stage::TURN:
                comm.assign(community_cards_.begin(), community_cards_.begin() + 4);
                break;
            case Stage::RIVER:
                comm = community_cards_;
                break;
            default:
                throw invalid_argument("PlayerRoundCards::rebuildStageCanonicals: invalid stage");
        }

        stage_canonical_cards_[static_cast<size_t>(si)] = PlayerStageCanonicalCards(hand_, comm);
    }

    if (cardsSetUpToStage(Stage::RIVER)) {
        stage_canonical_cards_[static_cast<size_t>(Stage::SHOWDOWN)] =
            stage_canonical_cards_[static_cast<size_t>(Stage::RIVER)];
    } else {
        stage_canonical_cards_[static_cast<size_t>(Stage::SHOWDOWN)] = nullopt;
    }
}

void PlayerRoundCards::reset() {
    hand_ = EMPTY_HAND;
    community_cards_.assign(5, Card::NOT_SET);
    stage_canonical_cards_.fill(nullopt);
}

void PlayerRoundCards::updateCards(Hand hand, vector<uint8_t> community_cards) {
    if (community_cards.size() != 5) {
        throw invalid_argument("PlayerRoundCards::updateCards: community_cards must have size 5");
    }
    reset();

    hand_ = std::move(hand);
    community_cards_ = std::move(community_cards);
    rebuildStageCanonicals();
}

void PlayerRoundCards::setHand(const Hand& hand) {
    hand_ = hand;
    rebuildStageCanonicals();
}

void PlayerRoundCards::setFlop(const array<uint8_t, 3>& flop, bool keep_next_stages) {
    copy(flop.begin(), flop.end(), community_cards_.begin());
    if (!keep_next_stages) {
        community_cards_[3] = Card::NOT_SET;
        community_cards_[4] = Card::NOT_SET;
    }
    rebuildStageCanonicals();
}

void PlayerRoundCards::setTurn(uint8_t turn, bool keep_next_stages) {
    community_cards_[3] = turn;
    if (!keep_next_stages) {
        community_cards_[4] = Card::NOT_SET;
    }
    rebuildStageCanonicals();
}

void PlayerRoundCards::setRiver(uint8_t river) {
    community_cards_[4] = river;
    rebuildStageCanonicals();
}

const Hand& PlayerRoundCards::getHand() const {
    return hand_;
}

const vector<uint8_t>& PlayerRoundCards::getCommunityCards() const {
    return community_cards_;
}

vector<uint8_t> PlayerRoundCards::getCommunityCards(Stage stage) const {
    switch (stage) {
        case Stage::PREFLOP:
            return {};
        case Stage::FLOP:
            return vector<uint8_t>(community_cards_.begin(), community_cards_.begin() + 3);
        case Stage::TURN:
            return vector<uint8_t>(community_cards_.begin(), community_cards_.begin() + 4);
        case Stage::RIVER:
        case Stage::SHOWDOWN:
            return vector<uint8_t>(community_cards_.begin(), community_cards_.end());
        default:
            throw invalid_argument("PlayerRoundCards::getCommunityCards: invalid stage");
    }
}

const vector<uint8_t>& PlayerRoundCards::getStageIndepCanonicalCards(Stage stage) const {
    const auto& slot = stage_canonical_cards_[static_cast<size_t>(stage)];
    if (slot.has_value()) {
        return slot->getStageIndepCanonicalCards();
    }
    thread_local vector<uint8_t> unset;
    unset.assign(nCanonicalPackedCards(stage), Card::NOT_SET);
    return unset;
}

const vector<uint8_t>& PlayerRoundCards::getStageDepCanonicalCards(Stage stage) const {
    const auto& slot = stage_canonical_cards_[static_cast<size_t>(stage)];
    if (slot.has_value()) {
        return slot->getStageDepCanonicalCards();
    }
    thread_local vector<uint8_t> unset;
    unset.assign(nCanonicalPackedCards(stage), Card::NOT_SET);
    return unset;
}

uint64_t PlayerRoundCards::getStateIndepId(Stage stage) const {
    const auto& slot = stage_canonical_cards_[static_cast<size_t>(stage)];
    if (slot.has_value()) {
        return slot->getStageIndepId();
    } else {
        throw logic_error("PlayerRoundCards::getStateIndepId: stage canonical not set");
    }
}

uint64_t PlayerRoundCards::getStateDepId(Stage stage) const {
    const auto& slot = stage_canonical_cards_[static_cast<size_t>(stage)];
    if (slot.has_value()) {
        return slot->getStageDepId();
    } else {
        throw logic_error("PlayerRoundCards::getStateDepId: stage canonical not set");
    }
}
