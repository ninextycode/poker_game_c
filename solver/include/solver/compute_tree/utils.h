#pragma once

#include <stdexcept>
#include <vector>

using namespace std;

namespace compute_utils {
    template<typename V>
    void accumulate(V& result, V value) {
        result += value;
    }

    template<>
    inline void accumulate(vector<double>& result, vector<double> value) {
        if (result.empty()) {
            result.resize(value.size(), 0.0);
        } else if (result.size() != value.size()) {
            throw runtime_error("compute_utils::accumulate: result and value sizes do not match");
        }
        for (size_t i = 0; i < result.size(); i++) {
            result[i] += value[i];
        }
    }

    template<typename V>
    void accumulate(V& result, V value, double weight) {
        result += value * weight;
    }

    template<>
    inline void accumulate(vector<double>& result, vector<double> value, double weight) {
        if (result.empty()) {
            result.resize(value.size(), 0.0);
        } else if (result.size() != value.size()) {
            throw runtime_error("compute_utils::accumulate: result and value sizes do not match");
        }

        for (size_t i = 0; i < result.size(); i++) {
            result[i] += value[i] * weight;
        }
    }
}