#include "game_model/round_view/cards_view.h"
#include "game_model/hand_data/card.h"

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#include "ompeval/EquityCalculator.h"
#include "ompeval/HandEvaluator.h"
#include "ompeval/Hand.h"
#pragma GCC diagnostic pop

#include <stdexcept>


namespace {
ompeval::Hand getBoardOMPEvalFormat(const std::vector<int>& board) {
    ompeval::Hand ompeval_board(ompeval::Hand::empty());
    for (int card : board) {
        ompeval_board += ompeval::Hand(card);
    }
    return ompeval_board;
}
}

CardsView::CardsView(RoundData& round_data)
    : round_data_(&round_data) {
}

void CardsView::bind(RoundData& round_data) {
    round_data_ = &round_data;
}

void CardsView::dealPlayerHands(const std::vector<Hand>& hands) {
    for (size_t i = 0; i < hands.size(); i++) {
        dealPlayerHand(static_cast<int>(i), hands[i]);
    }
}

void CardsView::dealPlayerHand(int player_idx, const Hand& hand) {
    auto& hand_ref = round_data_->players_[player_idx].hand;
    if (hand_ref[0] == -1) {
        round_data_->n_hands_dealt_ += 1;
    }
    hand_ref = hand;
}

bool CardsView::allHandsDealt() const {
    return round_data_->n_hands_dealt_ >= round_data_->n_players_;
}

void CardsView::setFlop(int card1, int card2, int card3) {
    round_data_->community_cards_ = {card1, card2, card3};
}

void CardsView::setTurn(int card) {
    round_data_->community_cards_.push_back(card);
}

void CardsView::setRiver(int card) {
    round_data_->community_cards_.push_back(card);
}

std::array<int, 3> CardsView::getFlop() const {
    if (round_data_->community_cards_.size() < 3) {
        throw std::out_of_range("Flop not yet set");
    }
    return {
        round_data_->community_cards_[0],
        round_data_->community_cards_[1],
        round_data_->community_cards_[2]
    };
}

int CardsView::getTurn() const {
    if (round_data_->community_cards_.size() < 4) {
        throw std::logic_error("Turn not yet set");
    }
    return round_data_->community_cards_[3];
}

int CardsView::getRiver() const {
    if (round_data_->community_cards_.size() < 5) {
        throw std::out_of_range("River not yet set");
    }
    return round_data_->community_cards_[4];
}

const std::vector<int>& CardsView::getCommunityCards() const {
    return round_data_->community_cards_;
}

const std::vector<Hand>& CardsView::getHands() const {
    static std::vector<Hand> hands;
    hands.clear();
    for (const auto& player : round_data_->players_) {
        hands.push_back(player.hand);
    }
    return hands;
}

std::vector<int> CardsView::getHandRanks() {
    std::vector<int> ranks(round_data_->n_players_, 0);

    ompeval::Hand board = getBoardOMPEvalFormat(round_data_->community_cards_);

    for (int hand_i = 0; hand_i < round_data_->n_players_; hand_i++) {
        const Hand& hand = round_data_->players_[hand_i].hand;
        if (round_data_->players_[hand_i].folded) {
            ranks[hand_i] = -1;
        } else if (hand[0] < 0 || hand[1] < 0) {
            ranks[hand_i] = -2;
        } else {
            ompeval::Hand fullhand = (
                board
                + ompeval::Hand(static_cast<unsigned>(hand[0]))
                + ompeval::Hand(static_cast<unsigned>(hand[1]))
            );
            ranks[hand_i] = ompeval::HandEvaluator().evaluate(fullhand);
        }
    }

    return ranks;
}

std::vector<double> CardsView::getEquity(const std::vector<int>& pot_players) const {
    if (pot_players.size() == 0) {
        throw std::invalid_argument("No players in pot");
    } else if (pot_players.size() == 1) {
        return {1.0};
    }


    ompeval::EquityCalculator calculator;
    std::vector<ompeval::CardRange> ranges;

    for (int player_idx : pot_players) {
        ranges.push_back(
            ompeval::CardRange({toUInt8Hand(round_data_->players_[player_idx].hand)})
        );
    }

    uint64_t card_mask = 0;
    for (int card : round_data_->community_cards_) {
        card_mask |= Card::cardIndexToBitMask(card);
    }

    bool success = calculator.start(ranges, card_mask, 0, true);
    if (!success) {
        throw std::runtime_error("Failed to start equity calculation");
    }

    calculator.wait();
    ompeval::EquityCalculator::Results results = calculator.getResults();

    return std::vector<double>(results.equity, results.equity + pot_players.size());
}
