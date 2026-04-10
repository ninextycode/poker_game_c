#include "solver/game_node/action_id_as_chips_rules.h"
#include "solver/mccfr/hollow_mccfr.h"
#include "solver/binary_utils/serialization_utils.h"
#include "solver/hollow_node/hollow_tree_builder.h"
#include "solver/infoset_data/cards_cluster_map.h"
#include "solver/infoset_data/cluster_cards_key_factory.h"
#include "solver/game_node/round_node.h"
#include "solver/round_cards/card_sampler.h"
#include "solver/round_cards/hand_range.h"
#include "solver/round_cards/round_cards.h"
#include "hand_data/card.h"
#include "hand_data/stage.h"

#include <CLI/CLI.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <deque>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

using namespace std;

namespace {


constexpr int kSixMaxPlayers = 6;


struct RegretMetrics {
    size_t num_infosets = 0;
    double avg_positive_regret = 0.0;
    double max_regret = 0.0;
    double min_regret = 0.0;
    int total_actions = 0;
};

RegretMetrics calculateRegretMetrics(
    const InfoSetRegretMap<HollowMCCFR::ISKey>& regret_data
) {
    RegretMetrics metrics{};
    metrics.num_infosets = regret_data.size();

    double sum_positive = 0.0;
    bool have_regret = false;

    for (const auto& [_, regret] : regret_data) {
        const vector<double>& regret_sum = regret.getRegretSum();

        for (double r : regret_sum) {
            ++metrics.total_actions;

            if (r > 0) {
                sum_positive += r;
            }

            if (!have_regret) {
                metrics.max_regret = r;
                metrics.min_regret = r;
                have_regret = true;
            } else {
                metrics.max_regret = max(metrics.max_regret, r);
                metrics.min_regret = min(metrics.min_regret, r);
            }
        }
    }

    if (metrics.num_infosets > 0) {
        metrics.avg_positive_regret = sum_positive
            / static_cast<double>(metrics.num_infosets);
    }

    return metrics;
}

ActionIdAsChipsMapper::BetSizeRules makeTwoPlayerPostflopBetRules() {
    ActionIdAsChipsMapper::BetSizeRules rules;
    rules.preflop_bet_sizes_bb = {3.0};
    rules.flop_bet_sizes_p_pot = {0.33, 0.75};
    rules.turn_bet_sizes_p_pot = {0.66, 1.25};
    rules.river_bet_sizes_p_pot = {0.66, 1.25};

    rules.preflop_raise_size_p_bet = {3.0};
    rules.flop_raise_size_p_bet = {3.0};
    rules.turn_raise_size_p_bet = {3.0};
    rules.river_raise_size_p_bet = {3.0};

    rules.epsilon_merge_threshold = 0.1;
    rules.min_spr_for_allin = 0.4;
    rules.add_geometric_bet = true;
    rules.add_geometric_raise = false;
    rules.add_min_raise = false;

    rules.max_preflop_n_bet = 4;
    rules.max_flop_n_raise = 2;
    rules.max_turn_n_raise = 2;
    rules.max_river_n_raise = 2;

    return rules;
}

void saveRegretDataBin(
    const filesystem::path& output_dir,
    int iter,
    const InfoSetRegretMap<HollowMCCFR::ISKey>& regret_data
) {
    ostringstream name;
    name << "regret_data_" << setfill('0') << setw(8) << iter << ".bin";
    const filesystem::path path = output_dir / name.str();
    ofstream out(path, ios::binary);
    if (!out) {
        cerr << "Failed to open " << path << " for writing\n";
        exit(1);
    }
    SerializationUtils::serializeInfoSetRegretMap(regret_data, out);
}


/** UTG open (first-in 3bb): value-heavy. */
unordered_map<string, double> makeUTGOpenRangeWeights() {
    unordered_map<string, double> data;
    data["66"] = 0.25;
    data["77"] = 1;
    data["88"] = 1;
    data["98s"] = 0.25;
    data["99"] = 1;
    data["A3s"] = 1;
    data["A4s"] = 1;
    data["A5s"] = 1;
    data["A6s"] = 1;
    data["A7s"] = 1;
    data["A8s"] = 1;
    data["A9o"] = 0.75;
    data["A9s"] = 1;
    data["AA"] = 1;
    data["AJo"] = 1;
    data["AJs"] = 1;
    data["AKo"] = 1;
    data["AKs"] = 1;
    data["AQo"] = 1;
    data["AQs"] = 1;
    data["ATo"] = 1;
    data["ATs"] = 1;
    data["J9s"] = 1;
    data["JJ"] = 1;
    data["JTs"] = 1;
    data["K6s"] = 0.2;
    data["K7s"] = 1;
    data["K8s"] = 1;
    data["K9s"] = 1;
    data["KJo"] = 1;
    data["KJs"] = 1;
    data["KK"] = 1; 
    data["KQo"] = 1;
    data["KQs"] = 1;
    data["KTo"] = 0.4;
    data["KTs"] = 1;
    data["Q8s"] = 1;
    data["Q9s"] = 1;
    data["QJo"] = 1;
    data["QJs"] = 1;
    data["QQ"] = 1;
    data["QTo"] = 0.25;
    data["QTs"] = 1;
    data["T9s"] = 1;
    data["TT"] = 1;
    return data;
}


unordered_map<string, double> makeBBCallCappedRangeWeights() {
    unordered_map<string, double> data;
    data["22"] = 1;
    data["32s"] = 1;
    data["33"] = 1;
    data["42s"] = 1;
    data["43s"] = 1;
    data["44"] = 1;
    data["52s"] = 1;
    data["53s"] = 1;
    data["54o"] = 0.15;
    data["54s"] = 1;
    data["55"] = 0.55;
    data["62s"] = 1;
    data["63s"] = 1;
    data["64s"] = 1;
    data["65o"] = 0.2;
    data["65s"] = 1;
    data["66"] = 1;
    data["73s"] = 1;
    data["74s"] = 1;
    data["75s"] = 1;
    data["76o"] = 0.5;
    data["76s"] = 1;
    data["77"] = 1;
    data["84s"] = 1;
    data["85s"] = 1;
    data["86s"] = 1;
    data["87o"] = 0.3;
    data["87s"] = 1;
    data["88"] = 0.15;
    data["93s"] = 0.5;
    data["95s"] = 1;
    data["96s"] = 1;
    data["97s"] = 1;
    data["98o"] = 0.35;
    data["98s"] = 1;
    data["A2s"] = 1;
    data["A3s"] = 1;
    data["A4o"] = 0.25;
    data["A4s"] = 1;
    data["A5o"] = 0.5;
    data["A5s"] = 0.35;
    data["A6s"] = 1;
    data["A7s"] = 1;
    data["A8o"] = 0.5;
    data["A8s"] = 1;
    data["A9o"] = 0.85;
    data["A9s"] = 1;
    data["AJo"] = 1;
    data["AJs"] = 1;
    data["ATo"] = 1;
    data["ATs"] = 0.66;
    data["J3s"] = 0.1;
    data["J4s"] = 1;
    data["J5s"] = 1;
    data["J6s"] = 1;
    data["J7s"] = 1;
    data["J8s"] = 1;
    data["J9s"] = 1;
    data["JTo"] = 1;
    data["K2s"] = 1;
    data["K3s"] = 1;
    data["K4s"] = 1;
    data["K5s"] = 1;
    data["K6s"] = 1;
    data["K7s"] = 1;
    data["K8s"] = 1;
    data["K9o"] = 0.2;
    data["K9s"] = 1;
    data["KJo"] = 1;
    data["KJs"] = 0.35;
    data["KQo"] = 1;
    data["KQs"] = 1;
    data["KTo"] = 0.9;
    data["KTs"] = 0.35;
    data["Q2s"] = 1;
    data["Q3s"] = 1;
    data["Q4s"] = 1;
    data["Q5s"] = 1;
    data["Q6s"] = 1;
    data["Q7s"] = 1;
    data["Q8s"] = 1;
    data["Q9s"] = 1;
    data["QJo"] = 0.75;
    data["QJs"] = 1;
    data["QTo"] = 0.85;
    data["QTs"] = 1;
    data["T3s"] = 0.25;
    data["T4s"] = 0.8;
    data["T5s"] = 0.8;
    data["T6s"] = 1;
    data["T7s"] = 1;
    data["T8s"] = 1;
    data["T9o"] = 0.3;
    data["T9s"] = 1;
    return data;
}

struct PostflopCliOptions {
    int n_iterations = 100000;
    int log_every = 1000;
    optional<int> save_every_opt;
    string output_dir;
    bool force = false;
    bool full_tree = false;
    string flop_spec;
};

int parsePostflopCli(int argc, char** argv, PostflopCliOptions& opts) {
    CLI::App app{
        "Hollow MCCFR — postflop root: fixed flop (CLI), weighted hole sampling, same regret loop as "
        "hollow_mccfr_track"
    };
    app.add_option("-n,--iterations", opts.n_iterations, "Training iterations")
        ->default_val(100000)
        ->check(CLI::PositiveNumber);
    app.add_option("-l,--log-every", opts.log_every, "Print metrics table every N iterations")
        ->default_val(1000)
        ->check(CLI::PositiveNumber);
    app.add_option(
        "-o,--output-dir",
        opts.output_dir,
        "Directory for snapshots (same rules as hollow_mccfr_track)"
    );
    app.add_flag(
        "-f,--force",
        opts.force,
        "With --output-dir: delete all existing files and subdirectories in that folder before run"
    );
    app.add_flag("--full-tree", opts.full_tree, "Serialize full hollow tree when writing header");
    app.add_option(
        "-s,--save-every",
        opts.save_every_opt,
        "Write snapshot every N iterations"
    )->check(CLI::PositiveNumber);
    app.add_option("flop", opts.flop_spec, R"(Three flop cards, e.g. AhKd7c or "Ah Kd 7c")")
        ->required();

    CLI11_PARSE(app, argc, argv);
    return 0;
}

/**
 * Expands CLI flop text to three card strings: compact `AhKd7c` or whitespace-separated `Ah Kd 7c`.
 * Returns 0 on success; prints to `cerr` and returns 1 on failure.
 */
int expandFlopCardStrings(const string& spec, vector<string>& out) {
    out.clear();
    size_t i = 0;
    size_t j = spec.size();
    while (i < j && isspace(static_cast<unsigned char>(spec[i]))) {
        ++i;
    }
    while (j > i && isspace(static_cast<unsigned char>(spec[j - 1]))) {
        --j;
    }
    const string t = spec.substr(i, j - i);
    if (t.empty()) {
        cerr << "Flop argument is empty\n";
        return 1;
    }
    bool any_space = false;
    for (char c : t) {
        if (isspace(static_cast<unsigned char>(c))) {
            any_space = true;
            break;
        }
    }
    if (!any_space) {
        if (t.size() == 6) {
            out = {t.substr(0, 2), t.substr(2, 2), t.substr(4, 2)};
            return 0;
        }
        cerr << "Compact flop must be exactly 6 characters (three rank+suit pairs), e.g. AhKd7c\n";
        return 1;
    }
    istringstream iss(t);
    string w;
    while (iss >> w) {
        out.push_back(w);
    }
    if (out.size() != 3) {
        cerr << "Expected exactly three flop cards\n";
        return 1;
    }
    return 0;
}

/** Returns 0 on success; prints to `cerr` and returns 1 on failure. */
int parseThreeDistinctFlopCards(
    const vector<string>& flop_strs,
    uint8_t& f0,
    uint8_t& f1,
    uint8_t& f2
) {
    if (flop_strs.size() != 3) {
        cerr << "Expected exactly three flop cards\n";
        return 1;
    }
    f0 = Card::cardStringToIndex(flop_strs[0]);
    f1 = Card::cardStringToIndex(flop_strs[1]);
    f2 = Card::cardStringToIndex(flop_strs[2]);
    if (f0 == f1 || f0 == f2 || f1 == f2) {
        cerr << "Flop cards must be distinct\n";
        return 1;
    }
    return 0;
}

/**
 * If `output_dir` is non-empty, validates or creates the path and sets `out_path`.
 * If `force` is true and the directory exists but is not empty, removes all entries inside it first.
 * Returns 0 on success; prints to `cerr` and returns 1 on failure.
 */
int prepareOutputDirectory(const string& output_dir, filesystem::path& out_path, bool force) {
    if (output_dir.empty()) {
        return 0;
    }
    out_path = filesystem::path(output_dir);
    error_code ec;
    bool cleared_contents = false;
    if (filesystem::exists(out_path, ec)) {
        if (ec) {
            cerr << "Failed to stat output path " << out_path << ": " << ec.message() << "\n";
            return 1;
        }
        if (!filesystem::is_directory(out_path)) {
            cerr << "Output path exists and is not a directory: " << out_path << "\n";
            return 1;
        }
        const bool empty = filesystem::is_empty(out_path, ec);
        if (ec) {
            cerr << "Cannot read output directory " << out_path << ": " << ec.message() << "\n";
            return 1;
        }
        if (!empty) {
            if (!force) {
                cerr << "Output directory is not empty (refusing to overwrite): " << out_path << "\n";
                return 1;
            }
            for (const auto& ent : filesystem::directory_iterator(out_path)) {
                error_code rem_ec;
                filesystem::remove_all(ent.path(), rem_ec);
                if (rem_ec) {
                    cerr << "Failed to remove " << ent.path() << ": " << rem_ec.message() << "\n";
                    return 1;
                }
            }
            cleared_contents = true;
            cout << "Cleared output directory (--force): " << out_path << "\n";
        }
    }
    const bool created = filesystem::create_directories(out_path, ec);
    if (ec) {
        cerr << "Failed to create output directory " << out_path << ": " << ec.message() << "\n";
        return 1;
    }
    if (created) {
        cout << "Created output directory " << out_path << "\n";
    } else if (!cleared_contents) {
        const bool empty_now = filesystem::is_empty(out_path, ec);
        if (!ec && empty_now) {
            cout << "Output directory already exists (empty): " << out_path << "\n";
        }
    }
    return 0;
}

/**
 * Writes hollow tree header (or full tree with `--full-tree`) next to training output.
 * Returns 0 on success; prints to `cerr` and returns 1 on failure.
 */
int writePostflopHollowTreeToOutputDir(
    const filesystem::path& output_dir_path,
    bool full_tree,
    int n_players,
    double starting_stack_bb,
    const ActionIdAsChipsMapper::BetSizeRules& bet_size_rules,
    const shared_ptr<HollowActionNode>& hollow_root
) {
    const string tree_filename = string("game_tree_postflop_") + to_string(n_players) + "_players_"
        + to_string(static_cast<int>(starting_stack_bb)) + "bb.bin";
    const filesystem::path tree_path = output_dir_path / tree_filename;
    try {
        shared_ptr<HollowRoundNode> tree_to_write = full_tree
            ? static_pointer_cast<HollowRoundNode>(hollow_root)
            : nullptr;
        const uint64_t num_nodes = SerializationUtils::writeTreeToFile(
            tree_path.string(),
            n_players,
            static_cast<int>(starting_stack_bb),
            bet_size_rules,
            tree_to_write
        );
        if (full_tree) {
            cout << "Wrote full hollow game tree (" << num_nodes << " nodes) to " << tree_path
                 << "\n";
        } else {
            cout << "Wrote hollow game tree header (0 nodes; use --full-tree for body) to "
                 << tree_path << "\n";
        }
    } catch (const exception& e) {
        cerr << "Failed to write hollow game tree: " << e.what() << "\n";
        return 1;
    }
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    constexpr double starting_stack_bb = 20.0;
    constexpr int n_players = 6;

    PostflopCliOptions opts;
    if (int e = parsePostflopCli(argc, argv, opts)) {
        return e;
    }

    uint8_t f0 = 0;
    uint8_t f1 = 0;
    uint8_t f2 = 0;
    vector<string> flop_card_strs;
    if (expandFlopCardStrings(opts.flop_spec, flop_card_strs) != 0) {
        return 1;
    }
    if (parseThreeDistinctFlopCards(flop_card_strs, f0, f1, f2) != 0) {
        return 1;
    }

    const int save_every = opts.save_every_opt.value_or(opts.log_every);

    filesystem::path output_dir_path;
    if (!opts.output_dir.empty()) {
        if (prepareOutputDirectory(opts.output_dir, output_dir_path, opts.force) != 0) {
            return 1;
        }
    }

    ActionIdAsChipsMapper::BetSizeRules bet_size_rules = makeTwoPlayerPostflopBetRules();
    shared_ptr<ActionIdAsChipsMapper> mapper = make_shared<ActionIdAsChipsMapper>(bet_size_rules);

    shared_ptr<RoundNode> poker_root = make_shared<RoundNode>(
        starting_stack_bb,
        n_players,
        mapper
    );

    shared_ptr<const RoundNode> node = poker_root;
    for (int d = 0; d < n_players; ++d) {
        if (node->getActionType() != RoundNode::ActionType::DEAL_HAND) {
            cerr << "Expected deal-hand chance node\n";
            return 1;
        }
        node = node->applyActionLimitChances(node->getLegalActions().front());
    }

    if (node->getType() != GameNode::Type::Decision) {
        cerr << "Expected preflop betting decision after hands dealt\n";
        return 1;
    }

    const int bb = node->getRoundView().getBigBlindValue();
    const int open_3bb = 3 * bb;
    const int call_2bb = 2 * bb;
    const vector<int> preflop_bets{
        open_3bb, -1, -1, -1, -1, call_2bb
    };
    // limit_chances=false so the next node (DEAL_FLOP) keeps the full flop action set for CLI flop.
    bool limit_chances = true;
    node = node->applyStageBets(preflop_bets, limit_chances);

    if (node->getType() != GameNode::Type::Chance) {
        cerr << "After preflop stage bets, expected a chance node (deal flop)\n";
        return 1;
    }
    if (node->getActionType() != RoundNode::ActionType::DEAL_FLOP) {
        cerr << "After preflop stage bets, expected DEAL_FLOP chance\n";
        return 1;
    }

    node = node->applyActionLimitChances(0);  // 0 is the first legal action (deal flop)

    shared_ptr<const RoundNode> flop_root = node;

    string clusters_path = "/home/maxim/Programming/poker_bot/game_model_c/data/clusters/";
    cout << "Loading cards cluster map from " << clusters_path << "\n";
    const auto cluster_map_t0 = chrono::steady_clock::now();
    shared_ptr<const CardsClusterMap> cluster_mapper = make_shared<CardsClusterMap>(
        CardsClusterMap::readCardsClusterMap(filesystem::path(clusters_path))
    );
    const auto cluster_map_t1 = chrono::steady_clock::now();
    double cluster_map_sec = chrono::duration<double>(cluster_map_t1 - cluster_map_t0).count();
    cout << "Cards cluster map loaded in " << fixed << setprecision(3) << cluster_map_sec
         << " s\n";

    shared_ptr<PlayerEquityStore> player_equity_store = make_shared<PlayerEquityStore>(
        optional<filesystem::path>{filesystem::path("data/flop_equity")},
        nullopt);
    player_equity_store->setFirstEquityStage(Stage::FLOP);
    shared_ptr<ClusterCardsKeyStore> cards_key_store = make_shared<ClusterCardsKeyStore>(
        make_shared<ClusterCardsKeyFactory>(cluster_mapper)
    );

    HollowTreeBuilder builder;
    shared_ptr<HollowActionNode> hollow_root = builder.build(
        flop_root,
        cards_key_store,
        player_equity_store
    );

    if (!opts.output_dir.empty()) {
        int success = writePostflopHollowTreeToOutputDir(
            output_dir_path,
            opts.full_tree,
            n_players,
            starting_stack_bb,
            bet_size_rules,
            hollow_root
        );
        if (success != 0) {
            return 1;
        }
    }

    auto cfr_store = make_shared<CFRData<HollowMCCFR::ISKey>>();
    HollowMCCFR mccfr(hollow_root, n_players, cfr_store);

    cout << "Hollow MCCFR (postflop root) — " << static_cast<int>(starting_stack_bb)
         << "bb, " << opts.n_iterations << " iterations, log every " << opts.log_every;
    if (!opts.output_dir.empty()) {
        cout << ", save every " << save_every << " → " << opts.output_dir;
    }
    cout << "\n";
    constexpr int k_sep_width = 112;
    cout << string(k_sep_width, '-') << "\n";
    cout << setw(10) << "Iter"
         << setw(12) << "Infosets"
         << setw(12) << "Actions"
         << setw(14) << "Avg(R+)"
         << setw(12) << "Max(R)"
         << setw(12) << "Min(R)"
         << setw(12) << "Time"
         << setw(12) << "dT(s)"
         << "\n";
    cout << string(k_sep_width, '-') << "\n";

    // 0 - SB, 1 - BB, 2 - UTG, 3 - MP, 4 - CO, 5 - BTN
    const vector<int> dead_players = {0, 3, 4, 5};

    RoundCards round_cards(n_players, dead_players);
    uint64_t k_round_cards_seed = 1;

    array<uint8_t, 3> flop_arr{f0, f1, f2};

    HandRange range_utg;
    range_utg.setWeightsByCanonicalPreflop(makeUTGOpenRangeWeights());
    HandRange range_bb;
    range_bb.setWeightsByCanonicalPreflop(makeBBCallCappedRangeWeights());
    vector<optional<HandRange>> deal_ranges;
    deal_ranges.emplace_back(std::move(range_bb));
    deal_ranges.emplace_back(std::move(range_utg));
    CardSampler deal_sampler(std::move(deal_ranges), k_round_cards_seed);
    deal_sampler.freezeFlop(flop_arr);

    const auto iter_t0 = chrono::steady_clock::now();
    auto last_log_t = iter_t0;

    chrono::duration<double, milli> phase_equity_ms{};
    chrono::duration<double, milli> phase_keys_ms{};
    chrono::duration<double, milli> phase_cfr_ms{};

    struct IterPhaseMs {
        double equity = 0.0;
        double keys = 0.0;
        double cfr = 0.0;
    };
    constexpr size_t kRecentItersCap = 10000;
    deque<IterPhaseMs> recent_phase_ms;

    for (int i = 1; i <= opts.n_iterations; ++i) {
        deal_sampler.seed(k_round_cards_seed ^ (static_cast<uint64_t>(i) * UINT64_C(0x9e3779b97f4a7c15)));
        vector<Hand> sampled_hands;
        array<uint8_t, 5> community;
        deal_sampler.sampleRoundCards(sampled_hands, community);
        round_cards.updateCards(sampled_hands, community);

        double iter_equity_ms = 0.0;
        double iter_keys_ms = 0.0;
        double iter_cfr_ms = 0.0;
        {
            const auto t0 = chrono::high_resolution_clock::now();
            player_equity_store->updateCards(round_cards);
            iter_equity_ms = chrono::duration<double, milli>(
                chrono::high_resolution_clock::now() - t0).count();
            phase_equity_ms += chrono::duration<double, milli>(iter_equity_ms);
        }
        {
            const auto t0 = chrono::high_resolution_clock::now();
            cards_key_store->updateCards(round_cards);
            iter_keys_ms = chrono::duration<double, milli>(
                chrono::high_resolution_clock::now() - t0).count();
            phase_keys_ms += chrono::duration<double, milli>(iter_keys_ms);
        }
        {
            const auto t0 = chrono::high_resolution_clock::now();
            mccfr.run();
            iter_cfr_ms = chrono::duration<double, milli>(
                chrono::high_resolution_clock::now() - t0).count();
            phase_cfr_ms += chrono::duration<double, milli>(iter_cfr_ms);
        }
        if (recent_phase_ms.size() == kRecentItersCap) {
            recent_phase_ms.pop_front();
        }
        recent_phase_ms.push_back({iter_equity_ms, iter_keys_ms, iter_cfr_ms});

        if (!opts.output_dir.empty() && save_every > 0
            && (i % save_every == 0 || i == opts.n_iterations)) {
            saveRegretDataBin(output_dir_path, i, cfr_store->regret_data_);
        }

        if (i % opts.log_every == 0 || i == 1 || i == opts.n_iterations) {
            const auto now = chrono::steady_clock::now();
            const double total_sec = chrono::duration<double>(now - iter_t0).count();
            const double dt_sec = chrono::duration<double>(now - last_log_t).count();
            last_log_t = now;

            const int total_m = static_cast<int>(total_sec) / 60;
            const int total_s = static_cast<int>(total_sec) % 60;
            ostringstream time_oss;
            time_oss << total_m << ':' << setfill('0') << setw(2) << total_s;

            RegretMetrics m = calculateRegretMetrics(cfr_store->regret_data_);
            cout << setw(10) << i
                 << setw(12) << m.num_infosets
                 << setw(12) << m.total_actions
                 << setw(14) << fixed << setprecision(2) << m.avg_positive_regret
                 << setw(12) << fixed << setprecision(2) << m.max_regret
                 << setw(12) << fixed << setprecision(2) << m.min_regret
                 << setw(12) << time_oss.str()
                 << setw(12) << fixed << setprecision(3) << dt_sec
                 << "\n";
        }
    }

    cout << string(k_sep_width, '-') << "\n";
    const double n_iters = static_cast<double>(opts.n_iterations);
    const auto mean_tail_ms = [](const deque<IterPhaseMs>& d, size_t window,
        double IterPhaseMs::* field) -> double {
        if (d.empty()) {
            return 0.0;
        }
        const size_t n = min(window, d.size());
        double sum = 0.0;
        for (size_t j = d.size() - n; j < d.size(); ++j) {
            sum += d[j].*field;
        }
        return sum / static_cast<double>(n);
    };
    const double eq_all = phase_equity_ms.count() / n_iters;
    const double keys_all = phase_keys_ms.count() / n_iters;
    const double cfr_all = phase_cfr_ms.count() / n_iters;
    const double eq_10k = mean_tail_ms(recent_phase_ms, 10000, &IterPhaseMs::equity);
    const double keys_10k = mean_tail_ms(recent_phase_ms, 10000, &IterPhaseMs::keys);
    const double cfr_10k = mean_tail_ms(recent_phase_ms, 10000, &IterPhaseMs::cfr);
    const double eq_1k = mean_tail_ms(recent_phase_ms, 1000, &IterPhaseMs::equity);
    const double keys_1k = mean_tail_ms(recent_phase_ms, 1000, &IterPhaseMs::keys);
    const double cfr_1k = mean_tail_ms(recent_phase_ms, 1000, &IterPhaseMs::cfr);
    cout << "Phase timing (mean ms/iter):\n"
         << fixed << setprecision(4)
         << "  All " << opts.n_iterations << " iters — PlayerEquityStore::updateCards: " << eq_all
         << " ms, ClusterCardsKeyStore::updateCards: " << keys_all
         << " ms, HollowMCCFR::run: " << cfr_all << " ms\n"
         << "  Last 10k iters — PlayerEquityStore::updateCards: " << eq_10k
         << " ms, ClusterCardsKeyStore::updateCards: " << keys_10k
         << " ms, HollowMCCFR::run: " << cfr_10k << " ms\n"
         << "  Last 1k iters — PlayerEquityStore::updateCards: " << eq_1k
         << " ms, ClusterCardsKeyStore::updateCards: " << keys_1k
         << " ms, HollowMCCFR::run: " << cfr_1k << " ms\n";
    cout << "Done.\n";
    return 0;
}
