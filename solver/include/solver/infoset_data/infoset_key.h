#pragma once

#include "solver/infoset_data/hash_utils.h"
#include "solver/infoset_data/cards_key.h"
#include "solver/infoset_data/action_key.h"



template <CardsKey CK, ActionKey AK>
class InfoSetKey {
public:
    InfoSetKey(const CK& cards_key, const AK& action_key)
        : cards_key_(cards_key), action_key_(action_key) {}

    size_t getHash() const {
        return HashUtils::hashCombine(cards_key_.getHash(), action_key_.getHash());
    }

    bool operator==(const InfoSetKey& other) const {
        return cards_key_ == other.cards_key_ && action_key_ == other.action_key_;
    }

private:
    CK cards_key_;
    AK action_key_;
};