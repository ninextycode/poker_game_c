#pragma once

#include "solver/basic_note_bet_size_rules.h"
#include <vector>

using namespace std;

class RoundView;



class ActionIdAsChipsMapper : public IBetActionMapper {
public:
    struct BetSizeRules {
        vector<double> preflop_bet_sizes_bb;
        vector<double> flop_bet_sizes_p_pot;
        vector<double> turn_bet_sizes_p_pot;
        vector<double> river_bet_sizes_p_pot;

        vector<double> preflop_raise_size_p_bet;
        vector<double> flop_raise_size_p_bet;
        vector<double> turn_raise_size_p_bet;
        vector<double> river_raise_size_p_bet;
        int n_raises_before_allin = 0;

        double min_spr_for_allin = 0.0;
        bool add_geometric_bet = false;
        bool add_geometric_raise = false;
        bool add_min_raise = false;

        double epsilon_merge_threshold = 0.0;
    };

    ActionIdAsChipsMapper(const BetSizeRules& bet_size_rules);
    ~ActionIdAsChipsMapper() override = default;

    int getBetSize(int action_id, const RoundView& round_view) const override;
    vector<int> getLegalActions(const RoundView& round_view) const override;

private:
    BetSizeRules bet_size_rules_;

    vector<int> getPreflopLegalActions(const RoundView& round_view) const;

    vector<int> getFlopLegalActions(const RoundView& round_view) const;
    vector<int> getTurnLegalActions(const RoundView& round_view) const;
    vector<int> getRiverLegalActions(const RoundView& round_view) const;
    vector<int> getPostflopLegalActions(
        const RoundView& round_view,
        const vector<double>& bet_sizes_p_pot,
        const vector<double>& raise_size_p_bet
    ) const;

    int getGeometricBetSize(const RoundView& round_view) const;

    bool sprAllinLimitReached(int bet_size, const RoundView& round_view) const;

    vector<int> mergeCloseBets(
        const vector<int>& bet_sizes,
        const vector<bool>& must_keep_actions,
        const RoundView& round_view
    ) const;
};
