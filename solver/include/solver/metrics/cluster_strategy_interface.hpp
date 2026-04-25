#include "solver/metrics/cluster_strategy_interface.h"

#include <atomic>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <utility>

namespace {

inline string formatRoundActionsForLog(const RoundActions& ra) {
    static constexpr const char* kStreet[] = {"PREFLOP", "FLOP", "TURN", "RIVER"};
    ostringstream os;
    for (int i = 0; i < 4; ++i) {
        os << kStreet[i] << ":[";
        const auto& v = ra[static_cast<size_t>(i)];
        for (size_t j = 0; j < v.size(); ++j) {
            if (j != 0) {
                os << ',';
            }
            os << v[j];
        }
        os << "] ";
    }
    return os.str();
}

inline string hexBytes(const vector<byte>& b) {
    ostringstream os;
    os << hex << setfill('0');
    for (byte by : b) {
        os << setw(2) << static_cast<unsigned>(to_integer<unsigned char>(by));
    }
    return os.str();
}

inline string formatClustersAndCanonicals(
    const vector<uint32_t>& clusters,
    const vector<uint64_t>& canon_ids
) {
    ostringstream os;
    for (size_t i = 0; i < clusters.size(); ++i) {
        if (i != 0) {
            os << ' ';
        }
        const Stage obs = static_cast<Stage>(static_cast<int>(Stage::PREFLOP) + static_cast<int>(i));
        os << to_string(obs) << "=cluster " << clusters[i] << " canon_id=" << canon_ids[i];
    }
    return os.str();
}

}  // namespace

template <CardsInterfaceConcept CI>
ClusterStrategyInterface<CI>::ClusterStrategyInterface(
    InfoSetRegretMap<SKey>&& strategy_map,
    shared_ptr<CardsClusterMap> cards_cluster_map
) :
    strategy_map_(std::move(strategy_map)),
    cards_cluster_map_(std::move(cards_cluster_map))
{
}

template <CardsInterfaceConcept CI>
StrategyEntry ClusterStrategyInterface<CI>::getStrategy(
    Stage stage,
    const RoundActions& action_history,
    const CI& cards_interface
) {
    vector<uint32_t> clusters_on_observed_stages;
    vector<uint64_t> canonical_ids_on_observed_stages;
    for (Stage s = Stage::PREFLOP; s <= stage; s = Stage(s + 1)) {
        uint64_t canonical_id = cards_interface.getStageIndepCanonicalId(s);
        uint32_t cluster_id = cards_cluster_map_->getClusterByKey(s, canonical_id);
        clusters_on_observed_stages.push_back(cluster_id);
        canonical_ids_on_observed_stages.push_back(canonical_id);
    }
    ClusterCardsKey ckey = ClusterCardsKey(clusters_on_observed_stages);
    HashActionKey akey = HashActionKey::fromRoundActions(action_history);
    SKey skey = SKey(ckey, akey);

    auto it = strategy_map_.find(skey);

    
    if (it == strategy_map_.end()) {
        /*
        int n_flop_actions = action_history[static_cast<size_t>(Stage::FLOP)].size();

        if (n_flop_actions == 0) {
            static atomic<bool> first_strategy_miss_logged{false};
            if (!first_strategy_miss_logged.exchange(true)) {
                cerr << "\n[cluster_strategy] first strategy map miss (key not in regret snapshot)\n"
                    << "  current_stage = " << to_string(stage) << "\n"
                    << "  combined_key_hash (int) = " << skey.getHash() << "\n"
                    << "  cluster_cards_key_hash (int) = " << ckey.getHash() << "\n"
                    << "  hash_action_key_hash (int) = " << akey.getHash() << "\n"
                    << "  clusters_and_canonical_by_observed_stage: "
                    << formatClustersAndCanonicals(clusters_on_observed_stages, canonical_ids_on_observed_stages)
                    << "\n"
                    << "  round_actions_action_ids=" << formatRoundActionsForLog(akey.getActionHistory()) << "\n"
                    << flush;
            }
        }

        if (n_flop_actions == 1) {
            static atomic<bool> first_strategy_miss_logged{false};
            if (!first_strategy_miss_logged.exchange(true)) {
                cerr << "\n[cluster_strategy] first strategy map miss (key not in regret snapshot)\n"
                    << "  current_stage = " << to_string(stage) << "\n"
                    << "  combined_key_hash (int) = " << skey.getHash() << "\n"
                    << "  cluster_cards_key_hash (int) = " << ckey.getHash() << "\n"
                    << "  hash_action_key_hash (int) = " << akey.getHash() << "\n"
                    << "  clusters_and_canonical_by_observed_stage: "
                    << formatClustersAndCanonicals(clusters_on_observed_stages, canonical_ids_on_observed_stages)
                    << "\n"
                    << "  round_actions_action_ids=" << formatRoundActionsForLog(akey.getActionHistory()) << "\n"
                    << flush;
            }
        }
        */

        return StrategyInterface<CI>::empty_strategy_entry_;
    }
    RegretData& regret_data = it->second;
    
    return StrategyEntry{regret_data.getCumulativeStrategy(), true};
}