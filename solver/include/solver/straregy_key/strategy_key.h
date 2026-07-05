#pragma once

#include "solver/straregy_key/hash_utils.h"
#include "solver/straregy_key/cards_key.h"
#include "solver/straregy_key/action_key.h"
#include <cstddef>
#include <functional>
#include <utility>
#include <vector>

using namespace std;

template <CardsKey CK, ActionKey AK>
class StrategyKey {
public:
    StrategyKey(const CK& cards_key, const AK& action_key)
        : cards_key_(cards_key), action_key_(action_key) {}

    StrategyKey(CK&& cards_key, const AK& action_key)
        : cards_key_(std::move(cards_key)), action_key_(action_key) {}

    size_t getHash() const {
        return HashUtils::hashCombine(cards_key_.getHash(), action_key_.getHash());
    }

    bool operator==(const StrategyKey& other) const {
        return cards_key_ == other.cards_key_ && action_key_ == other.action_key_;
    }

    const CK& cardsKey() const { return cards_key_; }
    const AK& actionKey() const { return action_key_; }

    vector<byte> serialize() const;
    static StrategyKey deserialize(const vector<byte>& bytes);

private:
    CK cards_key_;
    AK action_key_;
};

namespace std {
template <typename CK, typename AK>
struct hash<StrategyKey<CK, AK>> {
    size_t operator()(const StrategyKey<CK, AK>& k) const noexcept {
        return k.getHash();
    }
};
} // namespace std

#include "solver/straregy_key/strategy_key.hpp"