#include "solver/round_cards/round_cards.h"
#include "hand_data/card.h"
#include "round_view/canonical_form_cards.h"

#include <algorithm>
#include <array>
#include <numeric>
#include <random>
#include <stdexcept>

RoundCards::RoundCards(int n_players)
    : n_players_(n_players), rng_(random_device{}()) {
    if (n_players_ < 1) {
        throw invalid_argument("RoundCards: n_players must be at least 1");
    }
    player_hands_.resize(n_players_, EMPTY_HAND);
}

void RoundCards::seed(uint64_t s) {
    seed_seq seq{ s, s >> 32 };
    rng_.seed(seq);
}

void RoundCards::sampleRandomCards() {
    const int needed = 2 * n_players_ + 5;
    if (needed > 52) {
        throw invalid_argument(
            "RoundCards::sampleRandomCards: need " + to_string(needed) +
            " cards but deck has 52 (reduce n_players)"
        );
    }

    array<uint8_t, 52> deck{};
    iota(deck.begin(), deck.end(), 0); // int counter; assigns 0..51 into uint8_t slots

    shuffle(deck.begin(), deck.end(), rng_);

    int i = 0;
    for (int p = 0; p < n_players_; ++p) {
        player_hands_[p] = {deck[i], deck[i + 1]};
        i += 2;
    }
    for (int c = 0; c < 5; ++c) {
        community_cards_[c] = deck[i + c];
    }

    resetCanonicalStorage();
    recomputeCanonicalPreflop();
    recomputeCanonicalPostflop(Stage::FLOP);
    recomputeCanonicalPostflop(Stage::TURN);
    recomputeCanonicalPostflop(Stage::RIVER);
}

void RoundCards::resetCanonicalStorage() {
    canonical_hands_preflop_.resize(n_players_);
    stage_indep_canonical_flop_.resize(n_players_);
    stage_indep_canonical_turn_.resize(n_players_);
    stage_indep_canonical_river_.resize(n_players_);
    stage_dep_canonical_flop_.resize(n_players_);
    stage_dep_canonical_turn_.resize(n_players_);
    stage_dep_canonical_river_.resize(n_players_);

    for (Hand& h : canonical_hands_preflop_) {
        h.fill(Card::NOT_SET);
    }
    for (array<uint8_t, 5>& a : stage_indep_canonical_flop_) {
        a.fill(Card::NOT_SET);
    }
    for (array<uint8_t, 6>& a : stage_indep_canonical_turn_) {
        a.fill(Card::NOT_SET);
    }
    for (array<uint8_t, 7>& a : stage_indep_canonical_river_) {
        a.fill(Card::NOT_SET);
    }
    for (array<uint8_t, 5>& a : stage_dep_canonical_flop_) {
        a.fill(Card::NOT_SET);
    }
    for (array<uint8_t, 6>& a : stage_dep_canonical_turn_) {
        a.fill(Card::NOT_SET);
    }
    for (array<uint8_t, 7>& a : stage_dep_canonical_river_) {
        a.fill(Card::NOT_SET);
    }
}

void RoundCards::recomputeCanonicalPreflop() {
    for (int player_idx = 0; player_idx < n_players_; ++player_idx) {
        vector<uint8_t> cards = getCards(Stage::PREFLOP, player_idx);
        vector<uint8_t> c_hand = CanonicalFormCards::cardsToCanonicalForm(
            cards, CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
        );
        copy(c_hand.begin(), c_hand.end(), canonical_hands_preflop_[player_idx].begin());
    }
}

bool RoundCards::flopIsSet() const {
    return community_cards_[0] != Card::NOT_SET && community_cards_[1] != Card::NOT_SET &&
        community_cards_[2] != Card::NOT_SET;
}

bool RoundCards::handsAreSet() const {
    for (const Hand& h : player_hands_) {
        if (h[0] == Card::NOT_SET || h[1] == Card::NOT_SET) {
            return false;
        }
    }
    return true;
}

bool RoundCards::turnCardIsSet() const {
    return community_cards_[3] != Card::NOT_SET;
}

bool RoundCards::riverCardIsSet() const {
    return community_cards_[4] != Card::NOT_SET;
}

void RoundCards::recomputeCanonicalPostflop(Stage stage) {
    if (stage != Stage::FLOP && stage != Stage::TURN && stage != Stage::RIVER) {
        throw invalid_argument("recomputeCanonicalPostflopStage: stage must be FLOP, TURN, or RIVER");
    }
    const int stage_idx = static_cast<int>(stage);
    for (int player_idx = 0; player_idx < n_players_; ++player_idx) {
        const array<uint8_t*, 4> indep = stageIndependentCanonicalPointers(player_idx);
        const array<uint8_t*, 4> dep = stageDependentCanonicalPointers(player_idx);
        vector<uint8_t> cards = getCards(stage, player_idx);
        vector<uint8_t> c_indep = CanonicalFormCards::cardsToCanonicalForm(
            cards, CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
        );
        copy(c_indep.begin(), c_indep.end(), indep[stage_idx]);

        vector<uint8_t> c_dep = CanonicalFormCards::cardsToCanonicalForm(
            cards, CanonicalFormCards::CanonicalFormType::STAGE_DEPENDENT
        );
        copy(c_dep.begin(), c_dep.end(), dep[stage_idx]);
    }
}

void RoundCards::reset() {
    fill(player_hands_.begin(), player_hands_.end(), EMPTY_HAND);
    community_cards_.fill(Card::NOT_SET);
    resetCanonicalStorage();
}

void RoundCards::setHands(const vector<Hand>& hands) {
    if (flopIsSet()) {
        throw logic_error("RoundCards::setHands: cannot set hands while flop is already set");
    }
    if (int(hands.size()) != n_players_) {
        throw invalid_argument(
            "Number of cards " + to_string(hands.size()) + " " +
            "must be equal to the number of players " + to_string(n_players_)
        );
    }
    player_hands_ = hands;
    recomputeCanonicalPreflop();
}

void RoundCards::setFlop(const array<uint8_t, 3>& flop) {
    if (!handsAreSet()) {
        throw logic_error("RoundCards::setFlop: hands must be set before flop");
    }
    if (turnCardIsSet()) {
        throw logic_error("RoundCards::setFlop: cannot set flop after turn is set");
    }
    copy(flop.begin(), flop.end(), community_cards_.begin());
    recomputeCanonicalPostflop(Stage::FLOP);
}

void RoundCards::setTurn(uint8_t turn) {
    if (!flopIsSet()) {
        throw logic_error("RoundCards::setTurn: flop must be set before turn");
    }
    if (turnCardIsSet()) {
        throw logic_error("RoundCards::setTurn: turn card is already set");
    }
    if (riverCardIsSet()) {
        throw logic_error("RoundCards::setTurn: cannot set turn after river is set");
    }
    community_cards_[3] = turn;
    recomputeCanonicalPostflop(Stage::TURN);
}

void RoundCards::setRiver(uint8_t river) {
    community_cards_[4] = river;
    recomputeCanonicalPostflop(Stage::RIVER);
}

void RoundCards::updateCards(
    const vector<Hand>& hands,
    const array<uint8_t, 5>& community_cards
) {
    reset();
    setHands(hands);
    array<uint8_t, 3> flop = {community_cards[0], community_cards[1], community_cards[2]};
    setFlop(flop);
    setTurn(community_cards[3]);
    setRiver(community_cards[4]);
}

array<uint8_t*, 4> RoundCards::stageIndependentCanonicalPointers(int player_idx) {
    return array<uint8_t*, 4>{
        canonical_hands_preflop_[player_idx].data(),
        stage_indep_canonical_flop_[player_idx].data(),
        stage_indep_canonical_turn_[player_idx].data(),
        stage_indep_canonical_river_[player_idx].data(),
    };
}

array<uint8_t*, 4> RoundCards::stageDependentCanonicalPointers(int player_idx) {
    return array<uint8_t*, 4>{
        canonical_hands_preflop_[player_idx].data(),
        stage_dep_canonical_flop_[player_idx].data(),
        stage_dep_canonical_turn_[player_idx].data(),
        stage_dep_canonical_river_[player_idx].data(),
    };
}

vector<uint8_t> RoundCards::getCards(Stage stage, int player_idx) const {
    vector<uint8_t> cards;
    array<uint8_t, 2> player_hand = player_hands_[player_idx];
    vector<uint8_t> community_cards = getCommunityCards(stage);
    cards.insert(cards.end(), player_hand.begin(), player_hand.end());
    cards.insert(cards.end(), community_cards.begin(), community_cards.end());
    return cards;
}

const vector<Hand>& RoundCards::getPlayerHands() const {
    return player_hands_;
}

const Hand& RoundCards::getCanonicalHandPreflop(int player_idx) const {
    return canonical_hands_preflop_.at(player_idx);
}

const array<uint8_t, 5>& RoundCards::getStageIndependentCanonicalFlop(int player_idx) const {
    return stage_indep_canonical_flop_.at(player_idx);
}

const array<uint8_t, 6>& RoundCards::getStageIndependentCanonicalTurn(int player_idx) const {
    return stage_indep_canonical_turn_.at(player_idx);
}

const array<uint8_t, 7>& RoundCards::getStageIndependentCanonicalRiver(int player_idx) const {
    return stage_indep_canonical_river_.at(player_idx);
}

const array<uint8_t, 5>& RoundCards::getStageDependentCanonicalFlop(int player_idx) const {
    return stage_dep_canonical_flop_.at(player_idx);
}

const array<uint8_t, 6>& RoundCards::getStageDependentCanonicalTurn(int player_idx) const {
    return stage_dep_canonical_turn_.at(player_idx);
}

const array<uint8_t, 7>& RoundCards::getStageDependentCanonicalRiver(int player_idx) const {
    return stage_dep_canonical_river_.at(player_idx);
}

const Hand& RoundCards::getPlayerHand(int player_idx) const {
    return player_hands_.at(player_idx);
}

vector<uint8_t> RoundCards::getCommunityCards(Stage stage) const {
    switch (stage) {
        case Stage::PREFLOP:
            return vector<uint8_t>();
        case Stage::FLOP:
            return vector<uint8_t>(community_cards_.begin(), community_cards_.begin() + 3);
        case Stage::TURN:
            return vector<uint8_t>(community_cards_.begin(), community_cards_.begin() + 4);
        case Stage::RIVER:
            return vector<uint8_t>(community_cards_.begin(), community_cards_.end());
        default:
            throw invalid_argument("Invalid stage");
    }
}

const array<uint8_t, 5>& RoundCards::getCommunityCards() const {
    return community_cards_;
}
