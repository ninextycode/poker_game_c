#pragma once

#include "solver/straregy_key/cards_cluster_map.h"
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <future>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

using namespace std;


template <size_t n_cards>
CardsToIntMap_old<n_cards> CardsClusterMap::readStageCardsMapSegment_old(
    istream& file,
    size_t entry_size,
    size_t range_start,
    size_t range_end
) {
    constexpr size_t k_cluster_bytes = 4;
    const size_t n_local = range_end - range_start;
    CardsToIntMap_old<n_cards> local;
    local.reserve(n_local);

    file.seekg(static_cast<streamoff>(range_start * entry_size), ios::beg);
    if (!file) {
        throw runtime_error("Failed to seek in cluster stream");
    }

    for (size_t n = 0; n < n_local; ++n) {
        array<uint8_t, n_cards> cards;
        if (!file.read(reinterpret_cast<char*>(cards.data()), n_cards)) {
            throw runtime_error("Failed to read cards");
        }
        uint32_t cluster = 0;
        if (!file.read(reinterpret_cast<char*>(&cluster), k_cluster_bytes)) {
            throw runtime_error("Failed to read cluster");
        }
        local.emplace(std::move(cards), cluster);
    }
    return local;
}


template <size_t n_cards>
CardsToIntMap_old<n_cards> CardsClusterMap::readStageCardsMapMP_old(const filesystem::path& file_name) {
    constexpr size_t k_cluster_bytes = 4;
    const size_t entry_size = n_cards + k_cluster_bytes;

    const size_t file_size = filesystem::file_size(file_name);
    if (file_size % entry_size != 0) {
        throw runtime_error("Invalid file size: " + file_name.string());
    }

    const size_t n_entries = file_size / entry_size;
    if (n_entries == 0) {
        return {};
    }

    unsigned n_threads = thread::hardware_concurrency();
    if (n_threads == 0) {
        n_threads = 1;
    }

    const size_t num_workers = min<size_t>(n_threads, n_entries);
    const size_t entries_per_worker = n_entries / num_workers;
    const size_t remainder = n_entries % num_workers;

    vector<future<CardsToIntMap_old<n_cards>>> workers;
    workers.reserve(num_workers);

    size_t range_start = 0;
    size_t remainder_left = remainder;
    for (size_t w = 0; w < num_workers; ++w) {
        size_t worker_chunk = entries_per_worker;
        if (remainder_left > 0) {
            ++worker_chunk;
            --remainder_left;
        }
        const size_t range_end = range_start + worker_chunk;

        ifstream file(file_name.string(), ios::binary);
        if (!file.is_open()) {
            throw runtime_error("Failed to open file: " + file_name.string());
        }

        workers.push_back(async(
            launch::async,
            [f = std::move(file), entry_size, range_start, range_end]() mutable {
                return readStageCardsMapSegment_old<n_cards>(f, entry_size, range_start, range_end);
            }));

        range_start = range_end;
    }

    CardsToIntMap_old<n_cards> cluster_map;
    cluster_map.reserve(n_entries);

    for (size_t w = 0; w < num_workers; ++w) {
        cluster_map.merge(workers[w].get());
    }

    return cluster_map;
}


template <size_t n_cards>
CardsToIntMap_old<n_cards> CardsClusterMap::readStageCardsMap_old(const filesystem::path& file_name) {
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
    auto cluster_map = CardsClusterMap::readStageCardsMap_old<n_cards>(file);
    return cluster_map;
}


template <size_t n_cards>
CardsToIntMap_old<n_cards> CardsClusterMap::readStageCardsMap_old(istream& file) {
    // read binary file
    // k bytes for cards, 4 bytes for cluster index
    bool success;
    CardsToIntMap_old<n_cards> cluster_map;
    while (true) {
        array<uint8_t, n_cards> cards;
        success = bool(file.read(reinterpret_cast<char*>(cards.data()), n_cards));
        if (!success) { throw runtime_error("Failed to read cards"); }

        uint32_t cluster = 0;
        success = bool(file.read(reinterpret_cast<char*>(&cluster), 4));
        if (!success) { throw runtime_error("Failed to read cluster"); }

        cluster_map[cards] = cluster;

        if (file.peek() == ifstream::traits_type::eof()) { break; }
    }
    return cluster_map;
}
