#include <iostream>
#include "abstract/nodes/monte_carlo_wrap.h"
#include "round_view/canonical_form_cards.h"
#include "solver/game_node/action_id_as_chips_rules.h"
#include "traversal/bfs_iterator.h"
#include "solver/game_node/round_node.h"
#include <set>
#include <fstream>
#include <unordered_set>
#include <vector>
#include <omp.h>

using namespace std;


int main(int argc, char** argv) {
    ActionIdAsChipsMapper::BetSizeRules bet_size_rules;
    bet_size_rules.preflop_bet_sizes_bb = {2.0, 2.5, 3.0};
    
    bet_size_rules.flop_bet_sizes_p_pot  = {0.33, 0.75};
    bet_size_rules.turn_bet_sizes_p_pot  = {0.50, 1.00};
    bet_size_rules.river_bet_sizes_p_pot = {0.66, 1.25};

    bet_size_rules.preflop_raise_size_p_bet = {3.0};
    bet_size_rules.flop_raise_size_p_bet    = {3.0};
    bet_size_rules.turn_raise_size_p_bet    = {3.0};
    bet_size_rules.river_raise_size_p_bet   = {3.0};
    
    bet_size_rules.epsilon_merge_threshold = 0.05;
    bet_size_rules.min_spr_for_allin = 0.35;
    
    bet_size_rules.add_geometric_bet = true;
    bet_size_rules.add_geometric_raise = false;
    bet_size_rules.add_min_raise = true;


    // preselected_chance_actions
    // 2 cards to player 1, 2 cards to player 2
    // 3 cards to flop, 1 card to turn, 1 card to river
    vector<Hand> hands;
    vector<array<uint8_t, 3>> flop_cards;
    vector<uint8_t> turn_card;
    vector<uint8_t> river_card;

    // fill hands 
    for (uint8_t i = 0; i < 52; i++) {
        for (uint8_t j = i + 1; j < 52; j++) {
            hands.push_back({i, j});
        }
    }

    // fill flop cards
    for (uint8_t i = 0; i < 52; i++) {
        for (uint8_t j = i + 1; j < 52; j++) {
            for (uint8_t k = j + 1; k < 52; k++) {
                flop_cards.push_back({i, j, k});
            }
        }
    }

    // Pre-generate all (hand1, hand2) pairs for the outer loop
    vector<pair<size_t, size_t>> hand_pairs;
    for (size_t i = 0; i < hands.size(); i++) {
        for (size_t j = 0; j < hands.size(); j++) {
            vector<uint8_t> all_cards = {hands[i][0], hands[i][1], hands[j][0], hands[j][1]};
            unordered_set<int> unique_cards(all_cards.begin(), all_cards.end());
            if (unique_cards.size() != all_cards.size()) {
                continue;
            }
            hand_pairs.push_back({i, j});
        }
    }

    // Vector of results for each pair (one per outer loop iteration)
    vector<vector<deque<int>>> per_pair_results(hand_pairs.size());

    cout << "Generating preselected chance actions" << endl;
    #pragma omp parallel for schedule(dynamic)
    for (size_t pair_idx = 0; pair_idx < hand_pairs.size(); pair_idx++) {        
        const Hand& hand1 = hands[hand_pairs[pair_idx].first];
        const Hand& hand2 = hands[hand_pairs[pair_idx].second];
        
        vector<deque<int>>& local_results = per_pair_results[pair_idx];

        for (const array<uint8_t, 3>& flop_card : flop_cards) {
            for (uint8_t turn_card = 0; turn_card < 52; turn_card++) {
                for (uint8_t river_card = 0; river_card < 52; river_card++) {
                    vector<uint8_t> all_cards({
                        hand1[0], hand1[1], hand2[0], hand2[1], 
                        flop_card[0], flop_card[1], flop_card[2],
                        turn_card, river_card
                    });

                    unordered_set<int> unique_cards(all_cards.begin(), all_cards.end());
                    if (unique_cards.size() != all_cards.size()) {
                        continue;
                    }

                    // vector<int> all_cards_1 = {
                    //     hand1[0], hand1[1], flop_card[0], flop_card[1], flop_card[2]
                    // };
                    // vector<int> all_cards_2 = {
                    //     hand2[0], hand2[1], flop_card[0], flop_card[1], flop_card[2]
                    // };

                    // vector<int> canonical_form_cards_1 = 
                    //     CanonicalFormCards::cardsToCanonicalForm(all_cards_1);
                    // vector<int> canonical_form_cards_2 = 
                    //     CanonicalFormCards::cardsToCanonicalForm(all_cards_2);
                    
                    // must be in a canonical form
                    vector<uint8_t> canonical = CanonicalFormCards::cardsToCanonicalForm(all_cards);
                    vector<uint8_t> all_cards_u8(all_cards.begin(), all_cards.end());
                    if (canonical != all_cards_u8) {
                        continue;
                    }

                    local_results.push_back(
                        deque<int>(all_cards.begin(), all_cards.end())
                    );
                }
            }
        }
    }
    cout << "Preselected chance actions generated" << endl;

    // Merge results from all pairs
    cout << "Merging results..." << endl;
    vector<deque<int>> preselected_chance_actions;
    for (const auto& pair_result : per_pair_results) {
        preselected_chance_actions.insert(
            preselected_chance_actions.end(),
            pair_result.begin(),
            pair_result.end()
        );
    }
    cout << "Merging complete" << endl;

    cout << "Number of preselected chance actions: " << preselected_chance_actions.size() << endl;

    string out_filename = "test_infosets.txt";
    ofstream out_file(out_filename);

    for (size_t i = 0; i < preselected_chance_actions.size(); i++) {
        cout << "Processing infoset " << i << " of " << preselected_chance_actions.size() << endl;
        const deque<int>& chance_actions = preselected_chance_actions[i];

        shared_ptr<RoundNode> poker_root_node = make_shared<RoundNode>(
            100, 2, make_shared<ActionIdAsChipsMapper>(bet_size_rules)
        );
        auto mc_poker_root_node = make_shared<MonteCarloWrap<RoundNode>>(
            poker_root_node, chance_actions
        );
     
        BFSIterator<MonteCarloWrap<RoundNode>> iterator(mc_poker_root_node);
        while (iterator.hasNext()) {
            auto node = iterator.next();
            out_file << node->getInfoSetKeyString() << endl;
        }

        out_file << "-" << endl;
    }

    out_file.close();
    cout << "Done" << endl;

    return 0;
}
