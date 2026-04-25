#pragma once

#include "hand_data/stage.h"
#include <cstddef>
#include <string_view>
#include <nlohmann/json.hpp>
#include <vector>

using namespace std;
using json = nlohmann::json;
class RoundView;

class ActionIdAsChipsMapper {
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

        double min_spr_for_allin = 0.0;
        bool add_geometric_bet = false;
        bool add_geometric_raise = false;
        bool add_min_raise = false;

        // -1 means no limit
        int max_preflop_n_bet = -1;
        int max_flop_n_raise = -1;
        int max_turn_n_raise = -1;
        int max_river_n_raise = -1;

        int getStageMaxNRaises(Stage stage) const;

        // percentage of pot to merge close bets
        double epsilon_merge_threshold = 0.0;

        bool operator==(const BetSizeRules&) const = default;

        /// Written to JSON field `"id"`; `from_json` throws if missing or mismatched (guards wrong schema).
        static constexpr string_view k_json_format_id = "ActionIdAsChipsBetSizeRules.v1";

        vector<byte> serialize() const;
        static BetSizeRules deserialize(const vector<byte>& buf);

        json to_json() const;
        static BetSizeRules from_json(const json& j);
    };

    // for preflop returns largest n-bet (3-bet, 4-bet etc), number of bet raises counting bb (but not sb)
    // for flop, turn, river returns number of raises counting from the first bet
    // so 1 is for single bet, 2 for single bet + raise, 3 for single bet, raise, re-raise
    static int getNBetLevel(const RoundView& round_view);

    ActionIdAsChipsMapper(const BetSizeRules& bet_size_rules);
    ~ActionIdAsChipsMapper() = default;

    int getBetSize(int action_id, const RoundView& round_view) const;
    vector<int> getLegalActions(const RoundView& round_view) const;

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
