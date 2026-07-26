#include "solver/round_cards/player_round_cards.h"
#include "solver/straregy_key/cards_cluster_map.h"
#include "hand_data/card.h"
#include "round_view/canonical_form_cards.h"

#include <algorithm>
#include <array>
#include <span>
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

const HandAndCommunityCards& unsetCanonicalCards(size_t n) {
    static const HandAndCommunityCards preflop{2};
    static const HandAndCommunityCards flop{5};
    static const HandAndCommunityCards turn{6};
    static const HandAndCommunityCards river{7};

    switch (n) {
        case 2: return preflop;
        case 5: return flop;
        case 6: return turn;
        case 7: return river;
        default:
            throw invalid_argument("unsetCanonicalCards: invalid cards size");
    }
}

} // namespace

PlayerStageCanonicalCards::PlayerStageCanonicalCards(
    const Hand& hand, const vector<uint8_t>& community_cards
) {
    Stage stage = stageFromNCommunityCards(static_cast<int>(community_cards.size()));

    array<uint8_t, 7> cards{};
    const size_t n_cards = 2 + community_cards.size();
    cards[0] = hand[0];
    cards[1] = hand[1];
    copy(community_cards.begin(), community_cards.end(), cards.begin() + 2);
    const span<const uint8_t> packed_cards(cards.data(), n_cards);

    stage_indep_canonical_cards_ = CanonicalFormCards::cardsToCanonicalForm(
        packed_cards, CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
    );
    cluster_map_key_ = CardsClusterMap::cardsToKey(
        stage_indep_canonical_cards_.data(), stage
    );

    if (stage == Stage::TURN || stage == Stage::RIVER) {
        stage_dep_canonical_cards_ = CanonicalFormCards::cardsToCanonicalForm(
            packed_cards, CanonicalFormCards::CanonicalFormType::STAGE_DEPENDENT
        );
    } else {
        stage_dep_canonical_cards_ = nullopt;
    }
}

const HandAndCommunityCards& PlayerStageCanonicalCards::getStageIndepCanonicalCards() const {
    return stage_indep_canonical_cards_;
}

const HandAndCommunityCards& PlayerStageCanonicalCards::getStageDepCanonicalCards() const {
    if (stage_dep_canonical_cards_.has_value()) {
        return stage_dep_canonical_cards_.value();
    }
    return stage_indep_canonical_cards_;
}

uint64_t PlayerStageCanonicalCards::getClusterMapKey() const {
    return cluster_map_key_;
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
    for (int si = 0; si <= int(Stage::RIVER); ++si) {
        Stage st = Stage(si);
        if (!cardsSetUpToStage(st)) {
            stage_canonical_cards_[size_t(si)] = nullopt;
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

        stage_canonical_cards_[size_t(si)] = PlayerStageCanonicalCards(hand_, comm);
    }

    if (cardsSetUpToStage(Stage::RIVER)) {
        stage_canonical_cards_[size_t(Stage::SHOWDOWN)] =
            stage_canonical_cards_[size_t(Stage::RIVER)];
    } else {
        stage_canonical_cards_[size_t(Stage::SHOWDOWN)] = nullopt;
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

CommunityCards PlayerRoundCards::getCommunityCards(Stage stage) const {
    switch (stage) {
        case Stage::PREFLOP:
            return CommunityCards{};
        case Stage::FLOP:
            return CommunityCards(span<const uint8_t>(community_cards_.data(), 3));
        case Stage::TURN:
            return CommunityCards(span<const uint8_t>(community_cards_.data(), 4));
        case Stage::RIVER:
        case Stage::SHOWDOWN:
            return CommunityCards(span<const uint8_t>(community_cards_.data(), 5));
        default:
            throw invalid_argument("PlayerRoundCards::getCommunityCards: invalid stage");
    }
}

const HandAndCommunityCards& PlayerRoundCards::getStageIndepCanonicalCards(Stage stage) const {
    const auto& slot = stage_canonical_cards_[size_t(stage)];
    if (slot.has_value()) {
        return slot->getStageIndepCanonicalCards();
    } else {
        return unsetCanonicalCards(nCanonicalPackedCards(stage));
    }
}

const HandAndCommunityCards& PlayerRoundCards::getStageDepCanonicalCards(Stage stage) const {
    const auto& slot = stage_canonical_cards_[size_t(stage)];
    if (slot.has_value()) {
        return slot->getStageDepCanonicalCards();
    } else {
        return unsetCanonicalCards(nCanonicalPackedCards(stage));
    }
}

uint64_t PlayerRoundCards::getClusterMapKey(Stage stage) const {
    const auto& slot = stage_canonical_cards_[size_t(stage)];
    if (slot.has_value()) {
        return slot->getClusterMapKey();
    } else {
        throw logic_error("PlayerRoundCards::getClusterMapKey: stage canonical not set");
    }
}
