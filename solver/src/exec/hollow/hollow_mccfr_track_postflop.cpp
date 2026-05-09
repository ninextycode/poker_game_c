#include "solver/exec/bet_rules.h"
#include "solver/exec/postflop_deal_ranges.h"
#include "solver/game_node/action_id_as_chips_rules.h"
#include "solver/mccfr/hollow_mccfr.h"
#include "solver/binary_utils/serialization_utils.h"
#include "solver/hollow_node/hollow_tree_builder.h"
#include "solver/straregy_key/cards_cluster_map.h"
#include "solver/straregy_key/cluster_cards_key_factory.h"
#include "solver/game_node/round_node.h"
#include "solver/round_cards/card_sampler.h"
#include "solver/round_cards/equity_calc.h"
#include "solver/round_cards/hand_range.h"
#include "solver/round_cards/round_cards.h"
#include "solver/misc_utils/game_info.h"
#include "hand_data/card.h"
#include "hand_data/stage.h"

#include <CLI/CLI.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <charconv>
#include <chrono>
#include <cstring>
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
#include <utility>
#include <variant>
#include <vector>

using namespace std;

namespace {

constexpr int kSixMaxPlayers = 6;

/// Layout under `-o/--output-dir` (bundle root): tree, regret snapshots, portable game bundle.
constexpr const char* kTreeSubdir = "tree";
constexpr const char* kStrategySubdir = "strategy";
constexpr const char* kGameInformationSubdir = "game_information";
constexpr const char* kRegretPrefix = "regret_data_";
constexpr const char* kRegretSuffix = ".bin";

struct RegretMetrics {
    size_t num_infosets = 0;
    double avg_positive_regret = 0.0;
    double max_regret = 0.0;
    double min_regret = 0.0;
    int total_actions = 0;
};

struct PostflopCliOptions {
    int n_iterations = 100000;
    int log_every = 1000;
    optional<int> save_every_opt;
    string output_dir;
    string clusters_dir;
    optional<string> equity_data_dir;
    optional<string> checkpoint_data;
    bool force = false;
    bool full_tree = false;
    string flop_spec;
};

RegretMetrics calculateRegretMetrics(const StrategyRegretMap<HollowMCCFR::SKey>& regret_data);

optional<filesystem::path> findLatestRegretSnapshot(const filesystem::path& strategy_dir);

optional<int> iterationFromRegretFilePath(const filesystem::path& regret_file);

void saveRegretDataBin(
    const filesystem::path& output_dir,
    int iter,
    const StrategyRegretMap<HollowMCCFR::SKey>& regret_data
);

int parsePostflopCli(int argc, char** argv, PostflopCliOptions& opts);

int expandFlopCardStrings(const string& spec, vector<string>& out);

int parseThreeDistinctFlopCards(
    const vector<string>& flop_strs,
    uint8_t& f0,
    uint8_t& f1,
    uint8_t& f2
);

int prepareOutputDirectory(const string& output_dir, filesystem::path& out_path, bool force);

GameInfo buildPostflopGameMetaBundle(
    int n_players,
    int64_t small_blind_chips,
    int64_t big_blind_chips,
    int64_t starting_stack_chips_per_player,
    uint8_t f0,
    uint8_t f1,
    uint8_t f2,
    const filesystem::path& cluster_maps_path,
    const vector<int>& voluntary_preflop_actions
);

bool startingStacksChipsMatch(const StartingStacksChips& a, const StartingStacksChips& b);

bool flopMultisetEqual(const optional<array<uint8_t, 3>>& a, const optional<array<uint8_t, 3>>& b);

bool handRangeWeightsMatch(const HandRange& a, const HandRange& b, double eps);

filesystem::path canonicalClusterMapsPath(const filesystem::path& p);

bool voluntaryHistoryEqual(const RoundActions& a, const RoundActions& b);

int validateCheckpointGameInfoMatchesRun(
    const GameInfo& expected,
    const GameInfo& loaded,
    const filesystem::path& expected_clusters_cli
);

int writePostflopHollowTreeToOutputDir(
    const filesystem::path& output_dir_path,
    bool full_tree,
    int n_players,
    double starting_stack_bb,
    const ActionIdAsChipsMapper::BetSizeRules& bet_size_rules,
    const shared_ptr<HollowActionNode>& hollow_root
);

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

    if (!opts.output_dir.empty() && opts.force && opts.checkpoint_data) {
        error_code ec_out;
        error_code ec_ck;
        const filesystem::path out_abs = filesystem::absolute(opts.output_dir, ec_out);
        const filesystem::path ck_abs = filesystem::absolute(*opts.checkpoint_data, ec_ck);
        if (!ec_out && !ec_ck) {
            error_code ex;
            if (filesystem::exists(out_abs, ex) && filesystem::exists(ck_abs, ex)) {
                error_code eq_ec;
                if (filesystem::equivalent(out_abs, ck_abs, eq_ec)) {
                    cerr << "Cannot use --force when --output-dir is the same directory as --checkpoint-data "
                            "(checkpoint would be deleted).\n";
                    return 1;
                }
            }
        }
    }

    filesystem::path output_dir_path;
    filesystem::path tree_dir;
    filesystem::path strategy_dir;
    filesystem::path game_information_dir;
    if (!opts.output_dir.empty()) {
        if (prepareOutputDirectory(opts.output_dir, output_dir_path, opts.force) != 0) {
            return 1;
        }
        tree_dir = output_dir_path / kTreeSubdir;
        strategy_dir = output_dir_path / kStrategySubdir;
        game_information_dir = output_dir_path / kGameInformationSubdir;
        error_code mkdir_ec;
        for (const filesystem::path& d : {tree_dir, strategy_dir, game_information_dir}) {
            filesystem::create_directories(d, mkdir_ec);
            if (mkdir_ec) {
                cerr << "Failed to create " << d << ": " << mkdir_ec.message() << "\n";
                return 1;
            }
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

    const RoundView& rv_preflop = node->getRoundView();
    const int sb_chips = rv_preflop.getSmallBlindValue();
    const int bb_chips = rv_preflop.getBigBlindValue();
    const int64_t starting_stack_chips_per_player = static_cast<int64_t>(
        rv_preflop.getPlayerInitialStackChips(0)
    );
    for (int p = 1; p < n_players; ++p) {
        if (rv_preflop.getPlayerInitialStackChips(p) != static_cast<int>(starting_stack_chips_per_player)) {
            cerr << "hollow_mccfr_track_postflop: expected uniform starting stacks (seat " << p << " differs)\n";
            return 1;
        }
    }

    const int open_3bb = 3 * bb_chips;
    const int call_2bb = 2 * bb_chips;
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

    node = node->applyActionLimitChances(node->getLegalActions().front());

    shared_ptr<const RoundNode> flop_root = node;

    const filesystem::path clusters_path(opts.clusters_dir);
    cout << "Loading cards cluster map from " << clusters_path << "\n";
    const auto cluster_map_t0 = chrono::steady_clock::now();
    shared_ptr<const CardsClusterMap> cluster_mapper = 
        make_shared<CardsClusterMap>(
            CardsClusterMap::readCardsClusterMap(clusters_path)
        );
        
    const auto cluster_map_t1 = chrono::steady_clock::now();
    double cluster_map_sec = chrono::duration<double>(cluster_map_t1 - cluster_map_t0).count();
    cout << "Cards cluster map loaded in " << fixed << setprecision(3) << cluster_map_sec
         << " s\n";

    if (opts.equity_data_dir) {
        EquityCalc::initializeFromEquityDataRoot(filesystem::path(*opts.equity_data_dir));
    } else {
        EquityCalc::initialize(nullopt, nullopt, nullopt);
    }

    shared_ptr<PlayerEquityStore> player_equity_store =
        make_shared<PlayerEquityStore>(Stage::FLOP, Stage::SHOWDOWN);
    shared_ptr<ClusterCardsKeyStore> cards_key_store = 
        make_shared<ClusterCardsKeyStore>(
            make_shared<ClusterCardsKeyFactory>(cluster_mapper)
        );

    HollowTreeBuilder builder;
    shared_ptr<HollowActionNode> hollow_root = builder.build(
        flop_root,
        cards_key_store,
        player_equity_store
    );

    GameInfo expected_meta = buildPostflopGameMetaBundle(
        n_players,
        static_cast<int64_t>(sb_chips),
        static_cast<int64_t>(bb_chips),
        starting_stack_chips_per_player,
        f0,
        f1,
        f2,
        clusters_path,
        preflop_bets
    );
    expected_meta.betting_rules = bet_size_rules;

    if (!opts.output_dir.empty()) {
        int success = writePostflopHollowTreeToOutputDir(
            tree_dir,
            opts.full_tree,
            n_players,
            starting_stack_bb,
            bet_size_rules,
            hollow_root
        );
        if (success != 0) {
            return 1;
        }
        try {
            expected_meta.serialize(game_information_dir, opts.force);
            cout << "Wrote game information bundle under " << game_information_dir << "\n";
        } catch (const exception& e) {
            cerr << "Failed to write game information: " << e.what() << "\n";
            return 1;
        }
    }

    auto cfr_store = make_shared<CFRData<HollowMCCFR::SKey>>();

    int iter_base = 0;
    if (opts.checkpoint_data) {
        const filesystem::path checkpoint_bundle(*opts.checkpoint_data);
        const filesystem::path checkpoint_gi = checkpoint_bundle / kGameInformationSubdir;
        GameInfo loaded_meta;
        try {
            loaded_meta = GameInfo::deserialize(checkpoint_gi);
        } catch (const exception& e) {
            cerr << "Checkpoint game_info: " << e.what() << "\n";
            return 1;
        }
        if (validateCheckpointGameInfoMatchesRun(expected_meta, loaded_meta, clusters_path) != 0) {
            return 1;
        }

        const filesystem::path checkpoint_strategy = checkpoint_bundle / kStrategySubdir;
        const optional<filesystem::path> regret_path = findLatestRegretSnapshot(checkpoint_strategy);
        if (!regret_path) {
            cerr << "No regret_data_*.bin snapshots under " << checkpoint_strategy << "\n";
            return 1;
        }
        const optional<int> parsed_iter = iterationFromRegretFilePath(*regret_path);
        if (!parsed_iter) {
            cerr << "Could not parse iteration number from " << *regret_path << "\n";
            return 1;
        }
        iter_base = *parsed_iter;
        ifstream regret_in(*regret_path, ios::binary);
        if (!regret_in) {
            cerr << "Failed to open " << *regret_path << "\n";
            return 1;
        }
        cfr_store->regret_data_ =
            SerializationUtils::deserializeStrategyRegretMap<HollowMCCFR::SKey>(regret_in);
        cout << "Loaded regret checkpoint " << *regret_path << " (" << cfr_store->regret_data_.size()
             << " infosets); global iteration continues from " << (iter_base + 1) << "\n";
    }

    HollowMCCFR mccfr(hollow_root, n_players, cfr_store);

    cout << "Hollow MCCFR (postflop root) — " << static_cast<int>(starting_stack_bb)
         << "bb, " << opts.n_iterations << " new iterations (global iter "
         << (iter_base + 1) << "…" << (iter_base + opts.n_iterations) << "), log every "
         << opts.log_every;
    if (!opts.output_dir.empty()) {
        cout << ", save every " << save_every << " → " << opts.output_dir << " (" << kTreeSubdir << "/, "
             << kStrategySubdir << "/, " << kGameInformationSubdir << "/)";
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

    HandRange range_utg = HandRange::createRangeFromWeights(makeUtgOpenRangeWeights());
    HandRange range_bb = HandRange::createRangeFromWeights(makeBBCallCappedRangeWeights());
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
        const int global_iter = iter_base + i;
        deal_sampler.seed(
            k_round_cards_seed ^ (static_cast<uint64_t>(global_iter) * UINT64_C(0x9e3779b97f4a7c15))
        );
        vector<Hand> sampled_hands;
        vector<uint8_t> community;
        deal_sampler.sampleCards(sampled_hands, community);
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
            && ((global_iter % save_every == 0) || (i == opts.n_iterations))) {
            saveRegretDataBin(strategy_dir, global_iter, cfr_store->regret_data_);
        }

        if ((global_iter % opts.log_every == 0) || i == 1 || i == opts.n_iterations) {
            const auto now = chrono::steady_clock::now();
            const double total_sec = chrono::duration<double>(now - iter_t0).count();
            const double dt_sec = chrono::duration<double>(now - last_log_t).count();
            last_log_t = now;

            const int total_m = static_cast<int>(total_sec) / 60;
            const int total_s = static_cast<int>(total_sec) % 60;
            ostringstream time_oss;
            time_oss << total_m << ':' << setfill('0') << setw(2) << total_s;

            RegretMetrics m = calculateRegretMetrics(cfr_store->regret_data_);
            cout << setw(10) << global_iter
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

namespace {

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
        "Bundle root: subfolders \"tree\" (game tree .bin), \"strategy\" (regret snapshots), "
        "\"game_information\" (game_info.json + range bins). Same empty-dir / --force rules as hollow_mccfr_track."
    );
    app.add_option(
        "-c,--clusters",
        opts.clusters_dir,
        "Directory passed to CardsClusterMap::readCardsClusterMap (same as training clusters)"
    )
        ->required();
    app.add_option(
        "--equity-data",
        opts.equity_data_dir,
        "Equity data root (optional; same as other execs)"
    );
    app.add_option(
        "--checkpoint-data",
        opts.checkpoint_data,
        "Bundle root from a prior -o run (game_information/ + strategy/). Loads latest regret after verifying "
        "game_info matches this run (--flop, stacks, blinds, preflop line, -c clusters, betting rules, ranges). "
        "Do not combine --force with the same path as --output-dir."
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
    app.add_option(
        "--flop",
        opts.flop_spec,
        "Three flop cards: six rank+suit characters; spaces optional (e.g. As6h7c or \"As 6h 7c\")."
    )->required();

    CLI11_PARSE(app, argc, argv);
    return 0;
}

/**
 * Parses flop CLI text: drop all whitespace, then require exactly six characters (three rank+suit pairs).
 * Returns 0 on success; prints to `cerr` and returns 1 on failure.
 */
int expandFlopCardStrings(const string& spec, vector<string>& out) {
    out.clear();
    string compact;
    compact.reserve(spec.size());
    for (unsigned char c : spec) {
        if (!isspace(c)) {
            compact.push_back(static_cast<char>(c));
        }
    }
    if (compact.size() != 6) {
        cerr << "Flop must be three cards (6 non-space characters), e.g. As6h7c or \"As 6h 7c\"\n";
        return 1;
    }
    out = {compact.substr(0, 2), compact.substr(2, 2), compact.substr(4, 2)};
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

GameInfo buildPostflopGameMetaBundle(
    int n_players,
    int64_t small_blind_chips,
    int64_t big_blind_chips,
    int64_t starting_stack_chips_per_player,
    uint8_t f0,
    uint8_t f1,
    uint8_t f2,
    const filesystem::path& cluster_maps_path,
    const vector<int>& voluntary_preflop_actions
) {
    GameInfo meta;
    meta.cluster_maps_path = cluster_maps_path;
    meta.num_players = n_players;
    meta.small_blind_chips = small_blind_chips;
    meta.big_blind_chips = big_blind_chips;
    meta.starting_stacks_chips = starting_stack_chips_per_player;
    meta.flop_cards = array<uint8_t, 3>{f0, f1, f2};
    meta.turn_card = Card::NOT_SET;
    meta.river_card = Card::NOT_SET;
    meta.voluntary_action_history = initialRoundActions();
    meta.voluntary_action_history[PREFLOP] = voluntary_preflop_actions;
    meta.hand_data.clear();

    HandRange bb_range = HandRange::createRangeFromWeights(makeBBCallCappedRangeWeights());
    HandRange utg_range = HandRange::createRangeFromWeights(makeUtgOpenRangeWeights());
    meta.hand_data.emplace(1, PlayerHandEntry(std::move(bb_range)));
    meta.hand_data.emplace(2, PlayerHandEntry(std::move(utg_range)));
    return meta;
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

/**
 * Verifies checkpoint `game_information/` matches this executable's postflop line (stacks, blinds,
 * flop multiset, preflop action line, cluster maps dir, betting rules, and 1326 range weights per seat).
 * Returns 0 on success, 1 on mismatch (messages on cerr).
 */
int validateCheckpointGameInfoMatchesRun(
    const GameInfo& expected,
    const GameInfo& loaded,
    const filesystem::path& expected_clusters_cli
) {
    if (expected.num_players != loaded.num_players) {
        cerr << "checkpoint game_info: num_players mismatch (run " << expected.num_players << " vs bundle "
             << loaded.num_players << ")\n";
        return 1;
    }
    if (expected.small_blind_chips != loaded.small_blind_chips) {
        cerr << "checkpoint game_info: small_blind_chips mismatch\n";
        return 1;
    }
    if (expected.big_blind_chips != loaded.big_blind_chips) {
        cerr << "checkpoint game_info: big_blind_chips mismatch\n";
        return 1;
    }
    if (!startingStacksChipsMatch(expected.starting_stacks_chips, loaded.starting_stacks_chips)) {
        cerr << "checkpoint game_info: starting_stacks_chips mismatch\n";
        return 1;
    }
    if (!flopMultisetEqual(expected.flop_cards, loaded.flop_cards)) {
        cerr << "checkpoint game_info: flop (three board cards) does not match --flop / run bundle\n";
        return 1;
    }
    if (loaded.turn_card != Card::NOT_SET || loaded.river_card != Card::NOT_SET) {
        cerr << "checkpoint game_info: expected flop-only line (turn/river must be unset in bundle)\n";
        return 1;
    }
    if (!voluntaryHistoryEqual(expected.voluntary_action_history, loaded.voluntary_action_history)) {
        cerr << "checkpoint game_info: voluntary_action_history mismatch (preflop line must match)\n";
        return 1;
    }
    const filesystem::path exp_clusters = canonicalClusterMapsPath(expected_clusters_cli);
    const filesystem::path got_clusters = canonicalClusterMapsPath(loaded.cluster_maps_path);
    error_code ec;
    if (!filesystem::equivalent(exp_clusters, got_clusters, ec)) {
        cerr << "checkpoint game_info: cluster_maps_path mismatch\n"
             << "  this run (-c): " << exp_clusters << "\n"
             << "  bundle:          " << got_clusters << "\n";
        return 1;
    }
    if (expected.betting_rules.has_value() != loaded.betting_rules.has_value()) {
        cerr << "checkpoint game_info: betting_rules presence mismatch\n";
        return 1;
    }
    if (expected.betting_rules.has_value() && *expected.betting_rules != *loaded.betting_rules) {
        cerr << "checkpoint game_info: betting_rules differ from makeTwoPlayerPostflopBetRules()\n";
        return 1;
    }

    vector<pair<int, PlayerHandEntry>> exp_pairs;
    exp_pairs.reserve(expected.hand_data.size());
    for (const auto& kv : expected.hand_data) {
        exp_pairs.push_back(kv);
    }
    vector<pair<int, PlayerHandEntry>> got_pairs;
    got_pairs.reserve(loaded.hand_data.size());
    for (const auto& kv : loaded.hand_data) {
        got_pairs.push_back(kv);
    }
    const auto by_seat = [](const pair<int, PlayerHandEntry>& u, const pair<int, PlayerHandEntry>& v) {
        return u.first < v.first;
    };
    sort(exp_pairs.begin(), exp_pairs.end(), by_seat);
    sort(got_pairs.begin(), got_pairs.end(), by_seat);
    if (exp_pairs.size() != got_pairs.size()) {
        cerr << "checkpoint game_info: hand_data length mismatch\n";
        return 1;
    }
    constexpr double kWtEps = 1e-9;
    for (size_t i = 0; i < exp_pairs.size(); ++i) {
        if (exp_pairs[i].first != got_pairs[i].first) {
            cerr << "checkpoint game_info: hand_data seat set mismatch\n";
            return 1;
        }
        const auto* exp_r = get_if<HandRange>(&exp_pairs[i].second);
        const auto* got_r = get_if<HandRange>(&got_pairs[i].second);
        if (!exp_r || !got_r) {
            cerr << "checkpoint game_info: hand_data must be range entries for seats in this trainer\n";
            return 1;
        }
        if (!handRangeWeightsMatch(*exp_r, *got_r, kWtEps)) {
            cerr << "checkpoint game_info: range weights mismatch for player_index " << exp_pairs[i].first
                 << " (BB/UTG maps must match)\n";
            return 1;
        }
    }

    cout << "Checkpoint game_info.json matches this run (stacks, blinds, flop, preflop line, clusters, "
            "betting rules, ranges).\n";
    return 0;
}

bool startingStacksChipsMatch(const StartingStacksChips& a, const StartingStacksChips& b) {
    if (a.index() != b.index()) {
        return false;
    }
    if (holds_alternative<int64_t>(a)) {
        return get<int64_t>(a) == get<int64_t>(b);
    }
    return get<vector<int64_t>>(a) == get<vector<int64_t>>(b);
}

bool flopMultisetEqual(const optional<array<uint8_t, 3>>& a, const optional<array<uint8_t, 3>>& b) {
    if (!a.has_value() || !b.has_value()) {
        return a.has_value() == b.has_value();
    }
    array<uint8_t, 3> x = *a;
    array<uint8_t, 3> y = *b;
    sort(x.begin(), x.end());
    sort(y.begin(), y.end());
    return x == y;
}

bool handRangeWeightsMatch(const HandRange& a, const HandRange& b, double eps) {
    for (size_t i = 0; i < 1326; ++i) {
        if (fabs(a.getWeightByIndex(i) - b.getWeightByIndex(i)) > eps) {
            return false;
        }
    }
    return true;
}

filesystem::path canonicalClusterMapsPath(const filesystem::path& p) {
    error_code ec;
    const filesystem::path c = filesystem::weakly_canonical(filesystem::absolute(p), ec);
    return ec ? filesystem::absolute(p) : c;
}

bool voluntaryHistoryEqual(const RoundActions& a, const RoundActions& b) {
    for (size_t s = 0; s < a.size(); ++s) {
        if (a[s] != b[s]) {
            return false;
        }
    }
    return true;
}

optional<filesystem::path> findLatestRegretSnapshot(const filesystem::path& strategy_dir) {
    error_code ec;
    if (!filesystem::is_directory(strategy_dir, ec)) {
        return nullopt;
    }
    optional<int> best_iter;
    optional<filesystem::path> best_path;
    for (const auto& ent : filesystem::directory_iterator(strategy_dir, ec)) {
        if (ec) {
            break;
        }
        const string name = ent.path().filename().string();
        const size_t pre_len = strlen(kRegretPrefix);
        const size_t suf_len = strlen(kRegretSuffix);
        if (name.size() < pre_len + 8 + suf_len) {
            continue;
        }
        if (name.compare(0, pre_len, kRegretPrefix) != 0) {
            continue;
        }
        if (name.compare(name.size() - suf_len, suf_len, kRegretSuffix) != 0) {
            continue;
        }
        const string iter_str = name.substr(pre_len, 8);
        int iter = 0;
        const char* const first = iter_str.data();
        const char* const last = first + iter_str.size();
        const auto parsed = std::from_chars(first, last, iter);
        if (parsed.ptr != last || parsed.ec != std::errc{}) {
            continue;
        }
        if (!best_iter || iter > *best_iter) {
            best_iter = iter;
            best_path = ent.path();
        }
    }
    return best_path;
}

optional<int> iterationFromRegretFilePath(const filesystem::path& regret_file) {
    const string name = regret_file.filename().string();
    const size_t pre_len = strlen(kRegretPrefix);
    const size_t suf_len = strlen(kRegretSuffix);
    if (name.size() < pre_len + 8 + suf_len) {
        return nullopt;
    }
    if (name.compare(0, pre_len, kRegretPrefix) != 0) {
        return nullopt;
    }
    if (name.compare(name.size() - suf_len, suf_len, kRegretSuffix) != 0) {
        return nullopt;
    }
    const string iter_str = name.substr(pre_len, 8);
    int iter = 0;
    const char* const first = iter_str.data();
    const char* const last = first + iter_str.size();
    const auto parsed = std::from_chars(first, last, iter);
    if (parsed.ptr != last || parsed.ec != std::errc{}) {
        return nullopt;
    }
    return iter;
}

void saveRegretDataBin(
    const filesystem::path& output_dir,
    int iter,
    const StrategyRegretMap<HollowMCCFR::SKey>& regret_data
) {
    ostringstream name;
    name << "regret_data_" << setfill('0') << setw(8) << iter << ".bin";
    const filesystem::path path = output_dir / name.str();
    ofstream out(path, ios::binary);
    if (!out) {
        cerr << "Failed to open " << path << " for writing\n";
        exit(1);
    }
    SerializationUtils::serializeStrategyRegretMap(regret_data, out);
}

RegretMetrics calculateRegretMetrics(const StrategyRegretMap<HollowMCCFR::SKey>& regret_data) {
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

} // namespace
