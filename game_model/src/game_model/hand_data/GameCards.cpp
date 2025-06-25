#include "game_model/hand_data/GameCards.h"
#include "game_model/hand_data/HandData.h"
#include "game_model/hand_data/Card.h"

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#include "ompeval/EquityCalculator.h"
#include "ompeval/HandEvaluator.h"
#include "ompeval/Hand.h"
#pragma GCC diagnostic pop

#include <stdexcept>
#include <numeric>



ompeval::Hand getBoardOMPEvalFormat(const vector<int>& board) {
    ompeval::Hand ompeval_board(ompeval::Hand::empty());
    for (int card : board) {
        ompeval_board += ompeval::Hand(card);
    }
    return ompeval_board;
}

GameCards::GameCards(HandData* hand_data): 
    hand_data(hand_data) {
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
    // We need to create a static vector to return
    static vector<Hand> hands;
    hands.clear();
    for (const auto& player : hand_data->players) {
        hands.push_back(player.hand);
    }
    return hands;
}

vector<int> GameCards::getHandRanks() {
    vector<int> ranks(hand_data->n_players, 0);

    ompeval::Hand board = getBoardOMPEvalFormat(community_cards);

    for (int hand_i = 0; hand_i < hand_data->n_players; hand_i++) {
        const Hand& hand = hand_data->players[hand_i].hand; 
        if (hand_data->players[hand_i].folded) {
            ranks[hand_i] = -1;    
        } else if (hand[0] < 0 || hand[1] < 0) {
            ranks[hand_i] = -2;
        } else {
            ompeval::Hand fullhand = (
                board
                 + ompeval::Hand((unsigned)hand[0])
                 + ompeval::Hand((unsigned)hand[1])
            );

            ranks[hand_i] = ompeval::HandEvaluator().evaluate(fullhand);
        }
    }

    return ranks;
}


vector<double> GameCards::getEquity(const vector<int>& pot_players) {
    vector<ompeval::CardRange> ranges;
    for (const int& player_idx : pot_players) {
        ranges.push_back(
            ompeval::CardRange({toUInt8Hand(hand_data->players[player_idx].hand)})
        );
    }

    uint64_t card_mask = 0;
    for (int card : community_cards) {
        card_mask |= Card::cardIndexToBitMask(card);
    }

    ompeval::EquityCalculator calculator;
    bool success = calculator.start(ranges, card_mask, 0, true);
    if (!success) {
        throw runtime_error("Failed to start equity calculation");
    }

    calculator.wait();
    ompeval::EquityCalculator::Results results = \
        calculator.getResults();
    
    return vector<double>(results.equity, results.equity + pot_players.size());
}