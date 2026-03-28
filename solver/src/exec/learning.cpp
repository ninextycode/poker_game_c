#include "solver/old/simple_poker_node.h"
#include "kuhn_hand_data/kuhn_round_data.h"
#include "abstract/regret_data/regret_data_utils.h"
#include "cfr/cfr_plus.h"
#include <string>
#include <iostream>
#include <chrono>
#include "abstract/strategy/utils.h"
#include <filesystem>

using namespace std;


int main(int argc, char** argv) {
    int n_steps = 10;
    bool halfstart = false;

    string regretsum_file = "pokerRegretSum.json";
    string strategy_file = "pokerStrategy.json";

    RegretDataMap<string> map_str;
    if (filesystem::exists(regretsum_file) && filesystem::exists(strategy_file)) {
        map_str = regret_data_utils::SaveLoader::loadInfoSetMap<string>(
            regretsum_file, strategy_file
        );
    }
    cout << "CFRPlus<> constructor started" << endl;
    auto start = chrono::high_resolution_clock::now();
    shared_ptr<SimplePokerNode> root_node = make_shared<SimplePokerNode>(
        Round({10, 10}, 1, 2), Stage::TURN
    );
    auto cfr = CFRPlus<string>::Builder()
        .setRootNode(root_node)
        .setInitialEvaluationRun(false)
        .setInitialState(map_str)
        .buildCfr();
    auto end = chrono::high_resolution_clock::now();
    auto duration = chrono::duration_cast<chrono::milliseconds>(end - start);
    cout << "CFRPlus<> constructor took: ";
    cout << duration.count() / 1000.0 << " seconds" << endl;
    cout << "test" << endl;

    double player_0_value = strategy_utils::evaluateNode(
        root_node, cfr.getStrategyInfoSets()
    );
    cout << "player_0_value: " << player_0_value << endl;

    for (int i = 0; i < n_steps; i++) {
        cout << "step " << i + 1 << " of " << n_steps <<" ";
        // training step
        
        // get current infosets
        // all steps used to in cumulative strategy result
        // step 10000 of 10000 sum_positive_instant_regrets 1.78884 player_0_value -0.0543451 (expected -0.0555556)
        // half steps used
        // step 10000 of 10000 sum_positive_instant_regrets 1.78884 player_0_value -0.0555472 (expected -0.0555556)
        cfr.evaluateAndUpdateRegretSum(true, !halfstart || i > n_steps / 2);
        
        auto& step_info_sets = cfr.getStrategyInfoSets();
        
        // evaluate
        auto metric = regret_data_utils::calculateMetric(step_info_sets);
        double player_0_value = strategy_utils::evaluateNode(root_node, step_info_sets);
        cout << "sum_positive_instant_regrets " 
             << metric.sum_positive_instant_regrets 
             << " player_0_value " << player_0_value 
             << " (expected " << -1/18.0 << ")"
             << endl;
    }
    cout << "CFRPlus<> evaluation completed" << endl;

    auto& strategy_info_sets = cfr.getStrategyInfoSets();

    // Save the strategy to files
    regret_data_utils::SaveLoader::saveInfoSetMapRegretSum<>(
        strategy_info_sets, regretsum_file
    );
    regret_data_utils::SaveLoader::saveInfoSetMapStrategy<>(
        strategy_info_sets, strategy_file
    );
    return 0;
}
