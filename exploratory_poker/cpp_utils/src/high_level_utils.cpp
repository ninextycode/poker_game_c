#include "high_level_utils.h"
#include "ompeval/EquityCalculator.h"
#include "ompeval/Hand.h"  
#include "ompeval/HandEvaluator.h"
#include "ompeval/CardRange.h"
#include <array>
#include <algorithm>
#include "ompeval_to_ordinal.h"
#include <functional>
#include <stdexcept>

#include <iostream>
using namespace std;


namespace utils {

void flagBurnedCards(vector<bool>& dead, const vector<uint8_t>& burned) {
    for (uint8_t c : burned) {
        if (c >= 52) {
            throw runtime_error("invalid card in burned vector");
        }
        if (dead[c]) {
            throw runtime_error(ompeval::CardRange::getCardString(c) + " used twice");
        }
        dead[c] = true;
    }
}


void generateCombinations(
    vector<vector<uint8_t>>& combinations,
    size_t n_cards_needed,
    const vector<bool>& burned_cards_mask,
    const vector<uint8_t>& card_deck,
    size_t start_idx,
    vector<uint8_t> current_combination
) {
    if (n_cards_needed == 0) {
        combinations.push_back(current_combination);
        return;
    }
    
    // Try each card from start_idx to the end
    // Card deck needs to still have n_cards_needed cards available
    // this check also guards against size_t underflow in the loop
    if (n_cards_needed > card_deck.size() - start_idx) {
        return;
    }
    for (size_t i = start_idx; i < card_deck.size() - (n_cards_needed - 1); i++) {
        if (burned_cards_mask.size() > i && burned_cards_mask[i]) { continue; }
        current_combination.push_back(card_deck[i]);
        generateCombinations(
            combinations,
            n_cards_needed - 1,
            burned_cards_mask,
            card_deck,
            i + 1,
            current_combination
        );
        current_combination.pop_back();
    }
}


CombinationDist computeHandIdDistribution(
    const vector<uint8_t>& hero,
    const vector<uint8_t>& board,
    const vector<uint8_t>& burned
) {
    // Build dead card boolean array from hero mask and explicit board/burned ids
    vector<bool> dead(52, false);

    flagBurnedCards(dead, hero);
    flagBurnedCards(dead, board);
    flagBurnedCards(dead, burned);
    size_t n_extra_cards = max(5 - (int) board.size(), 0);

    CombinationDist dist;
    ompeval::HandEvaluator hand_eval; 
    // this is the right way to initialise the hand
    // creating it from the hero's pair breaks flush evaluation
    ompeval::Hand base_hand = ompeval::Hand::empty();

    for (uint8_t c : hero) {
        base_hand += ompeval::Hand(c);
    }
    for (uint8_t c : board) {
        base_hand += ompeval::Hand(c);
    }

    // Start the recursion with an empty combination
    vector<vector<uint8_t>> extra_card_combinations;
    generateCombinations(
        extra_card_combinations,
        n_extra_cards,
        dead
    );

    for (size_t comb_idx = 0; comb_idx < extra_card_combinations.size(); ++comb_idx) {
        const vector<uint8_t>& extra_cards = extra_card_combinations[comb_idx];
        ompeval::Hand full_hand = base_hand;
        for (uint8_t c : extra_cards) {
            full_hand += ompeval::Hand(c);
        }
        uint16_t hand_value = hand_eval.evaluate(full_hand);
        uint16_t hand_id = OmpevToOrdMapper::getOrdValue(hand_value);
        ++dist.counts[hand_id];
    }

    dist.removeZeros();
    return dist;
}


vector<double> computeHandEquityDistribution(
    const vector<uint8_t>& hero,
    const vector<uint8_t>& board,
    const vector<uint8_t>& burned
) {
    vector<bool> dead(52, false);

    flagBurnedCards(dead, hero);
    flagBurnedCards(dead, board);
    flagBurnedCards(dead, burned);

    vector<vector<uint8_t>> future_board_combinations;
    
    generateCombinations(
        future_board_combinations,
        5 - board.size(),
        dead
    );

    ompeval::HandEvaluator hand_eval;
    vector<double> river_equity_distribution;

    // (combining two hands that both started from empty() corrupts suit counters)   
    ompeval::Hand base_hero_hand = ompeval::Hand::empty();
    for (uint8_t c : hero) { base_hero_hand += ompeval::Hand(c); }
    for (uint8_t c : board) { base_hero_hand += ompeval::Hand(c); }
    
    ompeval::Hand base_board_hand = ompeval::Hand::empty();
    for (uint8_t c : board) { base_board_hand += ompeval::Hand(c); }

    for (size_t comb_idx = 0; comb_idx < future_board_combinations.size(); ++comb_idx) {
        const vector<uint8_t>& future_board = future_board_combinations[comb_idx];
        
        ompeval::Hand full_hero_hand = base_hero_hand;
        for (uint8_t c : future_board) { full_hero_hand += ompeval::Hand(c); }
        
        ompeval::Hand full_board_hand = base_board_hand;
        for (uint8_t c : future_board) { full_board_hand += ompeval::Hand(c); }

        uint16_t hero_hand_value = hand_eval.evaluate(full_hero_hand);
        
        vector<bool> dead_for_opponent = dead;
        flagBurnedCards(dead_for_opponent, future_board);

        vector<vector<uint8_t>> opponent_hands;

        generateCombinations(
            opponent_hands,
            2,
            dead_for_opponent
        );

        double n_hero_wins = 0;
        double n_ties = 0;
        double n_total = 0;

        for (size_t opp_idx = 0; opp_idx < opponent_hands.size(); ++opp_idx) {
            const vector<uint8_t>& opponent_hand = opponent_hands[opp_idx];
            ompeval::Hand full_opponent_hand = full_board_hand;
            for (uint8_t c : opponent_hand) {
                full_opponent_hand += ompeval::Hand(c);
            }

            uint16_t opponent_hand_value = hand_eval.evaluate(full_opponent_hand);
            if (hero_hand_value > opponent_hand_value) {
                ++n_hero_wins;
            } else if (hero_hand_value < opponent_hand_value) {
                // ++n_opponent_wins;
            } else {
                ++n_ties;
            }
            ++n_total;
        }

        double hero_equity = (n_hero_wins + n_ties / 2) / n_total;
        river_equity_distribution.push_back(hero_equity);
    }

    sort(river_equity_distribution.begin(), river_equity_distribution.end());
    return river_equity_distribution;
}


vector<double> computeHandEquityDistributionV2(
    const vector<uint8_t>& hero,
    const vector<uint8_t>& board,
    const vector<uint8_t>& burned
) {
    vector<bool> dead(52, false);

    flagBurnedCards(dead, hero);
    flagBurnedCards(dead, board);
    flagBurnedCards(dead, burned);

    vector<vector<uint8_t>> future_board_combinations;
    
    generateCombinations(
        future_board_combinations,
        5 - board.size(),
        dead
    );

    ompeval::Hand base_hand = ompeval::Hand::empty();

    for (uint8_t c : hero) { base_hand += ompeval::Hand(c); }
    for (uint8_t c : board) { base_hand += ompeval::Hand(c); }

    ompeval::EquityCalculator equity_calculator;
    vector<double> river_equity_distribution;

    ompeval::CardRange hero_range({array<uint8_t, 2>{hero[0], hero[1]}});
    ompeval::CardRange opp_range("random");

    for (size_t comb_idx = 0; comb_idx < future_board_combinations.size(); ++comb_idx) {
        const vector<uint8_t>& future_board = future_board_combinations[comb_idx];
        vector<uint8_t> full_board = board;
        full_board.insert(full_board.end(), future_board.begin(), future_board.end());

        bool enumerate_all = true;
        uint64_t board_cards = ompeval::EquityCalculator::cardsToBitMask(full_board);
        uint64_t dead_cards = ompeval::EquityCalculator::cardsToBitMask(burned);
        equity_calculator.start(
            {hero_range, opp_range},
            board_cards,
            dead_cards,
            enumerate_all
        );
        equity_calculator.wait();
        ompeval::EquityCalculator::Results results = equity_calculator.getResults();
        river_equity_distribution.push_back(results.equity[0]);
    }

    sort(river_equity_distribution.begin(), river_equity_distribution.end());
    return river_equity_distribution;
}


vector<double> computeHandEquityVsClusters(
    const vector<uint8_t>& hero,
    const vector<ompeval::CardRange>& cluster_ranges,
    const array<uint8_t, 5>& board
) {
    uint64_t board_mask = 0;
    for (uint8_t c : board) { board_mask |= ompeval::EquityCalculator::cardIdxToBitMask(c); }
    
    uint64_t hero_hand_mask = 0;
    for (uint8_t c : hero) { hero_hand_mask |= ompeval::EquityCalculator::cardIdxToBitMask(c); }

    vector<double> equity_vs_clusters;

    ompeval::Hand hero_hand = ompeval::Hand::empty();
    for (uint8_t c : hero) { hero_hand += ompeval::Hand(c); }
    for (uint8_t c : board) { hero_hand += ompeval::Hand(c); }

    ompeval::HandEvaluator hand_eval;

    uint16_t hero_hand_value = hand_eval.evaluate(hero_hand);

    for (const ompeval::CardRange& cluster_range : cluster_ranges) {
        const vector<array<uint8_t,2>>& cluster_combinations = cluster_range.combinations();
        
        double n_hero_wins = 0;
        double n_ties = 0;
        double n_total = 0;

        for (const array<uint8_t,2>& cluster_combination : cluster_combinations) {
            bool skip = false;
            uint64_t cluster_hand_mask = 0;
            for (uint8_t c : cluster_combination) {
                cluster_hand_mask |= ompeval::EquityCalculator::cardIdxToBitMask(c); 
            }

            if ((cluster_hand_mask & hero_hand_mask) != 0) { skip = true; }
            if ((cluster_hand_mask & board_mask) != 0) { skip = true; }
            if (skip) continue;

            ompeval::Hand opp_hand = ompeval::Hand::empty();
            for (uint8_t c : cluster_combination) { opp_hand += ompeval::Hand(c); }
            for (uint8_t c : board) { opp_hand += ompeval::Hand(c); }
            
            uint16_t opp_hand_value = hand_eval.evaluate(opp_hand);
            if (hero_hand_value > opp_hand_value) {
                ++n_hero_wins;
            } else if (hero_hand_value == opp_hand_value) {
                ++n_ties;
            }
            ++n_total;
        }

        double hero_equity = 0;
        if (n_total > 0) { hero_equity = (n_hero_wins + n_ties / 2) / n_total; }

        equity_vs_clusters.push_back(hero_equity);
    }

    return equity_vs_clusters;
}

} // namespace utils
