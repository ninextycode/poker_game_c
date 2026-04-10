#include "solver/round_cards/round_cards.h"
#include "solver/infoset_data/cards_cluster_map.h"
#include "hand_data/card.h"
#include "round_view/canonical_form_cards.h"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <vector>

RoundCards::RoundCards(int n_players, vector<int> dead_players)
 : 
    n_players_(n_players),
    n_alive_players_(0),
    dead_players_(std::move(dead_players)),
    alive_players_({}),
    is_alive_(),
    player_idx_to_data_idx_({}),
    player_hands_({}),
    canonical_hands_preflop_({}),
    stage_indep_canonical_flop_({}),
    stage_indep_canonical_turn_({}),
    stage_indep_canonical_river_({}),
    stage_dep_canonical_flop_({}),
    stage_dep_canonical_turn_({}),
    stage_dep_canonical_river_({})
{
    if (n_players_ < 1) {
        throw invalid_argument("RoundCards: n_players must be at least 1");
    }

    is_alive_.assign(n_players_, true);
    for (int s : dead_players_) {
        if (s >= 0 && s < n_players_) {
            is_alive_[s] = false;
        }
    }

    for (int i = 0; i < n_players_; ++i) {
        if (is_alive_[i]) {
            alive_players_.push_back(i);
            player_idx_to_data_idx_[i] = n_alive_players_;
            ++n_alive_players_;
        }
    }

    player_hands_.assign(n_alive_players_, EMPTY_HAND);
    community_cards_.fill(Card::NOT_SET);
    resetCanonicalStorage();
}

bool RoundCards::isPlayerDead(int player_idx) const {
    if (player_idx < 0 || player_idx >= n_players_) {
        return false;
    }
    return !is_alive_[player_idx];
}

bool RoundCards::isPlayerAlive(int player_idx) const {
    if (player_idx < 0 || player_idx >= n_players_) {
        return false;
    }
    return is_alive_[player_idx];
}

void RoundCards::throwOnBadPlayer(int player_idx) const {
    if (player_idx < 0 || player_idx >= n_players_) {
        throw invalid_argument("RoundCards: player_idx out of range");
    }
    if (!is_alive_[player_idx]) {
        throw invalid_argument("RoundCards: dead player has no hole cards");
    }
}

void RoundCards::resetCanonicalStorage() {
    resetCards(canonical_hands_preflop_, n_alive_players_);
    resetCards(stage_indep_canonical_flop_, n_alive_players_);
    resetCards(stage_indep_canonical_turn_, n_alive_players_);
    resetCards(stage_indep_canonical_river_, n_alive_players_);
    resetCards(stage_dep_canonical_flop_, n_alive_players_);
    resetCards(stage_dep_canonical_turn_, n_alive_players_);
    resetCards(stage_dep_canonical_river_, n_alive_players_);
    canonical_hands_preflop_key_.assign(n_alive_players_, NOT_SET_KEY);
    stage_indep_canonical_flop_key_.assign(n_alive_players_, NOT_SET_KEY);
    stage_indep_canonical_turn_key_.assign(n_alive_players_, NOT_SET_KEY);
    stage_indep_canonical_river_key_.assign(n_alive_players_, NOT_SET_KEY);
    stage_dep_canonical_flop_key_.assign(n_alive_players_, NOT_SET_KEY);
    stage_dep_canonical_turn_key_.assign(n_alive_players_, NOT_SET_KEY);
    stage_dep_canonical_river_key_.assign(n_alive_players_, NOT_SET_KEY);
}

void RoundCards::resetCanonicalForPlayer(int player_idx) {
    const int di = d_idx(player_idx);
    canonical_hands_preflop_[di].fill(Card::NOT_SET);
    stage_indep_canonical_flop_[di].fill(Card::NOT_SET);
    stage_indep_canonical_turn_[di].fill(Card::NOT_SET);
    stage_indep_canonical_river_[di].fill(Card::NOT_SET);
    stage_dep_canonical_flop_[di].fill(Card::NOT_SET);
    stage_dep_canonical_turn_[di].fill(Card::NOT_SET);
    stage_dep_canonical_river_[di].fill(Card::NOT_SET);
    canonical_hands_preflop_key_[di] = NOT_SET_KEY;
    stage_indep_canonical_flop_key_[di] = NOT_SET_KEY;
    stage_indep_canonical_turn_key_[di] = NOT_SET_KEY;
    stage_indep_canonical_river_key_[di] = NOT_SET_KEY;
    stage_dep_canonical_flop_key_[di] = NOT_SET_KEY;
    stage_dep_canonical_turn_key_[di] = NOT_SET_KEY;
    stage_dep_canonical_river_key_[di] = NOT_SET_KEY;
}

void RoundCards::resetCanonicalForPlayerFromStage(Stage stage, int player_idx) {
    switch (stage) {
        case Stage::PREFLOP:
            resetCanonicalForPlayer(player_idx);
            break;
        case Stage::FLOP: {
            const int di = d_idx(player_idx);
            stage_indep_canonical_flop_[di].fill(Card::NOT_SET);
            stage_dep_canonical_flop_[di].fill(Card::NOT_SET);
            stage_indep_canonical_flop_key_[di] = NOT_SET_KEY;
            stage_dep_canonical_flop_key_[di] = NOT_SET_KEY;
            resetCanonicalForPlayerFromStage(Stage::TURN, player_idx);
            break;
        }
        case Stage::TURN: {
            const int di = d_idx(player_idx);
            stage_indep_canonical_turn_[di].fill(Card::NOT_SET);
            stage_dep_canonical_turn_[di].fill(Card::NOT_SET);
            stage_indep_canonical_turn_key_[di] = NOT_SET_KEY;
            stage_dep_canonical_turn_key_[di] = NOT_SET_KEY;
            resetCanonicalForPlayerFromStage(Stage::RIVER, player_idx);
            break;
        }
        case Stage::RIVER: {
            const int di = d_idx(player_idx);
            stage_indep_canonical_river_[di].fill(Card::NOT_SET);
            stage_dep_canonical_river_[di].fill(Card::NOT_SET);
            stage_indep_canonical_river_key_[di] = NOT_SET_KEY;
            stage_dep_canonical_river_key_[di] = NOT_SET_KEY;
            break;
        }
        default:
            throw invalid_argument("RoundCards::resetCanonicalForPlayerFromStage: invalid stage");
    }
}

bool RoundCards::isFlopSet() const {
    return (
        community_cards_[0] != Card::NOT_SET 
        && community_cards_[1] != Card::NOT_SET 
        && community_cards_[2] != Card::NOT_SET
    );
}

bool RoundCards::areHandsSet() const {
    for (int player_idx : alive_players_) {
        if (!isHandSet(player_idx)) { return false; }
    }
    return true;
}

bool RoundCards::isHandSet(int player_idx) const {
    if (player_idx < 0 || player_idx >= n_players_ || !is_alive_[player_idx]) {
        return false;
    }
    Hand h = player_hands_[d_idx(player_idx)];
    return h[0] != Card::NOT_SET && h[1] != Card::NOT_SET;
}

bool RoundCards::isTurnSet() const {
    return community_cards_[3] != Card::NOT_SET;
}

bool RoundCards::isRiverSet() const {
    return community_cards_[4] != Card::NOT_SET;
}

bool RoundCards::isStageSet(Stage stage) const {
    switch (stage) {
        case Stage::PREFLOP: return areHandsSet();
        case Stage::FLOP: return isFlopSet();
        case Stage::TURN: return isTurnSet();
        case Stage::RIVER: return isRiverSet();
        default:
            throw invalid_argument("RoundCards::isStageSet: invalid stage");
    }
}

bool RoundCards::cardsSetUpToStage(Stage stage, int player_idx) const {
    if (player_idx < 0 || player_idx >= n_players_ || !is_alive_[player_idx]) {
        return false;
    }
    switch (stage) {
        case Stage::PREFLOP: return isHandSet(player_idx);
        case Stage::FLOP: return isFlopSet() && cardsSetUpToStage(Stage::PREFLOP, player_idx);
        case Stage::TURN: return isTurnSet() && cardsSetUpToStage(Stage::FLOP, player_idx);
        case Stage::RIVER: return isRiverSet() && cardsSetUpToStage(Stage::TURN, player_idx);
        default:
            throw invalid_argument("RoundCards::cardsSetUpToStage: invalid stage");
    }
}


void RoundCards::reset() {
    fill(player_hands_.begin(), player_hands_.end(), EMPTY_HAND);
    community_cards_.fill(Card::NOT_SET);
    resetCanonicalStorage();
}

void RoundCards::setHands(const vector<Hand>& hands) {
    if (hands.size() != alive_players_.size()) {
        throw invalid_argument("RoundCards::setHands: hands must have the same number of alive players");
    }
    for (size_t i = 0; i < alive_players_.size(); ++i) {
        setHand(alive_players_[i], hands[i]);
    }
}

void RoundCards::setHand(int player_idx, const Hand& hand) {
    throwOnBadPlayer(player_idx);

    player_hands_[d_idx(player_idx)] = hand;
    assertNoDuplicateCards();
    recomputeCanonicalForPlayerFromStage(Stage::PREFLOP, player_idx);
}

void RoundCards::setFlop(const array<uint8_t, 3>& flop, bool keep_next_stages) {
    copy(flop.begin(), flop.end(), community_cards_.begin());
    if (!keep_next_stages) {
        community_cards_[3] = Card::NOT_SET;
        community_cards_[4] = Card::NOT_SET;
    }
    assertNoDuplicateCards();
    recomputeCanonicalFromStage(Stage::FLOP);
}

void RoundCards::setTurn(uint8_t turn, bool keep_next_stages) {
    community_cards_[3] = turn;
    if (!keep_next_stages) {
        community_cards_[4] = Card::NOT_SET;
    }
    assertNoDuplicateCards();
    recomputeCanonicalFromStage(Stage::TURN);
}

void RoundCards::setRiver(uint8_t river) {
    community_cards_[4] = river;
    assertNoDuplicateCards();
    recomputeCanonicalFromStage(Stage::RIVER);
}


void RoundCards::recomputeCanonicalFromStage(Stage stage) {
    for (int player_idx : alive_players_) {
        recomputeCanonicalForPlayerFromStage(stage, player_idx);
    }
}

bool RoundCards::recomputeCanonicalForPlayerFromStage(Stage stage, int player_idx) {
    bool success = false;

    switch (stage) {
        case Stage::PREFLOP:
            success = recomputeCanonicalPreflopForPlayer(player_idx);
            if (success) { return recomputeCanonicalForPlayerFromStage(Stage::FLOP, player_idx); }
            break;
        case Stage::FLOP:
            success = recomputeCanonicalPostflopForPlayer(Stage::FLOP, player_idx);
            if (success) { return recomputeCanonicalForPlayerFromStage(Stage::TURN, player_idx); }
            break;
        case Stage::TURN:
            success = recomputeCanonicalPostflopForPlayer(Stage::TURN, player_idx);
            if (success) { return recomputeCanonicalForPlayerFromStage(Stage::RIVER, player_idx); }
            break;
        case Stage::RIVER:
            return recomputeCanonicalPostflopForPlayer(Stage::RIVER, player_idx);
        default:
            throw invalid_argument("RoundCards::recomputeCanonicalForPlayerFromStage: invalid stage");
    }

    return false;
}

bool RoundCards::recomputeCanonicalPreflopForPlayer(int player_idx) { 
    if (!isHandSet(player_idx)) {
        resetCanonicalForPlayer(player_idx);
        return false;
    }

    vector<uint8_t> cards = getCards(Stage::PREFLOP, player_idx);
    vector<uint8_t> c_hand = CanonicalFormCards::cardsToCanonicalForm(
        cards, CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
    );
    const int di = d_idx(player_idx);
    copy(c_hand.begin(), c_hand.end(), canonical_hands_preflop_[di].begin());
    canonical_hands_preflop_key_[di] = CardsClusterMap::cardsToKey(c_hand.data(), Stage::PREFLOP);

    return true;
}

bool RoundCards::recomputeCanonicalPostflopForPlayer(Stage stage, int player_idx) {
    if (stage != Stage::FLOP && stage != Stage::TURN && stage != Stage::RIVER) {
        throw invalid_argument("RoundCards::recomputeCanonicalPostflopForPlayer: stage must be FLOP, TURN, or RIVER");
    }

    if (!cardsSetUpToStage(stage, player_idx)) {
        resetCanonicalForPlayerFromStage(stage, player_idx); 
        return false;
    }

    uint8_t* indep = stageIndependentCanonicalPointer(stage, player_idx);
    uint8_t* dep = stageDependentCanonicalPointer(stage, player_idx);
    vector<uint8_t> cards = getCards(stage, player_idx);
    vector<uint8_t> c_indep = CanonicalFormCards::cardsToCanonicalForm(
        cards, CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
    );
    copy(c_indep.begin(), c_indep.end(), indep);

    vector<uint8_t> c_dep = CanonicalFormCards::cardsToCanonicalForm(
        cards, CanonicalFormCards::CanonicalFormType::STAGE_DEPENDENT
    );
    copy(c_dep.begin(), c_dep.end(), dep);

    getStateIndepKeyRef(stage, player_idx) = CardsClusterMap::cardsToKey(indep, stage);
    getStateDepKeyRef(stage, player_idx) = CardsClusterMap::cardsToKey(dep, stage);

    return true;
}


void RoundCards::assertNoDuplicateCards() const {
    array<bool, 52> dead_cards;
    dead_cards.fill(false);

    auto markDead = [&](uint8_t c) {
        if (c == Card::NOT_SET) { return; }
        if (dead_cards[c]) {
            throw logic_error("RoundCards::assertNoDuplicateCards: duplicate card");
        }
        dead_cards[c] = true;
    };

    for (int i = 0; i < n_alive_players_; ++i) {
        const Hand& h = player_hands_[i];
        markDead(h[0]);
        markDead(h[1]);
    }
    for (int i = 0; i < 5; ++i) {
        markDead(community_cards_[i]);
    }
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

uint8_t* RoundCards::stageIndependentCanonicalPointer(Stage stage, int player_idx) {
    switch (stage) {
        case Stage::PREFLOP: return canonical_hands_preflop_[d_idx(player_idx)].data();
        case Stage::FLOP: return stage_indep_canonical_flop_[d_idx(player_idx)].data();
        case Stage::TURN: return stage_indep_canonical_turn_[d_idx(player_idx)].data();
        case Stage::RIVER: return stage_indep_canonical_river_[d_idx(player_idx)].data();
        default:
            throw invalid_argument("RoundCards::stageIndependentCanonicalPointer: invalid stage");
    }
}

uint8_t* RoundCards::stageDependentCanonicalPointer(Stage stage, int player_idx) {
    switch (stage) {
        case Stage::PREFLOP: return canonical_hands_preflop_[d_idx(player_idx)].data();
        case Stage::FLOP: return stage_dep_canonical_flop_[d_idx(player_idx)].data();
        case Stage::TURN: return stage_dep_canonical_turn_[d_idx(player_idx)].data();
        case Stage::RIVER: return stage_dep_canonical_river_[d_idx(player_idx)].data();
        default:
            throw invalid_argument("RoundCards::stageDependentCanonicalPointer: invalid stage");
    }
}

vector<uint8_t> RoundCards::getCards(Stage stage, int player_idx) const {
    throwOnBadPlayer(player_idx);
    vector<uint8_t> cards;
    array<uint8_t, 2> player_hand = player_hands_[d_idx(player_idx)];
    vector<uint8_t> community_cards = getCommunityCards(stage);
    cards.insert(cards.end(), player_hand.begin(), player_hand.end());
    cards.insert(cards.end(), community_cards.begin(), community_cards.end());
    return cards;
}

const Hand& RoundCards::getCanonicalHandPreflop(int player_idx) const {
    throwOnBadPlayer(player_idx);
    return canonical_hands_preflop_.at(d_idx(player_idx));
}

const array<uint8_t, 5>& RoundCards::getStageIndependentCanonicalFlop(int player_idx) const {
    throwOnBadPlayer(player_idx);
    return stage_indep_canonical_flop_.at(d_idx(player_idx));
}

const array<uint8_t, 6>& RoundCards::getStageIndependentCanonicalTurn(int player_idx) const {
    throwOnBadPlayer(player_idx);
    return stage_indep_canonical_turn_.at(d_idx(player_idx));
}

const array<uint8_t, 7>& RoundCards::getStageIndependentCanonicalRiver(int player_idx) const {
    throwOnBadPlayer(player_idx);
    return stage_indep_canonical_river_.at(d_idx(player_idx));
}

const array<uint8_t, 5>& RoundCards::getStageDependentCanonicalFlop(int player_idx) const {
    throwOnBadPlayer(player_idx);
    return stage_dep_canonical_flop_.at(d_idx(player_idx));
}

const array<uint8_t, 6>& RoundCards::getStageDependentCanonicalTurn(int player_idx) const {
    throwOnBadPlayer(player_idx);
    return stage_dep_canonical_turn_.at(d_idx(player_idx));
}

const array<uint8_t, 7>& RoundCards::getStageDependentCanonicalRiver(int player_idx) const {
    throwOnBadPlayer(player_idx);
    return stage_dep_canonical_river_.at(d_idx(player_idx));
}


uint64_t RoundCards::getCanonicalHandPreflopKey(int player_idx) const {
    return getStateIndepKey(Stage::PREFLOP, player_idx);
}

uint64_t RoundCards::getStageIndepCanonicalFlopKey(int player_idx) const {
    return getStateIndepKey(Stage::FLOP, player_idx);
}

uint64_t RoundCards::getStageIndepCanonicalTurnKey(int player_idx) const {
    return getStateIndepKey(Stage::TURN, player_idx);
}

uint64_t RoundCards::getStageIndepCanonicalRiverKey(int player_idx) const {
    return getStateIndepKey(Stage::RIVER, player_idx);
}

uint64_t RoundCards::getStageDepCanonicalFlopKey(int player_idx) const {
    return getStateDepKey(Stage::FLOP, player_idx);
}

uint64_t RoundCards::getStageDepCanonicalTurnKey(int player_idx) const {
    return getStateDepKey(Stage::TURN, player_idx);
}

uint64_t RoundCards::getStageDepCanonicalRiverKey(int player_idx) const {
    return getStateDepKey(Stage::RIVER, player_idx);
}

uint64_t RoundCards::getStateIndepKey(Stage stage, int player_idx) const {
    throwOnBadPlayer(player_idx);
    const int di = d_idx(player_idx);
    switch (stage) {
        case Stage::PREFLOP:
            return canonical_hands_preflop_key_.at(di);
        case Stage::FLOP:
            return stage_indep_canonical_flop_key_.at(di);
        case Stage::TURN:
            return stage_indep_canonical_turn_key_.at(di);
        case Stage::RIVER:
        case Stage::SHOWDOWN:
            return stage_indep_canonical_river_key_.at(di);
        default:
            throw invalid_argument("RoundCards::getStateIndepKey: invalid stage");
    }
}

uint64_t RoundCards::getStateDepKey(Stage stage, int player_idx) const {
    throwOnBadPlayer(player_idx);
    const int di = d_idx(player_idx);
    switch (stage) {
        case Stage::PREFLOP:
            return canonical_hands_preflop_key_.at(di);
        case Stage::FLOP:
            return stage_dep_canonical_flop_key_.at(di);
        case Stage::TURN:
            return stage_dep_canonical_turn_key_.at(di);
        case Stage::RIVER:
        case Stage::SHOWDOWN:
            return stage_dep_canonical_river_key_.at(di);
        default:
            throw invalid_argument("RoundCards::getStateDepKey: invalid stage");
    }
}

uint64_t& RoundCards::getStateIndepKeyRef(Stage stage, int player_idx) {
    throwOnBadPlayer(player_idx);
    const int di = d_idx(player_idx);
    switch (stage) {
        case Stage::PREFLOP:
            return canonical_hands_preflop_key_.at(di);
        case Stage::FLOP:
            return stage_indep_canonical_flop_key_.at(di);
        case Stage::TURN:
            return stage_indep_canonical_turn_key_.at(di);
        case Stage::RIVER:
        case Stage::SHOWDOWN:
            return stage_indep_canonical_river_key_.at(di);
        default:
            throw invalid_argument("RoundCards::getStateIndepKeyRef: invalid stage");
    }
}

uint64_t& RoundCards::getStateDepKeyRef(Stage stage, int player_idx) {
    throwOnBadPlayer(player_idx);
    const int di = d_idx(player_idx);
    switch (stage) {
        case Stage::PREFLOP:
            return canonical_hands_preflop_key_.at(di);
        case Stage::FLOP:
            return stage_dep_canonical_flop_key_.at(di);
        case Stage::TURN:
            return stage_dep_canonical_turn_key_.at(di);
        case Stage::RIVER:
        case Stage::SHOWDOWN:
            return stage_dep_canonical_river_key_.at(di);
        default:
            throw invalid_argument("RoundCards::getStateDepKeyRef: invalid stage");
    }
}

const Hand& RoundCards::getPlayerHand(int player_idx) const {
    throwOnBadPlayer(player_idx);
    return player_hands_[d_idx(player_idx)];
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

array<uint8_t, 3> RoundCards::getFlop() const {
    return {community_cards_[0], community_cards_[1], community_cards_[2]};
}

uint8_t RoundCards::getTurn() const {
    return community_cards_[3];
}

uint8_t RoundCards::getRiver() const {
    return community_cards_[4];
}