#include "exec/exec.h"
#include "high_level_utils.h"
#include <vector>
#include <atomic>
#include <thread>
#include <chrono>
#include <iostream>
#include <iomanip>
#include "ompeval/CardRange.h"

using namespace std;


int build_preflop_data_sp() {
	auto start_time = chrono::high_resolution_clock::now();
	string output_dir = "/home/maxim/Programming/exploratory_poker/poker_data/combinations_dist/preflop/";
	vector<vector<uint8_t>> hand_combinations;
	utils::generateCombinations(hand_combinations, 2, {}, utils::getFullDeck());
	const size_t total_combinations = hand_combinations.size();
	size_t completed = 0;
	for (size_t i = 0; i < hand_combinations.size(); i++) {
		const vector<uint8_t>& hand = hand_combinations[i];
		string hand_str = ompeval::CardRange::getCardsString(hand);
		utils::CombinationDist dist = utils::computeHandIdDistribution(hand);
		dist.toBinaryFile(output_dir + hand_str + ".bin");
		dist.toJsonFile(output_dir + hand_str + ".json");
		completed++;
		if (completed % 10 == 0 || completed == total_combinations) {
			double percentage = (100.0 * completed) / total_combinations;
			cout << "\rProgress: " << completed << "/" << total_combinations << " (" << fixed << setprecision(2) << percentage << "%)" << flush;
		}
	}
	cout << endl;
	auto end_time = chrono::high_resolution_clock::now();
	auto duration = chrono::duration_cast<chrono::milliseconds>(end_time - start_time).count();
	cout << "Execution time: " << duration / 1000.0 << " seconds" << endl;
	return 0;
}

int build_preflop_data_mp() {
	auto start_time = chrono::high_resolution_clock::now();
	string output_dir = "/media/maxim/My Passport/poker_data/combinations_dist/preflop/";
	vector<vector<uint8_t>> hand_combinations;
	utils::generateCombinations(hand_combinations, 2, {}, utils::getFullDeck());
	const size_t total_combinations = hand_combinations.size();
	atomic<size_t> completed_combinations{0};
	bool logger_running = true;
	jthread logger(logProgress, ref(completed_combinations), total_combinations, ref(logger_running), start_time);
	#pragma omp parallel for
	for (size_t i = 0; i < hand_combinations.size(); i++) {
		const vector<uint8_t>& hand = hand_combinations[i];
		string hand_str = ompeval::CardRange::getCardsString(hand);
		utils::CombinationDist dist = utils::computeHandIdDistribution(hand);
		dist.toBinaryFile(output_dir + hand_str + ".bin");
		completed_combinations++;
	}
	logger_running = false;
	logger.join();
	auto end_time = chrono::high_resolution_clock::now();
	auto duration = chrono::duration_cast<chrono::milliseconds>(end_time - start_time).count();
	cout << "Execution time: " << duration / 1000.0 << " seconds" << endl;
	return 0;
}
