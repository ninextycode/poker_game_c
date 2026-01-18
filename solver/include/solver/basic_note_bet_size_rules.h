#pragma once

#include "solver/i_note_bet_size_rules.h"
#include <stdexcept>
#include <vector>

using namespace std;

class RoundView;

class BasicNoteBetSizeMapper : public IBetActionMapper {
public:
    static constexpr int CHECK_FOLD_ACTION_ID = 0;
    static constexpr int CALL_ACTION_ID = 1;
    static constexpr int ALLIN_ACTION_ID = 2;
    static constexpr int MIN_RAISE_ACTION_ID = 3;
    static constexpr int GEOMETRIC_BET_ACTION_ID = 4;
    static constexpr int CUSTOM_BET_START_ACTION_ID = 100;

    BasicNoteBetSizeMapper() { throw std::logic_error("BasicNoteBetSizeMapper is disabled"); };
    ~BasicNoteBetSizeMapper() override = default;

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

    int getBetSize(int action_id, const RoundView& round_view) const override;
    int getPreflopBetSize(int action_id, const RoundView& round_view) const;
    int getFlopBetSize(int action_id, const RoundView& round_view) const;
    int getTurnBetSize(int action_id, const RoundView& round_view) const;
    int getRiverBetSize(int action_id, const RoundView& round_view) const;

    vector<int> getLegalActions(const RoundView& round_view) const override;
    vector<int> getPreflopLegalActions(const RoundView& round_view) const;
    vector<int> getFlopLegalActions(const RoundView& round_view) const;
    vector<int> getTurnLegalActions(const RoundView& round_view) const;
    vector<int> getRiverLegalActions(const RoundView& round_view) const;

protected:
    int getPostflopBetSize(
        int action_id,
        const RoundView& round_view,
        const vector<double>& bet_sizes_p_pot,
        const vector<double>& raise_size_p_bet
    ) const;

    int getPreflopCustomBetSize(int bet_id, const RoundView& round_view) const;
    int getPreflopCustomBetOrRaiseSize(
        int bet_id,
        const RoundView& round_view,
        const vector<double>& bet_sizes_p_pot,
        const vector<double>& raise_size_p_bet,
        bool is_raise
    ) const;

    int getPostflopCustomBetSize(
        int bet_id,
        const RoundView& round_view,
        const vector<double>& bet_sizes_p_pot
    ) const;
    int getCustomRaiseSize(
        int bet_id,
        const RoundView& round_view,
        const vector<double>& raise_size_p_bet
    ) const;
    int getPostflopCustomBetOrRaiseSize(
        int bet_id,
        const RoundView& round_view,
        const vector<double>& bet_sizes_p_pot,
        const vector<double>& raise_size_p_bet,
        bool is_raise
    ) const;

    vector<int> getPostflopLegalActions(
        const RoundView& round_view,
        const vector<double>& bet_sizes_p_pot,
        const vector<double>& raise_size_p_bet
    ) const;

    int getBasicBetSize(int action_id, const RoundView& round_view) const;

    int getGeometricBetSize(const RoundView& round_view) const;

    bool sprAllinLimitReached(int bet_size, const RoundView& round_view) const;
};
