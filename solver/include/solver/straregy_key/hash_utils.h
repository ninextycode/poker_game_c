#pragma once

#include <cstdint>
#include <span>
#include <vector>

using namespace std;

class HashUtils {
public:
    static uint64_t hashCombine(uint64_t hash_0, uint64_t hash_1){
        return hash_0 ^ (hash_1 + 0x9e3779b97f4a7c15ULL + (hash_0 << 6) + (hash_0 >> 2));
    }
    
    template <typename T>
    static uint64_t hashCombineWithValue(uint64_t hash, const T& value) {
        return hashCombine(hash, std::hash<T>{}(value));
    }

    template <typename T>
    static uint64_t hashCombineWithSpan(uint64_t hash, span<const T> values) {
        hash = hashCombineWithValue<size_t>(hash, values.size());
        for (const T& value : values) {
            hash = hashCombineWithValue<T>(hash, value);
        }
        return hash;
    }

    template <typename T>
    static uint64_t hashCombineWithVector(uint64_t hash, const vector<T>& values) {
        return hashCombineWithSpan(hash, span<const T>(values));
    }

};