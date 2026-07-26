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
    string output_file = output_dir + "/turn_eq_dist.bin";
    ofstream output_stream(output_file, ios::binary);
    uint64_t total_bytes_written = 0;

    int hand_limit = argc > 2 ? stoi(argv[2]) : -1;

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
        utils::generateCombinations(board_combinations, 4, burned);

        // Pre-filter boards: suit check + canonical form check
        vector<vector<uint8_t>> filtered_boards;
        filtered_boards.reserve(board_combinations.size() / 4);
        for (const auto& board : board_combinations) {
            array<uint8_t, 6> hand_board{
                hero_hand[0], hero_hand[1], board[0], board[1], board[2], board[3]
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

            filtered_boards.push_back(board);
        }
        cout << "Filtered boards: " << filtered_boards.size() << " / " << board_combinations.size() << endl;

        // Pre-reserve buffer (estimate ~4000 bytes per record)
        vector<char> buffer;
        buffer.reserve(filtered_boards.size() * 4000);

        // Thread-local buffers to avoid critical section
        int max_threads = omp_get_max_threads();
        vector<vector<char>> thread_buffers(max_threads);
        for (auto& tb : thread_buffers) {
            tb.reserve(filtered_boards.size() / max_threads * 4000);
        }

        #pragma omp parallel for schedule(dynamic)
        for (size_t i = 0; i < filtered_boards.size(); i++) {
            const vector<uint8_t>& board = filtered_boards[i];
            
            // cout << "\rProcessing board: " << i << " / " << filtered_boards.size();
            // cout << " " << ompeval::CardRange::getCardsString(board);
            // cout << flush;
            
            vector<double> equity_dist = utils::computeHandEquityDistribution(
                hero_hand, board
            );

            // binary output using memcpy
            // 2 bytes for hero hand
            // 4 bytes for board
            // 4 bytes for equity distribution size
            // 4 bytes for each equity value as float32
            size_t byte_size = 2 + 4 + 4 + 4 * equity_dist.size();
            vector<char> byte_data(byte_size);
            char* ptr = byte_data.data();
            memcpy(ptr, hero_hand.data(), 2); ptr += 2;
            memcpy(ptr, board.data(), 4); ptr += 4;
            uint32_t equity_dist_size = static_cast<uint32_t>(equity_dist.size());
            memcpy(ptr, &equity_dist_size, 4); ptr += 4;
            for (const double& equity : equity_dist) {
                float equity_float = static_cast<float>(equity);
                memcpy(ptr, &equity_float, 4); ptr += 4;
            }

            int tid = omp_get_thread_num();
            thread_buffers[tid].insert(thread_buffers[tid].end(), byte_data.begin(), byte_data.end());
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