#include "exec/exec.h"
#include "high_level_utils.h"
#include "ompeval/CardRange.h"
#include <vector>
#include <atomic>
#include <thread>
#include <chrono>
#include <filesystem>



int build_flop_only_data_mp() {
	auto start_time = chrono::high_resolution_clock::now();
	string output_dir = "/media/maxim/My Passport/poker_data/combinations_dist/flop_only/";
	vector<vector<uint8_t>> flop_combinations;
	utils::generateCombinations(flop_combinations, 3, {}, utils::full_deck);
	size_t n_flops = flop_combinations.size();
	size_t start_flop = 0;
	atomic<size_t> completed_flops{0};
	bool logger_running = true;
	jthread logger(logProgress, ref(completed_flops), n_flops, ref(logger_running), start_time);

    vector<utils::CombinationDist> distributions;

	// #pragma omp parallel for schedule(dynamic)
	for (size_t flop_i = start_flop; flop_i < start_flop + n_flops; flop_i++) {
		const vector<uint8_t>& flop = flop_combinations[flop_i];
		vector<bool> burned_cards_mask(52, false);
		burned_cards_mask[flop[0]] = true;
		burned_cards_mask[flop[1]] = true;
		burned_cards_mask[flop[2]] = true;
		string flop_str = ompeval::CardRange::getCardsString(flop);
		string output_file = output_dir + flop_str + ".bin";
		if (filesystem::exists(output_file) && filesystem::file_size(output_file) > 0) {
			completed_flops.fetch_add(1);
			continue;
		}
        
        utils::CombinationDist dist = \
            utils::computeHandIdDistribution({}, flop);
        distributions.push_back(move(dist));

        completed_flops.fetch_add(1);
	}


    utils::writeCombinationDistVectorToBinaryFile(
        output_dir + "flop_combinations.bin", distributions, flop_combinations, true
    );
		
	logger_running = false;
	logger.join();

	return 0;
}
