#if 0 // disable file

#include "solver/game_node/round_node.h"
#include "solver/game_node/action_id_as_chips_rules.h"
#include "abstract/regret_data/regret_data_utils.h"
#include <iostream>
#include <iomanip>
#include <cmath>

using namespace std;

struct RegretMetrics {
    size_t num_infosets;
    double avg_positive_regret;
    double max_regret;
    double min_regret;
    int total_actions;
    size_t total_visits;
    size_t min_visits;
    size_t max_visits;
    double avg_visits;
};

RegretMetrics calculateRegretMetrics(
    const RegretDataMap<size_t>& regret_data,
    const ExternalSamplingCFR::InfoSetMetaMap& infoset_meta
) {
    RegretMetrics metrics{};
    metrics.num_infosets = regret_data.size();
    metrics.max_regret = -numeric_limits<double>::infinity();
    metrics.min_regret = numeric_limits<double>::infinity();

    double sum_positive = 0.0;

    for (const auto& [hash, regret] : regret_data) {
        const vector<double>& regret_sum = regret.getRegretSum();
        
        for (double r : regret_sum) {
            metrics.total_actions++;
            
            if (r > 0) {
                sum_positive += r;
            }
            
            metrics.max_regret = max(metrics.max_regret, r);
            metrics.min_regret = min(metrics.min_regret, r);
        }
    }

    metrics.min_visits = numeric_limits<size_t>::max();
    metrics.max_visits = 0;
    for (const auto& [hash, meta] : infoset_meta) {
        metrics.total_visits += meta.visit_count;
        metrics.min_visits = min(metrics.min_visits, meta.visit_count);
        metrics.max_visits = max(metrics.max_visits, meta.visit_count);
    }

    if (metrics.num_infosets > 0) {
        metrics.avg_visits = static_cast<double>(metrics.total_visits) / metrics.num_infosets;
        metrics.avg_positive_regret = sum_positive / metrics.num_infosets;
    }

    return metrics;
}

int main(int argc, char** argv) {
    int n_iterations = 100000;
    int print_every = 1000;

    if (argc >= 2) {
        n_iterations = atoi(argv[1]);
    }
    if (argc >= 3) {
        print_every = atoi(argv[2]);
    }

    ActionIdAsChipsMapper::BetSizeRules bet_size_rules;
    bet_size_rules.preflop_bet_sizes_bb = {2.0, 3};
    bet_size_rules.flop_bet_sizes_p_pot = {0.33};
    bet_size_rules.turn_bet_sizes_p_pot = {0.33};
    bet_size_rules.river_bet_sizes_p_pot = {0.33};

    bet_size_rules.preflop_raise_size_p_bet = {3.0};
    bet_size_rules.flop_raise_size_p_bet = {3.0};
    bet_size_rules.turn_raise_size_p_bet = {3.0};
    bet_size_rules.river_raise_size_p_bet = {3.0};

    bet_size_rules.min_spr_for_allin = 0.35;
    bet_size_rules.add_geometric_bet = true;
    bet_size_rules.add_geometric_raise = false;
    bet_size_rules.add_min_raise = false;

    bet_size_rules.epsilon_merge_threshold = 0.05;

    shared_ptr<RoundNode> poker_root_node = make_shared<RoundNode>(
        100, 2, make_shared<ActionIdAsChipsMapper>(bet_size_rules)
    );

    ExternalSamplingCFR cfr(poker_root_node);

    cout << "Starting External Sampling CFR with " << n_iterations << " iterations, printing every " << print_every << " iterations\n";
    cout << string(138, '-') << "\n";
    cout << setw(10) << "Iter" 
         << setw(12) << "Infosets"
         << setw(12) << "Actions"
         << setw(12) << "Visits"
         << setw(10) << "MinVis"
         << setw(10) << "MaxVis"
         << setw(10) << "AvgVis"
         << setw(14) << "Avg(R+)"
         << setw(12) << "Max(R)"
         << setw(12) << "Min(R)"
         << "\n";
    cout << string(138, '-') << "\n";

    for (int i = 1; i <= n_iterations; ++i) {
        int current_player = (i - 1) % 2;
        cfr.runIteration(current_player);

        if (i % print_every == 0 || i == 1 || i == n_iterations) {
            RegretMetrics metrics = calculateRegretMetrics(
                cfr.getRegretDataMap(),
                cfr.getInfoSetMetaMap()
            );
            
            cout << setw(10) << i
                 << setw(12) << metrics.num_infosets
                 << setw(12) << metrics.total_actions
                 << setw(12) << metrics.total_visits
                 << setw(10) << metrics.min_visits
                 << setw(10) << metrics.max_visits
                 << setw(10) << fixed << setprecision(1) << metrics.avg_visits
                 << setw(14) << fixed << setprecision(2) << metrics.avg_positive_regret
                 << setw(12) << fixed << setprecision(2) << metrics.max_regret
                 << setw(12) << fixed << setprecision(2) << metrics.min_regret
                 << "\n";
        }
    }

    cout << string(138, '-') << "\n";
    cout << "Done!\n";

    return 0;
}

#endif // disable file

int main(int, char**) {
    return 0;  // dummy main when file is disabled
}