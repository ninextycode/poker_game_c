#include "solver/exec/bet_rules.h"
#include "solver/game_node/round_node.h"
#include "solver/hollow_node/progress.h"
#include "solver/serialization/game_info.h"
#include "solver/mixed_cards_node/mc_tree_builder.h"
#include "solver/round_cards/equity_calc.h"
#include "hand_data/card.h"
#include "hand_data/hand.h"
#include "hand_data/stage.h"

#include "abstract/nodes/game_node.h"

#include <CLI/CLI.hpp>

#include <array>
#include <chrono>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

#include <algorithm>

using namespace std;

namespace {

constexpr int kSixMaxPlayers = 6;
constexpr double kStartingStackBb = 50.0;
constexpr uint64_t kProgressLogEveryRoundNodes = 5000;

/**
 * In-memory defaults for the demo run (no `--game-info`): 6-max postflop line — only seats 1–2 appear in
 * `hand_data` (alive); others are dead by omission. Root replay matches `game_info_utils::buildRootRoundNode`
 * (empty hole slots, same as strategy_vs_uniform mixed-tree build).
 */
GameInfo defaultMixedTreeGameInfo() {
    const int bb = RoundNode::BIG_BLIND_SIZE;
    GameInfo g;
    g.num_players = kSixMaxPlayers;
    g.small_blind_chips = RoundNode::SMALL_BLIND_SIZE;
    g.big_blind_chips = bb;
    g.starting_stacks_chips = static_cast<int64_t>(kStartingStackBb * static_cast<double>(bb));
    g.flop_cards = array<uint8_t, 3>{
        Card::cardStringToIndex("Ah"),
        Card::cardStringToIndex("Kd"),
        Card::cardStringToIndex("7c"),
    };
    g.turn_card = Card::NOT_SET;
    g.river_card = Card::NOT_SET;
    g.voluntary_action_history = initialRoundActions();
    g.voluntary_action_history[PREFLOP] = {
        3 * bb,
        -1,
        -1,
        -1,
        -1,
        2 * bb,
    };
    g.hand_data = {
        {1, HandRange::createUnifromRange()},
        {2, HandRange::createUnifromRange()},
    };
    return g;
}

struct Counts {
    uint64_t decision = 0;
    uint64_t chance = 0;
    uint64_t terminal_fold = 0;
    uint64_t terminal_equity = 0;
};




void countMixedTree(const shared_ptr<mixed_cards::MixedCardsRoundNode>& root, Counts& c) {
    vector<shared_ptr<mixed_cards::MixedCardsRoundNode>> st{root};
    while (!st.empty()) {
        auto n = st.back();
        st.pop_back();
        if (auto t = dynamic_pointer_cast<mixed_cards::TerminalNodeFold>(n)) {
            ++c.terminal_fold;
            (void)t;
        } else if (auto t = dynamic_pointer_cast<mixed_cards::TerminalNodeEquity>(n)) {
            ++c.terminal_equity;
            (void)t;
        } else if (auto d = dynamic_pointer_cast<mixed_cards::DecisionNode>(n)) {
            ++c.decision;
            for (const auto& ch : d->getChildren()) {
                st.push_back(ch);
            }
        } else if (auto chn = dynamic_pointer_cast<mixed_cards::ChanceNode>(n)) {
            ++c.chance;
            for (const auto& ch : chn->getChildren()) {
                st.push_back(ch);
            }
        }
    }
}

/** Mixed tree root is flop betting: metadata must define flop and must not advance the board. */
void assertMetadataFlopOnlyRoot(const GameInfo& g) {
    if (!g.flop_cards.has_value()) {
        throw runtime_error(
            "mixed_cards_tree_build: game_info requires board.flop (three cards)"
        );
    }
    if (g.turn_card != Card::NOT_SET) {
        throw runtime_error(
            "mixed_cards_tree_build: game_info must not set board.turn (flop-only mixed tree root)"
        );
    }
    if (g.river_card != Card::NOT_SET) {
        throw runtime_error(
            "mixed_cards_tree_build: game_info must not set board.river (flop-only mixed tree root)"
        );
    }
}

struct CliOpts {
    optional<string> game_info_path;
    optional<string> equity_data_dir;
};

void logTreeBuildProgress(const TreeBuildProgress& p) {
    const double sec =
        chrono::duration<double>(chrono::steady_clock::now() - p.start_time).count();
    cout << "  progress: round_nodes_visited=" << p.round_nodes_visited
         << " terminal_nodes_built=" << p.terminal_nodes_built
         << " decision_nodes_built=" << p.decision_nodes_built
         << " chance_nodes_built=" << p.chance_nodes_built
         << " skip_hand_deal_nodes_built=" << p.skip_hand_deal_nodes_built
         << " pending_stack_size=" << p.pending_stack_size << " elapsed_s=" << fixed
         << setprecision(1) << sec << "\n"
         << flush;
}

/** Returns CLI exit code on parse failure; 0 on success. */
int parseCli(int argc, char** argv, CliOpts& opts) {
    CLI::App app{
        "mixed_cards_tree_build — expand mixed_cards::TreeBuilder; default demo or --game-info bundle"
    };
    app.add_option(
        "--game-info",
        opts.game_info_path,
        "Path to game_information/ directory or game_info.json (same layout as hollow_mccfr_track_postflop)"
    );
    app.add_option(
        "--equity-data",
        opts.equity_data_dir,
        "Optional equity data root (flop_mph_data/, ...); same as hollow_mccfr_track_postflop --equity-data"
    );
    try {
        app.parse(argc, argv);
    } catch (const CLI::ParseError& e) {
        return app.exit(e);
    }
    return 0;
}

int main_unsafe(const CliOpts& cli) {
    if (cli.equity_data_dir) {
        EquityCalc::initializeDataFolder(filesystem::path(*cli.equity_data_dir));
    } else {
        EquityCalc::initialize(nullopt, nullopt, nullopt);
    }

    GameInfo meta;
    shared_ptr<ActionIdAsChipsMapper> mapper;

    if (cli.game_info_path) {
        meta = GameInfo::deserialize(filesystem::path(*cli.game_info_path));
        assertMetadataFlopOnlyRoot(meta);
        if (!meta.betting_rules.has_value()) {
            throw runtime_error("mixed_cards_tree_build: game_info must include betting_rules");
        }
        mapper = make_shared<ActionIdAsChipsMapper>(*meta.betting_rules);
    } else {
        meta = defaultMixedTreeGameInfo();
        assertMetadataFlopOnlyRoot(meta);
        mapper = make_shared<ActionIdAsChipsMapper>(makeTwoPlayerPostflopBetRules());
    }

    const int n_alive_players = static_cast<int>(meta.hand_data.size());
    if (n_alive_players < 2) {
        throw runtime_error(
            "mixed_cards_tree_build: need at least two hand_data entries (alive seats with hole modeling)"
        );
    }

    shared_ptr<const RoundNode> cur = game_info_utils::buildRootRoundNode(meta, mapper);

    if (cur->getType() != GameNode::Type::Decision) {
        throw runtime_error(
            "mixed_cards_tree_build: expected flop betting decision after replay (check preflop line vs "
            "num_players)"
        );
    }
    if (cur->getRoundView().getCurrentStage() != Stage::FLOP) {
        throw runtime_error("mixed_cards_tree_build: expected mixed tree root on FLOP");
    }

    cout << "mixed_cards_tree_build: num_players=" << meta.num_players
         << " n_alive_players(hand_data)=" << n_alive_players << "\n"
         << flush;

    mixed_cards::TreeBuilder builder;
    cout << "mixed_cards_tree_build: expanding mixed_cards::TreeBuilder (progress: every "
         << kProgressLogEveryRoundNodes << " round-node visits, plus final snapshot)...\n"
         << flush;
    const auto built = builder.build(
        n_alive_players,
        cur,
        logTreeBuildProgress,
        kProgressLogEveryRoundNodes
    );

    Counts cb{};
    countMixedTree(built, cb);

    if (!dynamic_pointer_cast<mixed_cards::DecisionNode>(built)) {
        cout << "expected DecisionNode at mixed tree root (flop line)\n";
        return 1;
    }
    const TreeBuildProgress& pg = builder.getProgress();
    cout << "mixed_cards_tree_build: ok\n";
    cout << "  TreeBuildProgress: round_nodes_visited=" << pg.round_nodes_visited
         << " terminal_nodes_built=" << pg.terminal_nodes_built
         << " decision_nodes_built=" << pg.decision_nodes_built
         << " chance_nodes_built=" << pg.chance_nodes_built
         << " skip_hand_deal_nodes_built=" << pg.skip_hand_deal_nodes_built
         << " pending_stack_size=" << pg.pending_stack_size << "\n";
    cout << "  tree walk counts: terminal_fold=" << cb.terminal_fold
         << " terminal_equity=" << cb.terminal_equity << " decision=" << cb.decision
         << " chance=" << cb.chance << "\n";
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    CliOpts cli{};
    if (int cli_rc = parseCli(argc, argv, cli)) {
        return cli_rc;
    }

    try {
        return main_unsafe(cli);
    } catch (const exception& ex) {
        cout << "mixed_cards_tree_build failed: " << ex.what() << "\n";
        return 1;
    }
}
