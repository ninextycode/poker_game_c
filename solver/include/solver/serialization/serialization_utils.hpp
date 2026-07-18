#pragma once

#include "solver/serialization/binary_utils.h"
#include "solver/serialization/serialization_utils.h"
#include <cstdint>
#include <fstream>
#include <stdexcept>
#include <utility>
#include <vector>

using namespace std;

template <SerializableKey K>
void SerializationUtils::serializeStrategyRegretMap(
    const StrategyRegretMap<K>& regret_data,
    ofstream& out
) {
    if (!out.is_open()) {
        throw invalid_argument("serialization_utils: serializeStrategyRegretMap: stream not open");
    }

    BinaryUtils::write<uint64_t>(out, regret_data.size());
    for (const auto& [key, val] : regret_data) {
        BinaryUtils::writeBlob(out, key.serialize());
        BinaryUtils::writeBlob(out, serializeRegretData(val));
    }
}

template <SerializableKey K>
StrategyRegretMap<K> SerializationUtils::deserializeStrategyRegretMap(ifstream& in) {
    if (!in.is_open()) {
        throw invalid_argument("serialization_utils: deserializeStrategyRegretMap: stream not open");
    }

    const uint64_t n = BinaryUtils::read<uint64_t>(in);

    StrategyRegretMap<K> m;
    m.reserve(n);

    for (size_t i = 0; i < n; i++) {
        vector<byte> key_buf = BinaryUtils::readBlob(in);
        vector<byte> val_buf = BinaryUtils::readBlob(in);
        K key = K::deserialize(key_buf);
        RegretData val = deserializeRegretData(val_buf);
        const auto [_, inserted] = m.try_emplace(std::move(key), std::move(val));
        if (!inserted) {
            throw invalid_argument(
                "serialization_utils: deserializeStrategyRegretMap: duplicate key in stream"
            );
        }
    }
    return m;
}

template <SerializableKey K>
CumulativeStrategyMap<K> SerializationUtils::deserializeCumulativeStrategyMap(ifstream& in) {
    const uint64_t n = BinaryUtils::read<uint64_t>(in);
    
    CumulativeStrategyMap<K> m;
    m.reserve(n);

    for (size_t i = 0; i < n; i++) {
        vector<byte> key_buf = BinaryUtils::readBlob(in);
        vector<byte> val_buf = BinaryUtils::readBlob(in);
        K key = K::deserialize(key_buf);
        RegretData regret_data = deserializeRegretData(val_buf);
        vector<double> cumulative_strategy = regret_data.getCumulativeStrategy();

        const auto [_, inserted] = m.try_emplace(std::move(key), std::move(cumulative_strategy));
        if (!inserted) {
            throw invalid_argument(
                "serialization_utils: deserializeCumulativeStrategyMap: duplicate key in stream"
            );
        }
    }

    return m;
}



template <SerializableKey K>
void SerializationUtils::serializeStrategyMetaMap(const StrategyMetaMap<K>& strategy_meta, ofstream& out) {
    BinaryUtils::write<uint64_t>(out, strategy_meta.size());
    for (const auto& [key, meta] : strategy_meta) {
        BinaryUtils::writeBlob(out, key.serialize());
        BinaryUtils::writeBlob(out, serializeStrategyMetaPayload(meta));
    }
}

template <SerializableKey K>
StrategyMetaMap<K> SerializationUtils::deserializeStrategyMetaMap(ifstream& in) {
    const uint64_t n = BinaryUtils::read<uint64_t>(in);

    StrategyMetaMap<K> m;
    m.reserve(n);
    for (size_t i = 0; i < n; i++) {
        vector<byte> key_buf = BinaryUtils::readBlob(in);
        vector<byte> val_buf = BinaryUtils::readBlob(in);
        K key = K::deserialize(key_buf);
        StrategyKeyMeta meta = deserializeStrategyMetaPayload(val_buf);
        const auto [_, inserted] = m.try_emplace(std::move(key), std::move(meta));
        if (!inserted) {
            throw invalid_argument(
                "serialization_utils: deserializeStrategyMetaMap: duplicate key in stream"
            );
        }
    }
    return m;
}
