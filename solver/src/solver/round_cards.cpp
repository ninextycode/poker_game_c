#include "solver/round_cards.h"
#include "round_view/canonical_form_cards.h"


RoundCards::RoundCards(int n_players) : 
    n_players_(n_players)
{}

void RoundCards::updateCards(
    const vector<Hand>& hands,
    const array<uint8_t, 5>& community_cards
) {
    if (hands.size() != n_players_) {
        throw invalid_argument(
            "Number of cards " + to_string(hands.size()) + " " +
            "must be equal to the number of players " + to_string(n_players_)
        );
    }

    player_hands_ = hands;
    community_cards_ = community_cards;

    for (Stage stage = Stage::PREFLOP; stage <= Stage::RIVER; stage = Stage(stage + 1)) {
        canonical_cards_map_[stage] = vector<vector<uint8_t>>(n_players_);
        for (int player_idx = 0; player_idx < n_players_; player_idx++) {
            canonical_cards_map_[stage][player_idx] = 
                CanonicalFormCards::cardsToCanonicalForm(getCards(stage, player_idx));
        }
    }
}

vector<uint8_t> RoundCards::getCards(Stage stage, int player_idx) const {
    vector<uint8_t> cards;
    array<uint8_t, 2> player_hand = player_hands_[player_idx];
    vector<uint8_t> community_cards = getCommunityCards(stage);
    cards.insert(cards.end(), player_hand.begin(), player_hand.end());
    cards.insert(cards.end(), community_cards.begin(), community_cards.end());
    return cards;
}

const vector<uint8_t>& RoundCards::getCanonicalFormCards(Stage stage, int player_idx) const {
    return canonical_cards_map_.at(stage)[player_idx];
}

const array<uint8_t, 2>& RoundCards::getPlayerHand(int player_idx) const {
    return player_hands_[player_idx];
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
