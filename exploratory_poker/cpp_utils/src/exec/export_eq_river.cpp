#include "high_level_utils.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <span>
#include <vector>
#include <iostream>
#include <fstream>
#include <omp.h>
#include "ompeval/CardRange.h"
#include "round_view/canonical_form_cards.h"

using namespace std;

int main(int argc, char** argv) {
    string output_dir = argc > 1 ? argv[1] : ".";
    string output_file = output_dir + "/river_equity.bin";
    ofstream output_stream(output_file, ios::binary);
    uint64_t total_bytes_written = 0;

    int hand_limit = argc > 2 ? stoi(argv[2]) : -1;

    vector<string> clusters = {
        "32o,42o,52o,62o,72o,82o,32s,43o,53o,63o,73o,83o,42s,43s,54o,64o,74o,52s,53s,54s,65o,62s,63s,64s,72s,73s",
        "92o,T2o,J2o,93o,T3o,J3o,84o,94o,T4o,75o,85o,95o,T5o,74s,82s,83s,84s,92s,93s,94s,T2s",
        "65s,76o,86o,96o,T6o,75s,76s,87o,97o,T7o,85s,86s,87s,98o,T8o,95s,96s,97s,98s,T3s,T4s,T5s,T6s",
        "22,Q2o,K2o,Q3o,K3o,J4o,Q4o,K4o,J5o,Q5o,J6o,Q6o,J7o,Q7o,J2s,J3s,J4s,J5s,J6s,Q2s,Q3s,Q4s,Q5s,K2s",
        "J8o,Q8o,T9o,J9o,Q9o,T7s,T8s,T9s,JTo,QTo,J7s,J8s,J9s,JTs,QJo,Q6s,Q7s,Q8s,Q9s",
        "A2o,33,A3o,44,A4o,55,K5o,A5o,K6o,A6o,K7o,A7o,K8o,A8o,K9o,K3s,K4s,K5s,K6s,K7s,K8s,A2s,A3s,A4s,A5s,A6s",
        "66,77,A9o,KTo,ATo,KJo,AJo,QTs,QJs,KQo,AQo,K9s,KTs,KJs,KQs,AKo,A7s,A8s,A9s,ATs,AJs,AQs,AKs",
        "88,99,TT,JJ,QQ,KK,AA"
    };

    vector<ompeval::CardRange> cluster_ranges;
    for (const string& cluster_range_str : clusters) {
        cluster_ranges.push_back(ompeval::CardRange(cluster_range_str));
    }

    vector<vector<uint8_t>> hero_hands;
    utils::generateCombinations(hero_hands, 2);
    size_t total_hands = hand_limit >= 0 ? hand_limit : hero_hands.size();
    for (size_t hand_idx = 0; hand_idx < total_hands; hand_idx++) {
        const vector<uint8_t>& hero_hand = hero_hands[hand_idx];
        double start_time = omp_get_wtime();
        // skip hands where any card has suit > 1
        
        cout << "Processing hero hand: ";
        cout << hand_idx << " / " << total_hands << " ";
        cout << ompeval::CardRange::getCardsString(hero_hand) << endl;

        vector<vector<uint8_t>> board_combinations;

        vector<bool> burned(52, false);
        utils::flagBurnedCards(burned, hero_hand);
        utils::generateCombinations(board_combinations, 5, burned);

        // Pre-filter boards: suit check + canonical form check
        vector<array<uint8_t, 5>> filtered_boards;
        filtered_boards.reserve(board_combinations.size() / 4);
        for (const auto& board : board_combinations) {
            array<uint8_t, 7> hand_board{
                hero_hand[0], hero_hand[1], board[0], board[1], board[2], board[3], board[4]
            };
            const span<const uint8_t> hand_board_span = hand_board;
            
            // find largest suit
            uint8_t max_suit = 0;
            for (uint8_t card : hand_board_span) {
                uint8_t suit = card % 4;
                if (suit > max_suit) max_suit = suit;
            }
            // check all suits smaller than max_suit are present
            bool suits_present[4] = {false, false, false, false};
            for (uint8_t card : hand_board_span) {
                suits_present[card % 4] = true;
            }
            bool skip = false;
            for (uint8_t s = 0; s < max_suit; s++) {
                if (!suits_present[s]) { skip = true; break; }
            }
            if (skip) continue;

            // check if hand_board is canonical, skip if not
            const HandAndCommunityCards canonical_hand_board = CanonicalFormCards::cardsToCanonicalForm(
                hand_board_span, CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
            );
            if (!ranges::equal(canonical_hand_board.span(), hand_board_span)) {
                continue;
            }

            filtered_boards.push_back({board[0], board[1], board[2], board[3], board[4]});
        }
        cout << "Filtered boards: " << filtered_boards.size() << " / " << board_combinations.size() << endl;

        // Pre-reserve buffer (40 bytes per record)
        vector<char> buffer;
        buffer.reserve(filtered_boards.size() * 40);

        // Thread-local buffers to avoid critical section
        int max_threads = omp_get_max_threads();
        vector<vector<char>> thread_buffers(max_threads);
        for (auto& tb : thread_buffers) {
            tb.reserve(filtered_boards.size() / max_threads * 4000);
        }

        #pragma omp parallel for schedule(dynamic)
        for (size_t i = 0; i < filtered_boards.size(); i++) {
            const array<uint8_t, 5>& board = filtered_boards[i];

            vector<double> equity_vs_clusters = utils::computeHandEquityVsClusters(
                hero_hand, cluster_ranges, board
            );

            // binary output using memcpy
            // 2 bytes for hero hand
            // 5 bytes for board
            // 4 * 8 bytes for equity against each cluster
            size_t byte_size = 2 + 5 + 4 * 8;
            vector<char> byte_data(byte_size);
            char* ptr = byte_data.data();
            memcpy(ptr, hero_hand.data(), 2); ptr += 2;
            memcpy(ptr, board.data(), 5); ptr += 5;

            for (size_t j = 0; j < 8; j++) {
                float equity = equity_vs_clusters[j];
                memcpy(ptr, &equity, 4); ptr += 4;
            }

            int thread_id = omp_get_thread_num();
            thread_buffers[thread_id].insert(
                thread_buffers[thread_id].end(),
                byte_data.begin(), byte_data.end()
            );
        }

        // Merge thread buffers
        for (const auto& tb : thread_buffers) {
            buffer.insert(buffer.end(), tb.begin(), tb.end());
            total_bytes_written += tb.size();
        }

        double elapsed_time = omp_get_wtime() - start_time;
        cout << "Inner loop time: " << elapsed_time << "s" << endl;

        output_stream.write(buffer.data(), buffer.size());
        cout << "Total MB written: " << double(total_bytes_written) / std::pow(1024, 2) << endl;
    }
}