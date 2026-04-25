#include "solver/round_cards/round_cards.h"
#include "hand_data/card.h"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <vector>

using namespace std;

RoundCards::RoundCards(int n_players, vector<int> dead_players)
 : alive_idx_(n_players, std::move(dead_players)),
    per_alive_(),
    community_cards_(5, Card::NOT_SET)
{
    per_alive_.resize(alive_idx_.nAlive());
}

int RoundCards::getNumberOfPlayers() const { 
    return alive_idx_.nPlayers(); 
}

const vector<int>& RoundCards::getDeadPlayers() const { 
    return alive_idx_.deadPlayers(); 
}

const vector<int>& RoundCards::getAlivePlayers() const { 
    return alive_idx_.alivePlayers(); 
}

bool RoundCards::isPlayerDead(int player_idx) const { 
    return alive_idx_.isDead(player_idx); 
}

bool RoundCards::isPlayerAlive(int player_idx) const { 
    return alive_idx_.isAlive(player_idx); 
}

const vector<bool>& RoundCards::getPlayerAliveMask() const { 
    return alive_idx_.aliveMask(); 
}

void RoundCards::throwOnBadPlayer(int player_idx) const {
    if (player_idx < 0 || player_idx >= alive_idx_.nPlayers()) {
        throw invalid_argument("RoundCards: player_idx out of range");
    }
    if (!alive_idx_.isAlive(player_idx)) {
        throw invalid_argument("RoundCards: dead player has no hole cards");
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
    for (int player_idx : alive_idx_.alivePlayers()) {
        if (!isHandSet(player_idx)) { return false; }
    }
    return true;
}

bool RoundCards::isHandSet(int player_idx) const {
    if (!alive_idx_.isAlive(player_idx)) {
        return false;
    }
    const Hand& h = per_alive_[alive_idx_.aIdx(player_idx)].getHand();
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
    if (!alive_idx_.isAlive(player_idx)) {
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
    community_cards_.assign(5, Card::NOT_SET);
    for (PlayerRoundCards& slot : per_alive_) {
        slot.reset();
    }
}

void RoundCards::setAliveHands(const vector<Hand>& hands) {
    if (hands.size() != alive_idx_.alivePlayers().size()) {
        throw invalid_argument("RoundCards::setHands: hands must have the same number of alive players");
    }
    for (size_t i = 0; i < alive_idx_.alivePlayers().size(); ++i) {
        setHand(alive_idx_.alivePlayers()[i], hands[i]);
    }
}

void RoundCards::setHand(int player_idx, const Hand& hand) {
    throwOnBadPlayer(player_idx);

    per_alive_[alive_idx_.aIdx(player_idx)].setHand(hand);
    assertNoDuplicateCards();
}

void RoundCards::setFlop(const array<uint8_t, 3>& flop, bool keep_next_stages) {
    copy(flop.begin(), flop.end(), community_cards_.begin());
    if (!keep_next_stages) {
        community_cards_[3] = Card::NOT_SET;
        community_cards_[4] = Card::NOT_SET;
    }
    assertNoDuplicateCards();
    for (PlayerRoundCards& slot : per_alive_) {
        slot.setFlop(flop, keep_next_stages);
    }
}

void RoundCards::setTurn(uint8_t turn, bool keep_next_stages) {
    community_cards_[3] = turn;
    if (!keep_next_stages) {
        community_cards_[4] = Card::NOT_SET;
    }
    assertNoDuplicateCards();
    for (PlayerRoundCards& slot : per_alive_) {
        slot.setTurn(turn, keep_next_stages);
    }
}

void RoundCards::setRiver(uint8_t river) {
    community_cards_[4] = river;
    assertNoDuplicateCards();
    for (PlayerRoundCards& slot : per_alive_) {
        slot.setRiver(river);
    }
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

    for (const PlayerRoundCards& slot : per_alive_) {
        const Hand& h = slot.getHand();
        markDead(h[0]);
        markDead(h[1]);
    }
    for (int i = 0; i < 5; ++i) {
        markDead(community_cards_[i]);
    }
}

void RoundCards::updateCards(
    const vector<Hand>& hands,
    const vector<uint8_t>& community_cards
) {
    if (community_cards.size() != 5) {
        throw invalid_argument("RoundCards::updateCards: community_cards must have size 5");
    }

    community_cards_.assign(community_cards.begin(), community_cards.end());

    for (int i = 0; i < alive_idx_.nAlive(); ++i) {
        PlayerRoundCards& slot = per_alive_[i];
        slot.updateCards(hands[i], community_cards_);
    }

    assertNoDuplicateCards();
}

vector<uint8_t> RoundCards::getCards(Stage stage, int player_idx) const {
    throwOnBadPlayer(player_idx);
    vector<uint8_t> cards;
    const Hand& player_hand = per_alive_[alive_idx_.aIdx(player_idx)].getHand();
    vector<uint8_t> board = getCommunityCards(stage);
    cards.insert(cards.end(), player_hand.begin(), player_hand.end());
    cards.insert(cards.end(), board.begin(), board.end());
    return cards;
}

const vector<uint8_t>& RoundCards::getStageIndepCanonicalCards(Stage stage, int player_idx) const {
    throwOnBadPlayer(player_idx);
    return per_alive_.at(alive_idx_.aIdx(player_idx)).getStageIndepCanonicalCards(stage);
}

const vector<uint8_t>& RoundCards::getStageDepCanonicalCards(Stage stage, int player_idx) const {
    throwOnBadPlayer(player_idx);
    return per_alive_.at(alive_idx_.aIdx(player_idx)).getStageDepCanonicalCards(stage);
}

uint64_t RoundCards::getStateIndepId(Stage stage, int player_idx) const {
    throwOnBadPlayer(player_idx);
    return per_alive_.at(alive_idx_.aIdx(player_idx)).getStateIndepId(stage);
}

uint64_t RoundCards::getStateDepId(Stage stage, int player_idx) const {
    throwOnBadPlayer(player_idx);
    return per_alive_.at(alive_idx_.aIdx(player_idx)).getStateDepId(stage);
}

const Hand& RoundCards::getPlayerHand(int player_idx) const {
    throwOnBadPlayer(player_idx);
    return per_alive_[alive_idx_.aIdx(player_idx)].getHand();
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

const vector<uint8_t>& RoundCards::getCommunityCards() const {
    return community_cards_;
}

vector<uint8_t> RoundCards::getFlop() const {
    return {community_cards_[0], community_cards_[1], community_cards_[2]};
}

uint8_t RoundCards::getTurn() const {
    return community_cards_[3];
}

uint8_t RoundCards::getRiver() const {
    return community_cards_[4];
}
