#pragma once

#include "solver/infoset_data/cards_cluster.h"
#include "solver/round_cards.h"
#include <fstream>
#include <stdexcept>
#include <unordered_map>
#include <array>
#include <cstdint>
#include <filesystem>

using namespace std;


template <size_t n_cards>
unordered_map<array<uint8_t, n_cards>, int> readClusterMap(
    const filesystem::path& file_name
) {
    // read binary file
    // n_cards bytes for cards, 4 bytes for cluster index

    size_t file_size = filesystem::file_size(file_name);
    if (file_size % (n_cards + 4) != 0) {
        throw runtime_error("Invalid file size: " + file_name.string());
    }
    
    ifstream file(file_name.string(), ios::binary);
    if (!file.is_open()) {
        throw runtime_error("Failed to open file: " + file_name.string());
    }
    unordered_map<array<uint8_t, n_cards>, int> cluster_map = readClusterMap<n_cards>(file);
    return cluster_map;    
}


template <size_t n_cards>
unordered_map<array<uint8_t, n_cards>, int> readClusterMap(istream& file) {
    // read binary file
    // k bytes for cards, 4 bytes for cluster index
    bool success;
    unordered_map<array<uint8_t, n_cards>, int> cluster_map;
    while (true) {
        array<uint8_t, n_cards> cards;
        success = bool(file.read(reinterpret_cast<char*>(cards.data()), n_cards));
        if (!success) { throw runtime_error("Failed to read cards"); }
        
        int32_t cluster;
        success = bool(file.read(reinterpret_cast<char*>(&cluster), 4));
        if (!success) { throw runtime_error("Failed to read cluster"); }

        cluster_map[cards] = cluster;

        if (file.peek() == ifstream::traits_type::eof()) { break; }
    }
    return cluster_map;
}


