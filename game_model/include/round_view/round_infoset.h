#pragma once

#include "hand_data/hand.h"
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

    virtual const vector<int>& getStartingStacks() const = 0;
    virtual const vector<int>& getCurrentStacks() const = 0;
    virtual const AllPlayersRoundActions& getActionHistory() const = 0;
    
    virtual vector<uint8_t> getCanonicalFormCards() const;

    string toJsonString() const;
    json toJson() const;

    vector<byte> toBytes() const;

    static array<byte, 4> intToBytes(int value);
    static int bytesToInt(const array<byte, 4>& bytes);

protected:
    virtual const Hand& getHand() const = 0;
    virtual const vector<uint8_t>& getCommunityCards() const = 0;
};


class IRoundInfoSetRep {
public:
    virtual uint64_t operator() (const IRoundInfoSet& is) const noexcept = 0;
    virtual string toString(const IRoundInfoSet& is) const = 0;
};


class InfoSetIdRep : public IRoundInfoSetRep {
public:
    uint64_t operator() (const IRoundInfoSet& is) const noexcept override;
    string toString(const  IRoundInfoSet& is) const override { return is.toJsonString(); }
};



class RoundInfoSet : public IRoundInfoSet {
public:
    RoundInfoSet(
        const Hand& hand,
        const vector<uint8_t>& community_cards,
        const vector<int>& starting_stacks,
        const vector<int>& current_stacks,
        const AllPlayersRoundActions& action_history
    );

    const vector<int>& getStartingStacks() const override;
    const vector<int>& getCurrentStacks() const override;
    const vector<uint8_t>& getCanonicalFormCardsRef() const;
    vector<uint8_t> getCanonicalFormCards() const override;

    const AllPlayersRoundActions& getActionHistory() const override;

    static RoundInfoSet fromBytes(const vector<byte>& bytes);

protected:
    const Hand& getHand() const override;
    const vector<uint8_t>& getCommunityCards() const override;

private:
    Hand hand_;
    vector<int> starting_stacks_;
    vector<int> current_stacks_;
    vector<uint8_t> community_cards_;
    vector<uint8_t> canonical_form_cards_;

    AllPlayersRoundActions action_history_;
};


class RoundInfoSetView : public IRoundInfoSet {
public:
    explicit RoundInfoSetView(const RoundView& round_view);
    const vector<int>& getStartingStacks() const override;
    const vector<int>& getCurrentStacks() const override;
    const AllPlayersRoundActions& getActionHistory() const override;

protected:
    const Hand& getHand() const override;
    const vector<uint8_t>& getCommunityCards() const override;

private:
    const RoundView* round_view_;
};

#include "round_view/round_infoset.hpp"
