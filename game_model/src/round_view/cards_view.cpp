#include "round_view/cards_view.h"
#include "hand_data/card.h"

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#include "ompeval/EquityCalculator.h"
#include "ompeval/HandEvaluator.h"
#include "ompeval/Hand.h"
#pragma GCC diagnostic pop

#include <stdexcept>


namespace {
ompeval::Hand getBoardOMPEvalFormat(const std::vector<uint8_t>& board) {
    ompeval::Hand ompeval_board(ompeval::Hand::empty());
    for (uint8_t card : board) {
        ompeval_board += ompeval::Hand(card);
    }
    return ompeval_board;
}
}

CardsView::CardsView(RoundData& round_data)
    : AbstractRoundDataView(round_data) {
}

void CardsView::dealPlayerHands(const std::vector<Hand>& hands) {
    for (size_t i = 0; i < hands.size(); i++) {
        dealPlayerHand(static_cast<int>(i), hands[i]);
    }
}

void CardsView::dealPlayerHand(int player_idx, const Hand& hand) {

    Hand& hand_ref = data_ref().players_data_.hand[player_idx];
    if (hand_ref[0] == Card::NOT_SET) {
        data_ref().n_hands_dealt_ += 1;
    }

    hand_ref = hand;

    // keep hand sorted 
    if (hand_ref[0] > hand_ref[1]) {
        swap(hand_ref[0], hand_ref[1]);
    }
}

bool CardsView::allHandsDealt() const {
    return data_ref().n_hands_dealt_ >= data_ref().n_players_;
}

void CardsView::setFlop(uint8_t card1, uint8_t card2, uint8_t card3) {
    vector<uint8_t> cards = {card1, card2, card3};
    sort(cards.begin(), cards.end());
    data_ref().community_cards_ = std::move(cards);
}

void CardsView::setTurn(uint8_t card) {
    data_ref().community_cards_.push_back(card);
}

void CardsView::setRiver(uint8_t card) {
    data_ref().community_cards_.push_back(card);
}

std::array<uint8_t, 3> CardsView::getFlop() const {
    if (data_ref().community_cards_.size() < 3) {
        throw std::out_of_range("Flop not yet set");
    }
    return {
        data_ref().community_cards_[0],
        data_ref().community_cards_[1],
        data_ref().community_cards_[2]
    };
}

uint8_t CardsView::getTurn() const {
    if (data_ref().community_cards_.size() < 4) {
        throw std::logic_error("Turn not yet set");
    }
    return data_ref().community_cards_[3];
}

uint8_t CardsView::getRiver() const {
    if (data_ref().community_cards_.size() < 5) {
        throw std::out_of_range("River not yet set");
    }
    return data_ref().community_cards_[4];
}

const std::vector<uint8_t>& CardsView::getCommunityCards() const {
    return data_ref().community_cards_;
}

const std::vector<Hand>& CardsView::getHands() const {
    static std::vector<Hand> hands;
    hands.clear();
    hands = data_ref().players_data_.hand;
    return hands;
}

std::vector<int> CardsView::getHandRanks() {
    std::vector<int> ranks(data_ref().n_players_, 0);

    ompeval::Hand board = getBoardOMPEvalFormat(data_ref().community_cards_);

    for (int hand_i = 0; hand_i < data_ref().n_players_; hand_i++) {
        const Hand& hand = data_ref().players_data_.hand[hand_i];
        if (data_ref().players_data_.folded[hand_i]) {
            ranks[hand_i] = -1;
        } else if (hand[0] == Card::NOT_SET || hand[1] == Card::NOT_SET) {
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
        const Hand& h = data_ref().players_data_.hand[player_idx];
        const vector<array<uint8_t, 2>> combos{h.toArray()};
        ranges.emplace_back(combos);
    }

    uint64_t card_mask = 0;
    for (uint8_t card : data_ref().community_cards_) {
        card_mask |= Card::cardIndexToBitMask(static_cast<int>(card));
    }

    bool success = calculator.start(ranges, card_mask, 0, true);
    if (!success) {
        throw std::runtime_error(
            "CardsView::getEquity: Failed to start equity calculation"
        );
    }

    calculator.wait();
    ompeval::EquityCalculator::Results results = calculator.getResults();

    return std::vector<double>(results.equity, results.equity + pot_players.size());
}
