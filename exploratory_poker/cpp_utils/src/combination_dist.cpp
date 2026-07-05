#include "combination_dist.h"
#include <fstream>
#include <filesystem>
#include <stdexcept>
#include <cstring>

using namespace utils;


CombinationDist::CombinationDist(int preallocate):
    ids(preallocate, 0),
    counts(preallocate, 0)
{
    for (uint16_t id = 0; id < preallocate; ++id) {
        ids[id] = id;
    }
}


void CombinationDist::removeZeros() {
    if (dropped_zeroes) { return; }

    vector<uint32_t> new_counts;
    vector<uint16_t> new_ids;
    for (size_t i = 0; i < counts.size(); ++i) {
        if (counts[i] > 0) {
            new_counts.push_back(counts[i]);
            new_ids.push_back(ids[i]);
        }
    }
    counts = move(new_counts);
    ids = move(new_ids);
    dropped_zeroes = true;
}


void CombinationDist::toBinaryFile(const string& path, bool count_as_uint16) {
    filesystem::path filePath(path);
    if (filePath.has_parent_path()) {
        filesystem::create_directories(filePath.parent_path());
    }
    
    ofstream file(path, ios::binary);
    if (!file) {
        throw runtime_error("Could not open file for writing: " + path);
    }

    vector<char> data;
    if (count_as_uint16) {
        data = getBinaryDataUInt16();
    } else {
        data = getBinaryData();
    }
    file.write(data.data(), data.size());
    file.close();
}


void CombinationDist::toJsonFile(const string& path) {
    filesystem::path filePath(path);
    if (filePath.has_parent_path()) {
        filesystem::create_directories(filePath.parent_path());
    }
    
    ofstream file(path);
    if (!file) {
        throw runtime_error("Could not open file for writing: " + path);
    }
    
    file << "{\n";
    file << "  \"ids\": [";
    for (size_t i = 0; i < ids.size(); ++i) {
        file << ids[i];
        if (i < ids.size() - 1) file << ", ";
    }
    file << "],\n";
    file << "  \"counts\": ["; 
    for (size_t i = 0; i < counts.size(); ++i) {
        file << counts[i];
        if (i < counts.size() - 1) file << ", ";
    }
    file << "]\n";
    file << "}\n";
    
    file.close();
}


vector<char> CombinationDist::getBinaryData() {    
    if (!dropped_zeroes) {
        removeZeros();
    }
    
    size_t size = ids.size();
    vector<char> data;
    data.resize(
        sizeof(uint32_t) + 
        1 + 
        size * sizeof(uint16_t) + 
        size * sizeof(uint32_t)
    );
    
    char* ptr = data.data();
    
    uint32_t size_u32 = (uint32_t) (size);
    memcpy(ptr, &size_u32, sizeof(uint32_t));
    ptr += sizeof(uint32_t);
    
    uint8_t bytes_per_combinations = (uint8_t) (sizeof(uint32_t));
    memcpy(ptr, &bytes_per_combinations, sizeof(uint8_t));
    ptr += sizeof(uint8_t);
    
    memcpy(ptr, ids.data(), size * sizeof(uint16_t));
    ptr += size * sizeof(uint16_t);

    memcpy(ptr, counts.data(), size * sizeof(uint32_t));

    return data;
}



vector<char> CombinationDist::getBinaryDataUInt16() {    
    if (!dropped_zeroes) {
        removeZeros();
    }
    vector<uint16_t> counts_u16(counts.size());
    for (size_t i = 0; i < counts.size(); ++i) {
        if (counts[i] > 65535) {
            throw runtime_error("Count value exceeds uint16_t max");
        }
        counts_u16[i] = (uint16_t) counts[i];
    }

    size_t size = ids.size();
    vector<char> data;
    data.resize(
        sizeof(uint32_t) + 
        1 + 
        size * sizeof(uint16_t) + 
        size * sizeof(uint16_t)
    );
    
    char* ptr = data.data();

    uint32_t size_u32 = (uint32_t) (size);
    memcpy(ptr, &size_u32, sizeof(uint32_t));
    ptr += sizeof(uint32_t);
    
    uint8_t bytes_per_combinations = (uint8_t) (sizeof(uint16_t));
    memcpy(ptr, &bytes_per_combinations, sizeof(uint8_t));
    ptr += sizeof(uint8_t);
    
    memcpy(ptr, ids.data(), size * sizeof(uint16_t));
    ptr += size * sizeof(uint16_t);

    memcpy(ptr, counts_u16.data(), size * sizeof(uint16_t));

    return data;
}


CombinationDist CombinationDist::fromBinaryFile(const string& path) {
    ifstream file(path, ios::binary);
    if (!file) {
        throw runtime_error("Could not open file for reading: " + path);
    }

    // Read the entire file into a buffer
    file.seekg(0, ios::end);
    size_t file_size = file.tellg();
    file.seekg(0, ios::beg);
    vector<char> buffer(file_size);
    file.read(buffer.data(), file_size);
    file.close();

    // Parse the buffer
    const char* ptr = buffer.data();
    if (file_size < sizeof(uint32_t) + 1) {
        throw runtime_error("File too small to contain header");
    }

    uint32_t size_u32;
    memcpy(&size_u32, ptr, sizeof(uint32_t));
    ptr += sizeof(uint32_t);

    uint8_t bytes_per_count;
    memcpy(&bytes_per_count, ptr, sizeof(uint8_t));
    ptr += sizeof(uint8_t);

    size_t expected_size = \
        sizeof(uint32_t) + \
        1 + \
        size_u32 * sizeof(uint16_t) + \
        size_u32 * bytes_per_count;
    
        if (file_size != expected_size) {
        throw runtime_error("File size does not match expected size based on header");
    }

    CombinationDist dist;
    dist.ids.resize(size_u32);
    dist.counts.resize(size_u32);

    memcpy(dist.ids.data(), ptr, size_u32 * sizeof(uint16_t));
    ptr += size_u32 * sizeof(uint16_t);

    if (bytes_per_count == sizeof(uint16_t)) {
        vector<uint16_t> counts_u16(size_u32);
        memcpy(counts_u16.data(), ptr, size_u32 * sizeof(uint16_t));
        for (size_t i = 0; i < size_u32; ++i) {
            dist.counts[i] = counts_u16[i];
        }
    } else if (bytes_per_count == sizeof(uint32_t)) {
        memcpy(dist.counts.data(), ptr, size_u32 * sizeof(uint32_t));
    } else {
        throw runtime_error("Invalid bytes_per_count in header");
    }
    
    // assume zeroes were removed in the stored data
    dist.dropped_zeroes = true;
    
    return dist;
}


void utils::writeCombinationDistVectorToBinaryFile(
    const string& path,
    vector<CombinationDist>& dists,
    vector<vector<uint8_t>> card_tags,
    bool count_as_uint16
) {
    // format
    // 4-byte size value s
    // 1-byte tag length n
    // s times:
    //   n-byte card tag
    //   8-byte offset corresponding to the data of the hand
    // s times:
    //   per-hand data blocks

    if (dists.size() != card_tags.size()) {
        throw runtime_error("dists and card_tags size mismatch");
    }

    // Create directory if it doesn't exist
    filesystem::path filePath(path);
    if (filePath.has_parent_path()) {
        filesystem::create_directories(filePath.parent_path());
    }
    
    ofstream file(path, ios::binary);
    if (!file) {
        throw runtime_error("Could not open file for writing: " + path);
    }
    
    vector<vector<char>> data_blocks;
    for (size_t i = 0; i < dists.size(); ++i) {
        if (count_as_uint16) {
            data_blocks.push_back(dists[i].getBinaryDataUInt16());
        } else {
            data_blocks.push_back(dists[i].getBinaryData());
        }
    }

    uint32_t n_hands = (uint32_t) card_tags.size();
    
    // Get tag length from the first tag
    uint8_t tag_length = card_tags.empty() ? 0 : (uint8_t) card_tags[0].size();
    
    uint64_t header_size = sizeof(uint32_t) + sizeof(uint8_t) + 
                           n_hands * (tag_length + sizeof(uint64_t));
    uint64_t offset = header_size;

    vector<char> header;
    header.resize(static_cast<size_t>(header_size));
    char* header_ptr = header.data();

    memcpy(header_ptr, &n_hands, sizeof(uint32_t));
    header_ptr += sizeof(uint32_t);
    
    // Write the tag length
    memcpy(header_ptr, &tag_length, sizeof(uint8_t));
    header_ptr += sizeof(uint8_t);

    for (size_t i = 0; i < card_tags.size(); ++i) {
        // Write the card tag
        if (tag_length != card_tags[i].size()) {
            throw runtime_error("Inconsistent tag lengths in card_tags");
        }
        memcpy(header_ptr, card_tags[i].data(), tag_length);
        header_ptr += tag_length;
        
        // Write the offset
        memcpy(header_ptr, &offset, sizeof(uint64_t));
        header_ptr += sizeof(uint64_t);
        offset += data_blocks[i].size();
    }

    file.write(header.data(), header.size());
    
    for (const auto& block : data_blocks) {
        file.write(block.data(), block.size());
    }

    file.close();
}

