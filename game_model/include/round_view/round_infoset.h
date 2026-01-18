#pragma once

#include "hand_data/hand.h"
#include "round_view/action_history.h"
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

using namespace std;
using json = nlohmann::json;


class RoundView;

class IRoundInfoSet {
public:
    virtual ~IRoundInfoSet() = default;

    virtual const Hand& getHand() const = 0;
    virtual const vector<int>& getCommunityCards() const = 0;
    virtual const vector<int>& getStartingStacks() const = 0;
    virtual const vector<int>& getCurrentStacks() const = 0;
    virtual const AllPlayersRoundActions& getActionHistory() const = 0;
    string toJsonString() const;
    json toJson() const;
    virtual vector<int> getCanonicalFormCards() const;
private:

    static vector<int> cardsToCanonicalForm(const vector<int>& cards);
    static vector<int> relabelSuits(const vector<int>& cards, const array<int, 4>& suit_relabel);
    static int getCardFormId(const vector<int>& cards);

    static const array<array<int, 4>, 24> suit_relabels;
};


struct RoundInfoSetHash {
    size_t operator()(const IRoundInfoSet& round_info_set) const noexcept;
};


class RoundInfoSet : public IRoundInfoSet {
public:
    RoundInfoSet(
        const Hand& hand,
        const vector<int>& community_cards,
        const vector<int>& starting_stacks,
        const vector<int>& current_stacks,
        const AllPlayersRoundActions& action_history
    );

    const Hand& getHand() const override;
    const vector<int>& getCommunityCards() const override;
    const vector<int>& getStartingStacks() const override;
    const vector<int>& getCurrentStacks() const override;
    const AllPlayersRoundActions& getActionHistory() const override;

private:
    Hand hand_;
    vector<int> community_cards_;
    vector<int> starting_stacks_;
    vector<int> current_stacks_;
    AllPlayersRoundActions action_history_;
};

class RoundInfoSetView : public IRoundInfoSet {
public:
    explicit RoundInfoSetView(const RoundView& round_view);
    const Hand& getHand() const override;
    const vector<int>& getCommunityCards() const override;
    const vector<int>& getStartingStacks() const override;
    const vector<int>& getCurrentStacks() const override;
    const AllPlayersRoundActions& getActionHistory() const override;

private:
    const RoundView* round_view_;
};

#include "round_view/round_infoset.hpp"
