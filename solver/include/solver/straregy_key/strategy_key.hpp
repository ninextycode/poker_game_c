#pragma once

#include "solver/straregy_key/strategy_key.h"
#include "solver/serialization/binary_utils.h"

#include <cstddef>
#include <cstdint>
#include <stdexcept>

template <CardsKey CK, ActionKey AK>
vector<byte> StrategyKey<CK, AK>::serialize() const {
    vector<byte> ck_bytes = cards_key_.serialize();
    vector<byte> ak_bytes = action_key_.serialize();
    if (ck_bytes.size() > UINT32_MAX || ak_bytes.size() > UINT32_MAX) {
        throw std::length_error("InfoSetKey::serialize: key payload exceeds uint32_t");
    }
    vector<byte> out;
    BinaryUtils::append<uint32_t>(out, static_cast<uint32_t>(ck_bytes.size()));
    out.insert(out.end(), ck_bytes.begin(), ck_bytes.end());
    BinaryUtils::append<uint32_t>(out, static_cast<uint32_t>(ak_bytes.size()));
    out.insert(out.end(), ak_bytes.begin(), ak_bytes.end());
    return out;
}

template <CardsKey CK, ActionKey AK>
StrategyKey<CK, AK> StrategyKey<CK, AK>::deserialize(const vector<byte>& bytes) {
    size_t idx = 0;
    if (bytes.size() < 2 * sizeof(uint32_t)) {
        throw std::invalid_argument("InfoSetKey::deserialize: buffer too small");
    }
    const uint32_t ck_len = BinaryUtils::read<uint32_t>(bytes, idx);
    if (idx + ck_len > bytes.size()) {
        throw std::invalid_argument("InfoSetKey::deserialize: truncated cards_key payload");
    }
    vector<byte> ck_sub(bytes.begin() + static_cast<ptrdiff_t>(idx),
                        bytes.begin() + static_cast<ptrdiff_t>(idx + ck_len));
    idx += ck_len;
    const uint32_t ak_len = BinaryUtils::read<uint32_t>(bytes, idx);
    if (idx + ak_len > bytes.size()) {
        throw std::invalid_argument("InfoSetKey::deserialize: truncated action_key payload");
    }
    vector<byte> ak_sub(bytes.begin() + static_cast<ptrdiff_t>(idx),
                        bytes.begin() + static_cast<ptrdiff_t>(idx + ak_len));
    idx += ak_len;
    if (idx != bytes.size()) {
        throw std::invalid_argument("InfoSetKey::deserialize: trailing bytes");
    }
    CK ck = CK::deserialize(ck_sub);
    AK ak = AK::deserialize(ak_sub);
    return StrategyKey(std::move(ck), std::move(ak));
}
