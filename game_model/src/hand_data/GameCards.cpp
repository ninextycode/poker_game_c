#include "game_model/hand_data/GameCards.h"
#include "game_model/hand_data/HandData.h"

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#include "ompeval/HandEvaluator.h"
#include "ompeval/Hand.h"
#pragma GCC diagnostic pop

#include <stdexcept>


GameCards::GameCards(HandData* hand_data): 
    hand_data(hand_data),
    player_hands(hand_data->n_players) {
    for (int i = 0; i < hand_data->n_players; i++) {
        player_hands[i][0] = -1;
        player_hands[i][1] = -1;
    }
}

void GameCards::setPlayerHand(int player_idx, Hand hand) {
    player_hands[player_idx] = hand;
}

void GameCards::foldPlayerHand(int player_idx) {
    player_hands[player_idx] = {-1, -1};
}

Hand GameCards::getPlayerHand(int player_idx) const {
    return player_hands[player_idx];
}

void GameCards::setFlop(int card1, int card2, int card3) {
    community_cards = {card1, card2, card3};
}

void GameCards::setTurn(int card) {
    community_cards.push_back(card);
}

void GameCards::setRiver(int card) {
    community_cards.push_back(card);
}

array<int, 3> GameCards::getFlop() {
    if (community_cards.size() < 3) {
        throw out_of_range("Flop not yet set");
    }
    return {community_cards[0], community_cards[1], community_cards[2]};
}

int GameCards::getTurn() {
    if (community_cards.size() < 4) {
        throw logic_error("Turn not yet set");
    }
    return community_cards[3];
}

int GameCards::getRiver() {
    if (community_cards.size() < 5) {
        throw out_of_range("River not yet set");
    }
    return community_cards[4];
}

const vector<int>& GameCards::getCommunityCards() const{
    return community_cards;
}

const vector<Hand>& GameCards::getHands() const {
    return player_hands;
}


#include "game_model/Combination.h"
#include <iostream>
vector<int> GameCards::getHandRanks() {
    vector<int> ranks(player_hands.size(), 0);

    ompeval::Hand board(ompeval::Hand::empty());

    for (size_t comm_i = 0; comm_i < community_cards.size(); comm_i++) {
        int card = community_cards[comm_i];
        board += ompeval::Hand(card);
    }

    for (size_t hand_i = 0; hand_i < player_hands.size(); hand_i++) {
        const Hand& hand = player_hands[hand_i]; 
        if (hand_data->player_folded[hand_i]) {
            ranks[hand_i] = -1;    
        } else if (hand[0] < 0 || hand[1] < 0) {
            ranks[hand_i] = -2;
        } else {
            ompeval::Hand fullhand = (
                board + ompeval::Hand((unsigned)hand[0]) + ompeval::Hand((unsigned)hand[1])
            );

            ranks[hand_i] = ompeval::HandEvaluator().evaluate(fullhand);
        }
    }

    return ranks;
}
