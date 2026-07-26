#pragma once

#include "hand_data/hand.h"
#include "community_cards.h"
#include "round_view/action_history.h"
#include <array>
#include <cstdint>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>
#include <cstddef>

using namespace std;
using json = nlohmann::json;

class RoundView;

class IRoundInfoSet {
public:
    virtual ~IRoundInfoSet() = default;

    virtual const RoundActions& getActionHistory() const = 0;

    virtual HandAndCommunityCards getCanonicalFormCards() const = 0;

    string toJsonString() const;
    json toJson() const;

    vector<byte> toBytes() const;

    static array<byte, 4> intToBytes(int value);
    static int bytesToInt(const array<byte, 4>& bytes);
};

class IRoundInfoSetRep {
public:
    virtual uint64_t operator() (const IRoundInfoSet& is) const noexcept = 0;
    virtual string toString(const IRoundInfoSet& is) const = 0;
};

class InfoSetIdRep : public IRoundInfoSetRep {
public:
    uint64_t operator() (const IRoundInfoSet& round_info_set) const noexcept override;
    string toString(const IRoundInfoSet& is) const override { return is.toJsonString(); }
};

class RoundInfoSet : public IRoundInfoSet {
public:
    /** Build from raw hand + board; stores only stage-dependent canonical cards + history. */
    RoundInfoSet(
        const Hand& hand,
        const vector<uint8_t>& community_cards,
        const RoundActions& action_history
    );

    explicit RoundInfoSet(
        vector<uint8_t> canonical_form_cards,
        RoundActions action_history
    );

    HandAndCommunityCards getCanonicalFormCards() const override;

    const HandAndCommunityCards& getCanonicalFormCardsRef() const;

    const RoundActions& getActionHistory() const override;

    static RoundInfoSet fromBytes(const vector<byte>& bytes);

private:
    HandAndCommunityCards canonical_form_cards_;
    RoundActions action_history_;
};

class RoundInfoSetView : public IRoundInfoSet {
public:
    explicit RoundInfoSetView(const RoundView& round_view);
    const RoundActions& getActionHistory() const override;
    HandAndCommunityCards getCanonicalFormCards() const override;

private:
    const RoundView* round_view_;
};
