#include "solver/game_node/action_id_as_chips_rules.h"
#include "solver/serialization/binary_utils.h"
#include "round_view/round_view.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <stdexcept>
#include <string>


vector<byte> ActionIdAsChipsMapper::BetSizeRules::serialize() const {
    vector<byte> buf;

    BinaryUtils::appendVec(buf, preflop_bet_sizes_bb);
    BinaryUtils::appendVec(buf, flop_bet_sizes_p_pot);
    BinaryUtils::appendVec(buf, turn_bet_sizes_p_pot);
    BinaryUtils::appendVec(buf, river_bet_sizes_p_pot);

    BinaryUtils::appendVec(buf, preflop_raise_size_p_bet);
    BinaryUtils::appendVec(buf, flop_raise_size_p_bet);
    BinaryUtils::appendVec(buf, turn_raise_size_p_bet);
    BinaryUtils::appendVec(buf, river_raise_size_p_bet);

    BinaryUtils::append<double>(buf, min_spr_for_allin);
    BinaryUtils::append<bool>(buf, add_geometric_bet);
    BinaryUtils::append<bool>(buf, add_geometric_raise);
    BinaryUtils::append<bool>(buf, add_min_raise);

    BinaryUtils::append<int>(buf, max_preflop_n_bet);
    BinaryUtils::append<int>(buf, max_flop_n_raise);
    BinaryUtils::append<int>(buf, max_turn_n_raise);
    BinaryUtils::append<int>(buf, max_river_n_raise);

    BinaryUtils::append<double>(buf, epsilon_merge_threshold);

    return buf;
}

ActionIdAsChipsMapper::BetSizeRules ActionIdAsChipsMapper::BetSizeRules::deserialize(const vector<byte>& buf) {
    size_t idx = 0;
    BetSizeRules r;

    r.preflop_bet_sizes_bb   = BinaryUtils::readVec<double>(buf, idx);
    r.flop_bet_sizes_p_pot   = BinaryUtils::readVec<double>(buf, idx);
    r.turn_bet_sizes_p_pot   = BinaryUtils::readVec<double>(buf, idx);
    r.river_bet_sizes_p_pot  = BinaryUtils::readVec<double>(buf, idx);

    r.preflop_raise_size_p_bet = BinaryUtils::readVec<double>(buf, idx);
    r.flop_raise_size_p_bet    = BinaryUtils::readVec<double>(buf, idx);
    r.turn_raise_size_p_bet    = BinaryUtils::readVec<double>(buf, idx);
    r.river_raise_size_p_bet   = BinaryUtils::readVec<double>(buf, idx);

    r.min_spr_for_allin     = BinaryUtils::read<double>(buf, idx);
    r.add_geometric_bet     = BinaryUtils::read<bool>(buf, idx);
    r.add_geometric_raise   = BinaryUtils::read<bool>(buf, idx);
    r.add_min_raise         = BinaryUtils::read<bool>(buf, idx);

    r.max_preflop_n_bet     = BinaryUtils::read<int>(buf, idx);
    r.max_flop_n_raise      = BinaryUtils::read<int>(buf, idx);
    r.max_turn_n_raise      = BinaryUtils::read<int>(buf, idx);
    r.max_river_n_raise     = BinaryUtils::read<int>(buf, idx);

    r.epsilon_merge_threshold = BinaryUtils::read<double>(buf, idx);

    return r;
}

json ActionIdAsChipsMapper::BetSizeRules::to_json() const {
    return {
        {"id", string(k_json_format_id)},
        {"preflop_bet_sizes_bb", preflop_bet_sizes_bb},
        {"flop_bet_sizes_p_pot", flop_bet_sizes_p_pot},
        {"turn_bet_sizes_p_pot", turn_bet_sizes_p_pot},
        {"river_bet_sizes_p_pot", river_bet_sizes_p_pot},
        {"preflop_raise_size_p_bet", preflop_raise_size_p_bet},
        {"flop_raise_size_p_bet", flop_raise_size_p_bet},
        {"turn_raise_size_p_bet", turn_raise_size_p_bet},
        {"river_raise_size_p_bet", river_raise_size_p_bet},
        {"min_spr_for_allin", min_spr_for_allin},
        {"add_geometric_bet", add_geometric_bet},
        {"add_geometric_raise", add_geometric_raise},
        {"add_min_raise", add_min_raise},
        {"max_preflop_n_bet", max_preflop_n_bet},
        {"max_flop_n_raise", max_flop_n_raise},
        {"max_turn_n_raise", max_turn_n_raise},
        {"max_river_n_raise", max_river_n_raise},
        {"epsilon_merge_threshold", epsilon_merge_threshold},
    };
}

ActionIdAsChipsMapper::BetSizeRules ActionIdAsChipsMapper::BetSizeRules::from_json(const json& j) {
    if (!j.contains("id") || !j.at("id").is_string()) {
        throw runtime_error(
            "BetSizeRules::from_json: missing or non-string \"id\" (not ActionIdAsChipsMapper betting rules JSON)"
        );
    }
    const string got_id = j.at("id").get<string>();
    if (got_id != string(k_json_format_id)) {
        throw runtime_error(
            "BetSizeRules::from_json: wrong \"id\" (expected \"" + string(k_json_format_id) + "\", got \""
            + got_id + "\")"
        );
    }
    BetSizeRules r;
    r.preflop_bet_sizes_bb   = j.at("preflop_bet_sizes_bb").get<vector<double>>();
    r.flop_bet_sizes_p_pot   = j.at("flop_bet_sizes_p_pot").get<vector<double>>();
    r.turn_bet_sizes_p_pot   = j.at("turn_bet_sizes_p_pot").get<vector<double>>();
    r.river_bet_sizes_p_pot  = j.at("river_bet_sizes_p_pot").get<vector<double>>();
    r.preflop_raise_size_p_bet = j.at("preflop_raise_size_p_bet").get<vector<double>>();
    r.flop_raise_size_p_bet    = j.at("flop_raise_size_p_bet").get<vector<double>>();
    r.turn_raise_size_p_bet    = j.at("turn_raise_size_p_bet").get<vector<double>>();
    r.river_raise_size_p_bet   = j.at("river_raise_size_p_bet").get<vector<double>>();
    r.min_spr_for_allin        = j.at("min_spr_for_allin").get<double>();
    r.add_geometric_bet        = j.at("add_geometric_bet").get<bool>();
    r.add_geometric_raise      = j.at("add_geometric_raise").get<bool>();
    r.add_min_raise            = j.at("add_min_raise").get<bool>();
    r.max_preflop_n_bet        = j.at("max_preflop_n_bet").get<int>();
    r.max_flop_n_raise         = j.at("max_flop_n_raise").get<int>();
    r.max_turn_n_raise         = j.at("max_turn_n_raise").get<int>();
    r.max_river_n_raise        = j.at("max_river_n_raise").get<int>();
    r.epsilon_merge_threshold  = j.at("epsilon_merge_threshold").get<double>();
    return r;
}

int ActionIdAsChipsMapper::BetSizeRules::getStageMaxNRaises(Stage stage) const {
    switch (stage) {
        case Stage::PREFLOP:
            throw logic_error("Preflop does not have max number of raises, use max_preflop_n_bet instead");
        case Stage::FLOP:
            return max_flop_n_raise;
        case Stage::TURN:
            return max_turn_n_raise;
        case Stage::RIVER:
            return max_river_n_raise;
        default:
            throw logic_error("Invalid stage");
    }
}

// Counts how many times max(per-player chips this street) strictly increases. Replays voluntary
// increments in order onto getVoluntaryActionHistoryPlayerIdx().
// Preflop: 1 = BB (open), 2 = 3-bet, 3 = 4-bet, ...  Postflop: 1 = first bet, 2 = bet+raise, ...
// Preflop assumes blinds are posted, baseline uses nominal SB/BB once each blind is posted (not chip-capped all-in amounts).
int ActionIdAsChipsMapper::getNBetLevel(const RoundView& round_view) {
    const Stage stage = round_view.getCurrentStage();

    const vector<int>& increments = round_view.getVoluntaryActionHistory()[stage];
    const vector<int>& seats = round_view.getVoluntaryActionHistoryPlayerIdx()[stage];
    const int n_players = round_view.getNumberOfPlayers();
    const int n = static_cast<int>(increments.size());

    vector<int> total_bets_after_action(n_players, 0);
    if (stage == Stage::PREFLOP) {
        const int sb_i = round_view.getSmallBlindPlayerIdx();
        const int bb_i = round_view.getBigBlindPlayerIdx();
        total_bets_after_action[sb_i] = round_view.getSmallBlindValue();
        total_bets_after_action[bb_i] = round_view.getBigBlindValue();
    }

    int max_facing_bet = 0;
    int level = 0;
    if (stage == Stage::PREFLOP) {
        // preflop baseline is 1 bet level (BB)
        level = 1;
        max_facing_bet = round_view.getBigBlindValue();
    }

    for (int action_idx = 0; action_idx < n; ++action_idx) {
        const int t = increments[action_idx];
        if (t < 0) { // negative increment means fold
            continue;
        }
        const int s = seats[action_idx];
        total_bets_after_action[s] += t;
        if (total_bets_after_action[s] > max_facing_bet) {
            max_facing_bet = total_bets_after_action[s];
            ++level;
        }
    }

    return level;
}

ActionIdAsChipsMapper::ActionIdAsChipsMapper(const BetSizeRules& bet_size_rules) :
    bet_size_rules_(bet_size_rules) 
{
    // sort vectors
    sort(bet_size_rules_.preflop_bet_sizes_bb.begin(), bet_size_rules_.preflop_bet_sizes_bb.end());
    sort(bet_size_rules_.flop_bet_sizes_p_pot.begin(), bet_size_rules_.flop_bet_sizes_p_pot.end());
    sort(bet_size_rules_.turn_bet_sizes_p_pot.begin(), bet_size_rules_.turn_bet_sizes_p_pot.end());
    sort(bet_size_rules_.river_bet_sizes_p_pot.begin(), bet_size_rules_.river_bet_sizes_p_pot.end());
    
    sort(bet_size_rules_.preflop_raise_size_p_bet.begin(), bet_size_rules_.preflop_raise_size_p_bet.end());
    sort(bet_size_rules_.flop_raise_size_p_bet.begin(), bet_size_rules_.flop_raise_size_p_bet.end());
    sort(bet_size_rules_.turn_raise_size_p_bet.begin(), bet_size_rules_.turn_raise_size_p_bet.end());
    sort(bet_size_rules_.river_raise_size_p_bet.begin(), bet_size_rules_.river_raise_size_p_bet.end());
}


int ActionIdAsChipsMapper::getBetSize(
    int action_id, const RoundView& /* round_view */
) const {
    return action_id;
}


vector<int> ActionIdAsChipsMapper::getLegalActions(
    const RoundView& round_view
) const {
    switch (round_view.getCurrentStage()) {
    case Stage::PREFLOP:
        return getPreflopLegalActions(round_view);
    case Stage::FLOP:
        return getFlopLegalActions(round_view);
    case Stage::TURN:
        return getTurnLegalActions(round_view);
    case Stage::RIVER:
        return getRiverLegalActions(round_view);
    default:
        throw logic_error("Invalid stage for legal actions");
    }
}

vector<int> ActionIdAsChipsMapper::getPreflopLegalActions(
    const RoundView& round_view
) const {
    vector<int> legal_actions;
    vector<bool> must_keep_actions;

    int to_call = round_view.getCurrentPlayerValueToCall();
    if (to_call != 0) { 
        legal_actions.push_back(-1);
        must_keep_actions.push_back(true);
    }  // fold
    legal_actions.push_back(to_call); // call/check
    must_keep_actions.push_back(true);

    int effective_stack = round_view.getCurrentPlayerEffectiveStack();
    int actual_stack = round_view.getCurrentPlayerStackChips();
    bool call_is_allin = to_call >= effective_stack;
    if (call_is_allin || round_view.onlyCallOrFold()) { return legal_actions; }

    int min_raise = round_view.getCurrentPlayerMinRaisePutIn();
    bool is_raise = round_view.currentPlayerFacingRaise();

    legal_actions.push_back(actual_stack); // allin
    must_keep_actions.push_back(true);

    bool min_raise_is_allin = min_raise >= effective_stack; // no raise besides allin possible
    if (min_raise_is_allin) { return legal_actions; }

    if (bet_size_rules_.max_preflop_n_bet >= 0) {
        // stop too many raises
        int n_bets = getNBetLevel(round_view);
        if (n_bets >= bet_size_rules_.max_preflop_n_bet) { return legal_actions; }
    }

    bool min_raise_added = false;
    if (bet_size_rules_.add_min_raise) {
        legal_actions.push_back(min_raise); // min raise
        must_keep_actions.push_back(true);
        min_raise_added = true;
    }

    const vector<double>& bet_sizes_relative = is_raise ? \
        bet_size_rules_.preflop_raise_size_p_bet : bet_size_rules_.preflop_bet_sizes_bb;

    for (double bet_size_relative : bet_sizes_relative) {
        int total_bet_after_action = 0;
        int already_bet = round_view.getCurrentPlayerCurrentStageBet();
        if (is_raise) {
            int facing_bet = to_call + already_bet;
            total_bet_after_action = int(round(bet_size_relative * facing_bet));
        } else {
            int bb_value = round_view.getBigBlindValue();
            total_bet_after_action = int(round(bet_size_relative * bb_value));
        }
        int bet_size = total_bet_after_action - already_bet;

        if (sprAllinLimitReached(bet_size, round_view)) { break; }

        if (bet_size <= min_raise && !min_raise_added) {
            legal_actions.push_back(min_raise);
            must_keep_actions.push_back(true);
            min_raise_added = true;
        } else if (bet_size > min_raise) {
            legal_actions.push_back(bet_size);
            must_keep_actions.push_back(false);
        }
    }

    if (bet_size_rules_.epsilon_merge_threshold > 0.0) {
        legal_actions = mergeCloseBets(legal_actions, must_keep_actions, round_view);
    }
    return legal_actions;
}

vector<int> ActionIdAsChipsMapper::getPostflopLegalActions(
    const RoundView& round_view,
    const vector<double>& bet_sizes_p_pot,
    const vector<double>& raise_size_p_bet
) const {
    vector<int> legal_actions;
    vector<bool> must_keep_actions;

    int to_call = round_view.getCurrentPlayerValueToCall();
    if (to_call != 0) { 
        legal_actions.push_back(-1);
        must_keep_actions.push_back(true);
    } // fold
    legal_actions.push_back(to_call); // call/check
    must_keep_actions.push_back(true);

    int effective_stack = round_view.getCurrentPlayerEffectiveStack();
    int actual_stack = round_view.getCurrentPlayerStackChips();
    bool call_is_allin = to_call >= effective_stack;
    if (call_is_allin || round_view.onlyCallOrFold()) { return legal_actions; }

    legal_actions.push_back(actual_stack); // allin
    must_keep_actions.push_back(true);

    bool is_raise = round_view.currentPlayerFacingRaise();
    int min_raise = round_view.getCurrentPlayerMinRaisePutIn();
    bool min_raise_is_allin = min_raise >= effective_stack;
    if (min_raise_is_allin) { return legal_actions; } // no raise besides allin possible

    Stage stage = round_view.getCurrentStage();
    int max_n_raises = bet_size_rules_.getStageMaxNRaises(stage);
    if (max_n_raises >= 0) { // stop too many raises
        int n_bets = getNBetLevel(round_view);
        int n_raises = n_bets - 1; // first bet is not a raise
        if (n_raises >= max_n_raises) { return legal_actions; }
    }

    bool min_raise_added = false;
    if (bet_size_rules_.add_min_raise) {
        legal_actions.push_back(min_raise); // min raise
        must_keep_actions.push_back(true);
        min_raise_added = true;
    }

    bool geometric_bet_added = false;
    int geometric_bet_size = 0;

    bool correct_stage_for_geometric_bet = \
        round_view.getCurrentStage() == Stage::FLOP
        || round_view.getCurrentStage() == Stage::TURN;

    bool try_add_geometric_bet = \
        (
            (is_raise && bet_size_rules_.add_geometric_raise)
            || (!is_raise && bet_size_rules_.add_geometric_bet)
        ) \
        && correct_stage_for_geometric_bet;

    if (try_add_geometric_bet) {
        geometric_bet_size = getGeometricBetSize(round_view);
    }

    const vector<double>& bet_sizes_relative = is_raise ? raise_size_p_bet : bet_sizes_p_pot;
    for (double bet_size_relative : bet_sizes_relative) {
        int total_bet_after_action = 0;
        int already_bet = round_view.getCurrentPlayerCurrentStageBet();
        if (is_raise) {
            int facing_bet = to_call + already_bet;
            total_bet_after_action = int(round(bet_size_relative * facing_bet));
        } else {
            int pot = round_view.getTotalPotChips();
            total_bet_after_action = int(round(bet_size_relative * pot));
        }
        int bet_size = total_bet_after_action - already_bet;

        if (sprAllinLimitReached(bet_size, round_view)) {
            break;
        }

        if (bet_size <= min_raise && !min_raise_added) {
            legal_actions.push_back(min_raise);
            must_keep_actions.push_back(true);
            min_raise_added = true;
            if (try_add_geometric_bet && geometric_bet_size <= min_raise) {
                geometric_bet_added = true;
            }

        } else if (bet_size > min_raise) {
            legal_actions.push_back(bet_size);
            must_keep_actions.push_back(false);
            if (try_add_geometric_bet && bet_size == geometric_bet_size) {
                geometric_bet_added = true;
            }
        }
    }

    if (try_add_geometric_bet && !geometric_bet_added) {
        if (geometric_bet_size < min_raise && !min_raise_added) {
            // add min raise as a geometric bet
            legal_actions.push_back(min_raise);
            must_keep_actions.push_back(true);
        } else {
            // add geometric bet
            if (!sprAllinLimitReached(geometric_bet_size, round_view)) {
                // if geometric bet is allin, do not add it        
                legal_actions.push_back(geometric_bet_size);
                must_keep_actions.push_back(true);
            }
        }
    }

    if (bet_size_rules_.epsilon_merge_threshold > 0.0) {
        legal_actions = mergeCloseBets(legal_actions, must_keep_actions, round_view);
    }
    return legal_actions;
}


vector<int> ActionIdAsChipsMapper::getFlopLegalActions(
    const RoundView& round_view
) const {
    return getPostflopLegalActions(
        round_view, bet_size_rules_.flop_bet_sizes_p_pot, bet_size_rules_.flop_raise_size_p_bet
    );
}

vector<int> ActionIdAsChipsMapper::getTurnLegalActions(
    const RoundView& round_view
) const {
    return getPostflopLegalActions(
        round_view, bet_size_rules_.turn_bet_sizes_p_pot, bet_size_rules_.turn_raise_size_p_bet
    );
}

vector<int> ActionIdAsChipsMapper::getRiverLegalActions(
    const RoundView& round_view
) const {
    return getPostflopLegalActions(
        round_view, bet_size_rules_.river_bet_sizes_p_pot, bet_size_rules_.river_raise_size_p_bet
    );
}

bool ActionIdAsChipsMapper::sprAllinLimitReached(
    int bet_size, const RoundView& round_view
) const {
    // heads-up formula - heuristic to limit close-to-allin bets
    
    int effective_stack = round_view.getCurrentPlayerEffectiveStack();
    if (effective_stack <= bet_size) { return true; }
    int pot = round_view.getTotalPotChips();
    int bet_to_call = round_view.getCurrentPlayerValueToCall();
    int stack_after_bet = effective_stack - bet_size;
    int pot_after_bet_called = pot + bet_size + (bet_size - bet_to_call);
    double spr_after_bet_called = double(stack_after_bet) / pot_after_bet_called;
    return spr_after_bet_called <= bet_size_rules_.min_spr_for_allin;
}

int ActionIdAsChipsMapper::getGeometricBetSize(
    const RoundView& round_view
) const {
    Stage stage = round_view.getCurrentStage();
    double n_streets_remains = 0;
    switch (stage) {
    case Stage::FLOP:
        n_streets_remains = 3; break;
    case Stage::TURN:
        n_streets_remains = 2; break;
    default:
        throw logic_error(
            string("Invalid stage ") + to_string(stage) + " for geometric bet sizes"
        );
    }

    double stack = round_view.getCurrentPlayerEffectiveStack();
    double pot = round_view.getTotalPotChips();
    double to_call = round_view.getCurrentPlayerValueToCall();
    stack = stack - to_call;
    pot = pot + to_call;

    double base = 1.0 + 2.0 * (stack / pot);
    double pot_fraction = (pow(base, 1.0 / n_streets_remains) - 1.0) / 2.0;

    int extra_chips_over_call = int(round(pot_fraction * pot));
    int bet_size = extra_chips_over_call + to_call;
    return bet_size;
}

vector<int> ActionIdAsChipsMapper::mergeCloseBets(
    const vector<int>& bet_sizes,
    const vector<bool>& must_keep_actions,
    const RoundView& round_view
) const {
    int pot = round_view.getTotalPotChips();
    double threshold = bet_size_rules_.epsilon_merge_threshold * pot;

    // Create pairs of (bet_size, must_keep) and sort by bet_size
    vector<pair<int, bool>> actions;
    for (size_t i = 0; i < bet_sizes.size(); i++) {
        actions.push_back({bet_sizes[i], must_keep_actions[i]});
    }
    sort(actions.begin(), actions.end());

    // Repeatedly find and merge the smallest gap
    while (actions.size() > 1) {
        // Find the smallest mergeable gap (at least one side is not must_keep)
        int smallest_gap_idx = -1;
        int smallest_gap = INT_MAX;
        
        for (size_t i = 0; i + 1 < actions.size(); i++) {
            int gap = actions[i + 1].first - actions[i].first;
            if (gap <= threshold && gap < smallest_gap) {
                // Can only merge if at least one is not must_keep
                bool must_keep_left = actions[i].second;
                bool must_keep_right = actions[i + 1].second;
                if (!(must_keep_left && must_keep_right)) {
                    smallest_gap = gap;
                    smallest_gap_idx = i;
                }
            }
        }
        
        if (smallest_gap_idx == -1) break;  // No more merges possible
        
        // Remove the non-must_keep action; if neither is must_keep, remove the smaller (left)
        size_t idx_to_remove;
        bool must_keep_left = actions[smallest_gap_idx].second;
        if (must_keep_left) {  // left must keep, remove right
            idx_to_remove = smallest_gap_idx + 1;
        } else {  // left not must keep, remove left (keeps larger value if tie)
            idx_to_remove = smallest_gap_idx;
        }
        actions.erase(actions.begin() + idx_to_remove);
    }

    // Extract just the bet sizes
    vector<int> result;
    for (const auto& action : actions) {
        result.push_back(action.first);
    }
    return result;
}