#include <filesystem>
#include <vector>
#include <string>
#include <array>
#include <cstdint>
#include <iostream>
#include <exception>
#include <algorithm>
#include <utility>
#include "ompeval/CardRange.h"
#include "combination_dist.h"


void merge_bin_dist_files(const string& folder, const string& output_name) {
	namespace fs = filesystem;
	vector<fs::path> bin_files;
	for (const auto& entry : fs::directory_iterator(folder)) {
		fs::path file = entry.path();
		array<uint8_t, 2> hand = ompeval::CardRange::getHandIdPair(file.stem().string());
		if (hand[0] != UINT8_MAX && entry.path().extension() == ".bin") {
			bin_files.push_back(file);
		}
	}
	vector<utils::CombinationDist> dists;
	vector<vector<uint8_t>> hands;
	for (const auto& file : bin_files) {
		try {
			utils::CombinationDist dist = utils::CombinationDist::fromBinaryFile(file.string());
			string filename = file.stem().string();
			vector<uint8_t> hand = ompeval::CardRange::getCardIdVector(filename);
			dists.push_back(move(dist));
			hands.push_back(hand);
		} catch (const exception& e) {
			cerr << "Error reading " << file << ": " << e.what() << endl;
		}
	}
	int max_count = 0;
	for (const auto& dist : dists) {
		for (uint32_t count : dist.counts) {
			max_count = max(max_count, (int) count);
		}
	}
	string output_path = (fs::path(folder) / output_name).string();
	utils::writeCombinationDistVectorToBinaryFile(output_path, dists, hands, max_count <= UINT16_MAX);
	cout << "Merged " << dists.size() << " files into " << output_path << endl;
}