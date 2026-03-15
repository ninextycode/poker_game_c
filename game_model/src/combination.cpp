#include "combination.h"
#include "ompeval/Constants.h"  // For HAND_CATEGORY_SHIFT and hand category constants
#include <stdexcept>
#include "hand_data/card.h"
#include <algorithm>
#include <array>


CombinationType Combination::ompEvalRankToCombinationType(int ompeval_rank) {
    if (ompeval_rank < 0) {
        return FOLDED;
    }
    
    unsigned category = ompeval_rank >> ompeval::HAND_CATEGORY_SHIFT;
    
    // Convert category number to string representation
    std::string categoryName;
    switch(category) {
        case 1: return HIGH_CARD;
        case 2: return PAIR;
        case 3: return TWO_PAIR;
        case 4: return THREE_OF_A_KIND;
        case 5: return STRAIGHT;
        case 6: return FLUSH;
        case 7: return FULL_HOUSE;
        case 8: return FOUR_OF_A_KIND;
        case 9: return STRAIGHT_FLUSH;
        default: throw std::invalid_argument(
            "Unknown hand category " + std::to_string(category)
        );
    }
}

Combination Combination::folded() {
    return Combination(FOLDED, {});
}

string Combination::combinationTypeToString(CombinationType type) {
    switch(type) {
        case FOLDED: return "Folded";
        case HIGH_CARD: return "High Card";
        case PAIR: return "Pair";
        case TWO_PAIR: return "Two Pair";
        case THREE_OF_A_KIND: return "Three of a Kind";
        case STRAIGHT: return "Straight";
        case FLUSH: return "Flush";
        case FULL_HOUSE: return "Full House";
        case FOUR_OF_A_KIND: return "Four of a Kind";
        case STRAIGHT_FLUSH: return "Straight Flush";
        case ROYAL_FLUSH: return "Royal Flush";
        default: throw std::invalid_argument(
            "Unknown combination type " + std::to_string(type)
        );
    }
}

Combination::operator string() const {
    string combination_s = Combination::combinationTypeToString(this->type);

    if (kickers.empty()) {
        return combination_s;
    }

    combination_s += " (";
    combination_s += Card::cardIndexToString(this->kickers[0]);
    for (size_t i = 1; i < this->kickers.size(); i++) {
        combination_s += " " + Card::cardIndexToString(this->kickers[i]);
    }
    combination_s += ")";

    return combination_s;
}

vector<Combination> Combination::calculateCombinations(
    const vector<uint8_t>& community_cards, const vector<Hand>& player_hands
) {
    vector<Combination> combinations;
    vector<uint8_t> all_cards;
    all_cards.reserve(community_cards.size() + 2);
    for (const Hand& hand : player_hands) {
        if (hand[0] == Card::NOT_SET) {
            throw runtime_error("All hands must have been dealt, but invalid hand value found");
        }
        all_cards.assign(community_cards.begin(), community_cards.end());
        all_cards.push_back(hand[0]);
        all_cards.push_back(hand[1]);
        combinations.push_back(calculateCombination(all_cards));
    }
    return combinations;
}

Combination Combination::calculateCombination(const vector<uint8_t>& cards) {
    if (cards.empty()) {
        return Combination(FOLDED, {});
    }

    // Rank is determined by dividing card index by 4
    // Suit is determined by the remainder of the division by 4

    // 1. Sort all cards in descending order by rank
    vector<uint8_t> sorted_cards = cards;
    std::sort(sorted_cards.begin(), sorted_cards.end(), std::greater<>());

    // 2. Group cards by suit (in descending order)
    array<vector<uint8_t>, 4> suit_groups;
    for (uint8_t card : sorted_cards) {
        int suit = card % 4;
        suit_groups[suit].push_back(card);
    }

    // 3. Count ranks and group by frequency (for pairs, sets, etc.)
    vector<int> rank_counts(13, 0);  // 13 ranks from 2 to Ace
    for (uint8_t card : sorted_cards) {
        int rank = card / 4;
        rank_counts[rank]++;
    }

    // Collect ranks that form pairs, trips, quads
    vector<int> pair_ranks, trip_ranks, quad_ranks;
    for (int i = 12; i >= 0; i--) {  // Start from Ace (highest rank)
        if (rank_counts[i] == 2) pair_ranks.push_back(i);
        else if (rank_counts[i] == 3) trip_ranks.push_back(i);
        else if (rank_counts[i] == 4) quad_ranks.push_back(i);
    }

    // 4. Check for straight flush
    for (auto& suit_group : suit_groups) {
        if (suit_group.size() >= 5) {
            vector<uint8_t> straight_flush_cards = findStraight(suit_group);
            if (!straight_flush_cards.empty()) {
                if (straight_flush_cards[0] / 4 == 12) {  // Ace high
                    return Combination(ROYAL_FLUSH, straight_flush_cards);
                }
                return Combination(STRAIGHT_FLUSH, straight_flush_cards);
            }
        }
    }

    // 5. Check for four of a kind
    if (!quad_ranks.empty()) {
        vector<uint8_t> kickers;
        // Add all cards of the quad
        for (uint8_t card : sorted_cards) {
            if (card / 4 == quad_ranks[0]) {
                kickers.push_back(card);
            }
        }
        // Add the highest remaining card as a kicker
        for (uint8_t card : sorted_cards) {
            if (card / 4 != quad_ranks[0]) {
                kickers.push_back(card);
                break;
            }
        }
        return Combination(FOUR_OF_A_KIND, kickers);
    }

    // 6. Check for full house
    if ((!trip_ranks.empty() && !pair_ranks.empty()) || trip_ranks.size() >= 2) {
        vector<uint8_t> kickers;
        // Add trips
        for (uint8_t card : sorted_cards) {
            if (card / 4 == trip_ranks[0]) {
                kickers.push_back(card);
            }
        }
        // Add second-best trips or pair
        int second_kicker_rank = trip_ranks.size() > 1 ? max(pair_ranks[0], trip_ranks[1]) : pair_ranks[0];
        // Use the highest pair
        for (uint8_t card : sorted_cards) {
            if (card / 4 == second_kicker_rank) {
                kickers.push_back(card);
                if (kickers.size() == 5) break;
            }
        }
        return Combination(FULL_HOUSE, kickers);
    }

    // 7. Check for flush
    for (auto& suit_group : suit_groups) {
        if (suit_group.size() >= 5) {
            vector<uint8_t> kickers(suit_group.begin(), suit_group.begin() + 5);
            return Combination(FLUSH, kickers);
        }
    }

    // 8. Check for straight
    vector<uint8_t> straight_cards = findStraight(sorted_cards);
    if (!straight_cards.empty()) {
        return Combination(STRAIGHT, straight_cards);
    }

    // 9. Check for three of a kind
    if (!trip_ranks.empty()) {
        vector<uint8_t> kickers;
        // Add trips
        for (uint8_t card : sorted_cards) {
            if (card / 4 == trip_ranks[0]) {
                kickers.push_back(card);
            }
        }
        // Add highest two remaining cards
        for (uint8_t card : sorted_cards) {
            if (card / 4 != trip_ranks[0]) {
                kickers.push_back(card);
                if (kickers.size() == 5) break;
            }
        }
        return Combination(THREE_OF_A_KIND, kickers);
    }

    // 10. Check for two pair
    if (pair_ranks.size() >= 2) {
        vector<uint8_t> kickers;
        // Add first pair
        for (uint8_t card : sorted_cards) {
            if (card / 4 == pair_ranks[0]) {
                kickers.push_back(card);
            }
        }
        // Add second pair
        for (uint8_t card : sorted_cards) {
            if (card / 4 == pair_ranks[1]) {
                kickers.push_back(card);
            }
        }
        // Add highest remaining card
        for (uint8_t card : sorted_cards) {
            if (card / 4 != pair_ranks[0] && card / 4 != pair_ranks[1]) {
                kickers.push_back(card);
                break;
            }
        }
        return Combination(TWO_PAIR, kickers);
    }

    // 11. Check for one pair
    if (!pair_ranks.empty()) {
        vector<uint8_t> kickers;
        // Add pair
        for (uint8_t card : sorted_cards) {
            if (card / 4 == pair_ranks[0]) {
                kickers.push_back(card);
            }
        }
        // Add highest three remaining cards
        for (uint8_t card : sorted_cards) {
            if (card / 4 != pair_ranks[0]) {
                kickers.push_back(card);
                if (kickers.size() == 5) break;
            }
        }
        return Combination(PAIR, kickers);
    }

    // 12. High card
    vector<uint8_t> kickers(
        sorted_cards.begin(),
        sorted_cards.begin() + min(size_t(5), sorted_cards.size())
    );
    return Combination(HIGH_CARD, kickers);
}


vector<uint8_t> Combination::findStraight(const vector<uint8_t>& sorted_cards) {
    // The function returns the cards that make up highest straight found in the sorted cards
    // If no straight is found, an empty vector is returned
    // Cards must sorted in a descending order

    if (sorted_cards.size() < 5) {
        return {};
    }

    vector<uint8_t> straight_cards;
    straight_cards.push_back(sorted_cards[0]);

    // Loop through cards to count consecutive ranks (ignoring duplicates)
    for (size_t i = 1; i < sorted_cards.size(); i++) {
        int currentRank = sorted_cards[i] / 4;
        int previousRank = straight_cards.back() / 4;

        // Skip cards of the same rank
        if (currentRank == previousRank) {
            continue;
        }

        // If the ranks are consecutive, extend the straight
        if (currentRank == previousRank - 1) {
            straight_cards.push_back(sorted_cards[i]);
            if (straight_cards.size() >= 5) {
                return straight_cards;
            }
        } else {
            // Start a new straight
            straight_cards.clear();
            straight_cards.push_back(sorted_cards[i]);
        }
    }

    // Check for low Ace
    if (
        straight_cards.size() == 4 &&
        straight_cards.back() / 4 == 0 &&
        sorted_cards[0] / 4 == 12  // Ace
    ) {
        straight_cards.push_back(sorted_cards[0]);
        return straight_cards;
    }

    return {};
}


Combination::Combination(CombinationType type, const vector<uint8_t>& kickers)
    : type(type), kickers(kickers) {
}

const vector<uint8_t>& Combination::getKickers() const {
    return kickers;
}

CombinationType Combination::getType() {
    return type;
}