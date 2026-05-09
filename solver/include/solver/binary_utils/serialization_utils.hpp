#pragma once

#include "solver/binary_utils/binary_utils.h"
#include "solver/binary_utils/serialization_utils.h"
#include <cstdint>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

using namespace std;

template <SerializableInfoSetKey IS>
void SerializationUtils::serializeStrategyRegretMap(const StrategyRegretMap<IS>& regret_data, ofstream& out) {
    BinaryUtils::writeU64(out, regret_data.size());
    for (const auto& [key, val] : regret_data) {
        BinaryUtils::writeBlob(out, key.serialize());
        BinaryUtils::writeBlob(out, serializeRegretData(val));
    }
}

template <SerializableInfoSetKey IS>
StrategyRegretMap<IS> SerializationUtils::deserializeStrategyRegretMap(ifstream& in) {
    const uint64_t n = BinaryUtils::readU64(in);
    if (n > static_cast<uint64_t>(numeric_limits<size_t>::max())) {
        throw length_error("serialization_utils: deserializeInfoSetRegretMap: entry count too large");
    }
    const size_t count = static_cast<size_t>(n);
    StrategyRegretMap<IS> m;
    m.reserve(count);
    for (size_t i = 0; i < count; i++) {
        vector<byte> key_buf = BinaryUtils::readBlob(in);
        vector<byte> val_buf = BinaryUtils::readBlob(in);
        IS key = IS::deserialize(key_buf);
        RegretData val = deserializeRegretData(val_buf);
        const auto [_, inserted] = m.try_emplace(std::move(key), std::move(val));
        if (!inserted) {
            throw invalid_argument("serialization_utils: deserializeInfoSetRegretMap: duplicate key in stream");
        }
    }
    return m;
}

template <SerializableInfoSetKey IS>
void SerializationUtils::serializeStrategyMetaMap(const StrategyMetaMap<IS>& infoset_meta, ofstream& out) {
    BinaryUtils::writeU64(out, infoset_meta.size());
    for (const auto& [key, meta] : infoset_meta) {
        BinaryUtils::writeBlob(out, key.serialize());
        BinaryUtils::writeBlob(out, serializeInfoSetMetaPayload(meta));
    }
}

template <SerializableInfoSetKey IS>
StrategyMetaMap<IS> SerializationUtils::deserializeStrategyMetaMap(ifstream& in) {
    const uint64_t n = BinaryUtils::readU64(in);
    if (n > static_cast<uint64_t>(numeric_limits<size_t>::max())) {
        throw length_error("serialization_utils: deserializeInfoSetMetaMap: entry count too large");
    }
    const size_t count = static_cast<size_t>(n);
    StrategyMetaMap<IS> m;
    m.reserve(count);
    for (size_t i = 0; i < count; i++) {
        vector<byte> key_buf = BinaryUtils::readBlob(in);
        vector<byte> val_buf = BinaryUtils::readBlob(in);
        IS key = IS::deserialize(key_buf);
        StrategyKeyMeta meta = deserializeInfoSetMetaPayload(val_buf);
        const auto [_, inserted] = m.try_emplace(std::move(key), std::move(meta));
        if (!inserted) {
            throw invalid_argument("serialization_utils: deserializeInfoSetMetaMap: duplicate key in stream");
        }
    }
    return m;
}
