#include "exec/exec.h"
#include "high_level_utils.h"
#include <vector>
#include <atomic>
#include <thread>
#include <chrono>
#include <iostream>
#include "ompeval/CardRange.h"


using namespace std;


int build_flop_data() {
	auto start_time = chrono::high_resolution_clock::now();
	string output_dir = "/media/maxim/My Passport/poker_data/combinations_dist/flop/";
	vector<vector<uint8_t>> flop_combinations;
	utils::generateCombinations(flop_combinations, 3, {}, utils::full_deck);
	size_t n_flops = flop_combinations.size();
	size_t start_flop = 0;
	atomic<size_t> completed_flops{0};
	bool logger_running = true;
	jthread logger(logProgress, ref(completed_flops), n_flops, ref(logger_running), start_time);
	#pragma omp parallel for schedule(dynamic)
	for (size_t flop_i = start_flop; flop_i < start_flop + n_flops; flop_i++) {
		const vector<uint8_t>& flop = flop_combinations[flop_i];
		vector<bool> burned_cards_mask(52, false);
		burned_cards_mask[flop[0]] = true;
		burned_cards_mask[flop[1]] = true;
		burned_cards_mask[flop[2]] = true;
		string flop_str = ompeval::CardRange::getCardsString(flop);
		string output_file = output_dir + flop_str + ".bin";
		// if (filesystem::exists(output_file) && filesystem::file_size(output_file) > 0) {
		// 	completed_flops.fetch_add(1);
		// 	continue;
		// }
		vector<vector<uint8_t>> hand_combinations;
		utils::generateCombinations(hand_combinations, 2, burned_cards_mask, utils::full_deck);
		vector<utils::CombinationDist> combinations;
		vector<vector<uint8_t>> hero_hands;
		for (size_t hand_i = 0; hand_i < hand_combinations.size(); hand_i++) {
			const vector<uint8_t>& hand = hand_combinations[hand_i];
			utils::CombinationDist dist = utils::computeHandIdDistribution(hand, flop);
			combinations.push_back(move(dist));
			hero_hands.push_back({hand[0], hand[1]});
		}
		utils::writeCombinationDistVectorToBinaryFile(output_file, combinations, hero_hands, true);
		completed_flops.fetch_add(1);
	}
	logger_running = false;
	logger.join();
	auto end_time = chrono::high_resolution_clock::now();
	auto duration = chrono::duration_cast<chrono::milliseconds>(end_time - start_time).count();
	cout << "Execution time: " << duration / 1000.0 << " seconds" << endl;
	return 0;
}
