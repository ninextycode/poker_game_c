#include "hand_data/game_cards.h"
#include "hand_data/hand_data.h"
#include "hand_data/card.h"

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

GameCards::GameCards(HandData* hand_data_): 
    hand_data_(hand_data_),
    community_cards_()
{
}



void GameCards::dealPlayerHands(const vector<Hand>& hands) {
    for (size_t i = 0; i < hands.size(); i++) {
        dealPlayerHand(i, hands[i]);
    }
}

void GameCards::dealPlayerHand(int player_idx, const Hand& hand) {
    // check if the hand wasn't dealt before to avoid double counting
    auto& hand_ref = hand_data_->players_[player_idx].hand;
    if (hand_ref[0] == -1) { n_hands_dealt_ += 1; }
    hand_ref = hand;
}


bool GameCards::allHandsDealt() const {
    return n_hands_dealt_ >= hand_data_->n_players_;
}

void GameCards::setFlop(int card1, int card2, int card3) {
    community_cards_ = {card1, card2, card3};
}

void GameCards::setTurn(int card) {
    community_cards_.push_back(card);
}

void GameCards::setRiver(int card) {
    community_cards_.push_back(card);
}

array<int, 3> GameCards::getFlop() const {
    if (community_cards_.size() < 3) {
        throw out_of_range("Flop not yet set");
    }
    return {community_cards_[0], community_cards_[1], community_cards_[2]};
}

int GameCards::getTurn() const {
    if (community_cards_.size() < 4) {
        throw logic_error("Turn not yet set");
    }
    return community_cards_[3];
}

int GameCards::getRiver() const {
    if (community_cards_.size() < 5) {
        throw out_of_range("River not yet set");
    }
    return community_cards_[4];
}

const vector<int>& GameCards::getCommunityCards() const{
    return community_cards_;
}

const vector<Hand>& GameCards::getHands() const {
    // We need to create a static vector to return
    static vector<Hand> hands;
    hands.clear();
    for (const auto& player : hand_data_->players_) {
        hands.push_back(player.hand);
    }
    return hands;
}

vector<int> GameCards::getHandRanks() {
    vector<int> ranks(hand_data_->n_players_, 0);

    ompeval::Hand board = getBoardOMPEvalFormat(community_cards_);

    for (int hand_i = 0; hand_i < hand_data_->n_players_; hand_i++) {
        const Hand& hand = hand_data_->players_[hand_i].hand; 
        if (hand_data_->players_[hand_i].folded) {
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


vector<double> GameCards::getEquity(const vector<int>& pot_players) const {
    vector<ompeval::CardRange> ranges;
    for (const int& player_idx : pot_players) {
        const Hand& h = hand_data_->players_[player_idx].hand;
        const vector<array<uint8_t, 2>> combos{h.toArray()};
        ranges.emplace_back(combos);
    }

    uint64_t card_mask = 0;
    for (uint8_t card : community_cards_) {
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