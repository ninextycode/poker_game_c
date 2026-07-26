#include "high_level_utils.h"
#include "round_view/canonical_form_cards.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <span>
#include <vector>
#include <iostream>
#include <fstream>
#include <omp.h>
#include "ompeval/CardRange.h"

using namespace std;

int main(int argc, char** argv) {
    string output_dir = argc > 1 ? argv[1] : ".";
    string output_file = output_dir + "/preflop_eq_dist.bin";
    ofstream output_stream(output_file, ios::binary);
    uint64_t total_bytes_written = 0;

    int hand_limit = argc > 2 ? stoi(argv[2]) : -1;

    vector<vector<uint8_t>> hero_hands;
    utils::generateCombinations(hero_hands, 2);

    // Pre-filter hero hands: suit check + canonical form check
    vector<vector<uint8_t>> filtered_hands;
    filtered_hands.reserve(hero_hands.size() / 4);
    
    for (const auto& hero_hand : hero_hands) {
        // find largest suit in hand
        uint8_t max_suit = max(hero_hand[0] % 4, hero_hand[1] % 4);
        
        // check all suits smaller than max_suit are present
        bool suits_present[4] = {false, false, false, false};
        for (int j = 0; j < 2; j++) {
            suits_present[hero_hand[j] % 4] = true;
        }
        bool skip = false;
        for (uint8_t s = 0; s < max_suit; s++) {
            if (!suits_present[s]) { skip = true; break; }
        }
        if (skip) continue;

        // canonical form check
        const span<const uint8_t> hero_hand_span = hero_hand;
        const HandAndCommunityCards canonical_hand = CanonicalFormCards::cardsToCanonicalForm(
            hero_hand_span, CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
        );
        if (!ranges::equal(canonical_hand.span(), hero_hand_span)) {
            continue;
        }

        filtered_hands.push_back(hero_hand);
    }

    size_t total_hands = \
        hand_limit >= 0 ? \
            min((size_t)hand_limit, filtered_hands.size()) : \
            filtered_hands.size();
    cout << "Filtered hands: " << total_hands << " / " << hero_hands.size() << endl;

    // Thread-local buffers to avoid critical section
    int max_threads = omp_get_max_threads();
    vector<vector<char>> thread_buffers(max_threads);

    double start_time = omp_get_wtime();

    vector<vector<double>> equity_dists(total_hands);

    #pragma omp parallel for schedule(dynamic)
    for (size_t hand_idx = 0; hand_idx < total_hands; hand_idx++) {
        const vector<uint8_t>& hero_hand = filtered_hands[hand_idx];

        if (hand_idx % 10 == 0) {
            #pragma omp critical
            {
                cout << "Processing hero hand: ";
                cout << hand_idx << " / " << total_hands << " ";
                cout << ompeval::CardRange::getCardsString(hero_hand) << endl;
            }
        }

        // Compute preflop equity distribution (empty board)
        vector<double> equity_dist = utils::computeHandEquityDistribution(
            hero_hand, {}  // empty board for preflop
        );

        // binary output using memcpy
        // 2 bytes for hero hand
        // 4 bytes for equity distribution size
        // 4 bytes for each equity value as float32
        size_t byte_size = 2 + 4 + 4 * equity_dist.size();
        vector<char> byte_data(byte_size);
        char* ptr = byte_data.data();
        memcpy(ptr, hero_hand.data(), 2); ptr += 2;
        uint32_t equity_dist_size = static_cast<uint32_t>(equity_dist.size());
        memcpy(ptr, &equity_dist_size, 4); ptr += 4;
        for (const double& equity : equity_dist) {
            float equity_float = static_cast<float>(equity);
            memcpy(ptr, &equity_float, 4); ptr += 4;
        }

        int tid = omp_get_thread_num();
        thread_buffers[tid].insert(
            thread_buffers[tid].end(),
            byte_data.begin(),
            byte_data.end()
        );

        equity_dists[hand_idx] = std::move(equity_dist);
    }

    // print number of entries for each hand
    for (size_t hand_idx = 0; hand_idx < total_hands; hand_idx++) {
        const vector<uint8_t>& hero_hand = filtered_hands[hand_idx];
        cout << "Hand: " << ompeval::CardRange::getCardsString(hero_hand) << " ";
        cout << "Number of entries: " << equity_dists[hand_idx].size();
        cout << "First value: " << equity_dists[hand_idx][0] << " ";
        cout << "Last value: " << equity_dists[hand_idx].back() << endl;
    }

    // Merge thread buffers and write
    vector<char> buffer;
    for (const auto& tb : thread_buffers) {
        buffer.insert(buffer.end(), tb.begin(), tb.end());
        total_bytes_written += tb.size();
    }

    output_stream.write(buffer.data(), buffer.size());

    double elapsed_time = omp_get_wtime() - start_time;
    cout << "Total time: " << elapsed_time << "s" << endl;
    cout << "Total MB written: " << double(total_bytes_written) / std::pow(1024, 2) << endl;
}
