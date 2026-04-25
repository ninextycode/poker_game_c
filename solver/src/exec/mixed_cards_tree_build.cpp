#include "solver/exec/bet_rules.h"
#include "solver/game_node/round_node.h"
#include "solver/hollow_node/progress.h"
#include "solver/misc_utils/game_info.h"
#include "solver/mixed_cards_node/mc_cards_data.h"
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
#include <tuple>
#include <variant>
#include <vector>

#include <algorithm>

using namespace std;

namespace {

constexpr int kSixMaxPlayers = 6;
constexpr double kStartingStackBb = 50.0;
constexpr uint64_t kProgressLogEveryRoundNodes = 5000;

vector<Hand> firstNonzeroJointHandsViaMap(
    const vector<HandRange>& ranges,
    const vector<uint8_t>& dead_cards
);

/**
 * In-memory defaults for the demo run (no `--game-info`): HU postflop line — only seats 1–2 appear in
 * `hand_data` (alive); others are dead by omission. Hole cards are not read from metadata for `CardsData`.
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
        PlayerHandSlot{1, PlayerHandEntry(PlayerHandRange{HandRange::createUnifromRange()})},
        PlayerHandSlot{2, PlayerHandEntry(PlayerHandRange{HandRange::createUnifromRange()})},
    };
    return g;
}

struct Counts {
    uint64_t decision = 0;
    uint64_t chance = 0;
    uint64_t terminal_fold = 0;
    uint64_t terminal_equity = 0;
};




vector<Hand> getFirstAliveHandSample(
    unordered_map<int, PlayerHandSlot> alive_player_hand_slots,
    const array<uint8_t, 3>& flop
) {
    vector<uint8_t> dead_cards{flop[0], flop[1], flop[2]};
    vector<Hand> alive_hands;

    vector<HandRange> ranged_ranges;
    vector<size_t> ranged_positions_in_alive;

    for (const auto& [seat, slot] : alive_player_hand_slots) {
        if (const auto* fr = get_if<PlayerHandFrozen>(&slot.hand)) {
            const Hand h = fr->hole.sorted();
            alive_hands.push_back(h);
            dead_cards.push_back(h[0]);
            dead_cards.push_back(h[1]);
        } else if (const auto* pr = get_if<PlayerHandRange>(&slot.hand)) {
            ranged_ranges.push_back(pr->range);
            ranged_positions_in_alive.push_back(alive_hands.size());
            alive_hands.push_back(EMPTY_HAND);
        } else {
            throw runtime_error("mixed_cards_tree_build: unexpected hand slot variant");
        }
    }

    if (!ranged_ranges.empty()) {
        const optional<vector<Hand>> first_joint =
            firstNonzeroJointHandsViaMap(ranged_ranges, dead_cards);

        for (size_t i = 0; i < first_joint->size(); ++i) {
            alive_hands[ranged_positions_in_alive[i]] = (*first_joint)[i].sorted();
        }
    }

    return alive_hands;
}

vector<Hand> firstNonzeroJointHandsViaMap(
    const vector<HandRange>& ranges,
    const vector<uint8_t>& dead_cards
) {
    const HandRange::JointProbabilityMap jp = HandRange::getJointProbability(ranges, dead_cards);

    for (const auto& [hs, p] : jp) {
        if (p <= 0.0) {
            continue;
        }
        return hs;
    }
    
    throw runtime_error(
        "mixed_cards_tree_build: could not find any disjoint positive-weight joint deal for alive ranges"
    );
}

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

double startingStackBbFromGameInfo(const GameInfo& g) {
    if (g.big_blind_chips <= 0) {
        throw runtime_error("mixed_cards_tree_build: game_info big_blind_chips must be positive");
    }
    if (holds_alternative<int64_t>(g.starting_stacks_chips)) {
        const int64_t s = get<int64_t>(g.starting_stacks_chips);
        return static_cast<double>(s) / static_cast<double>(g.big_blind_chips);
    }
    const auto& stacks = get<vector<int64_t>>(g.starting_stacks_chips);
    if (static_cast<int>(stacks.size()) != g.num_players) {
        throw runtime_error("mixed_cards_tree_build: game_info starting_stacks_chips length mismatch");
    }
    const int64_t s0 = stacks.front();
    for (int64_t s : stacks) {
        if (s != s0) {
            throw runtime_error(
                "mixed_cards_tree_build: game_info requires uniform starting stacks for this tool"
            );
        }
    }
    return static_cast<double>(s0) / static_cast<double>(g.big_blind_chips);
}

tuple<shared_ptr<const RoundNode>, shared_ptr<mixed_cards::CardsData>> buildFromGameInfo(
    const GameInfo& g,
    const shared_ptr<ActionIdAsChipsMapper>& mapper
) {
    assertMetadataFlopOnlyRoot(g);

    vector<int> alive_seats;
    unordered_map<int, PlayerHandSlot> alive_player_hand_slots;
    alive_seats.reserve(g.hand_data.size());
    for (const auto& slot : g.hand_data) {
        alive_seats.push_back(slot.player_index);
        alive_player_hand_slots[slot.player_index] = slot;
    }

    vector<int> dead_players;
    for (int i = 0; i < g.num_players; ++i) {
        if (!alive_player_hand_slots.contains(i)) {
            dead_players.push_back(i);
        }
    }

    const int n_alive = static_cast<int>(alive_seats.size());
    cout << "mixed_cards_tree_build: info: num_players=" << g.num_players << "\n" << flush;

    if (n_alive < 2) {
        throw runtime_error(
            "mixed_cards_tree_build: need at least two alive seats (two hand_data entries with distinct "
            "player_index)"
        );
    }

    vector<Hand> sampled_hands = getFirstAliveHandSample(alive_player_hand_slots, *g.flop_cards);

    vector<Hand> hands(static_cast<size_t>(g.num_players), EMPTY_HAND);
    vector<Hand> alive_hands;
    int alive_idx = 0;
    for (int seat = 0; seat < g.num_players; ++seat) {
        if (!alive_player_hand_slots.contains(seat)) {
            cout << "mixed_cards_tree_build: seat " << seat << " dead\n";
            continue;
        }
        Hand sampled_hand = sampled_hands[alive_idx];

        const PlayerHandSlot& slot = alive_player_hand_slots.at(seat);
        if (holds_alternative<PlayerHandFrozen>(slot.hand)) {
            cout << "mixed_cards_tree_build: seat " << seat
                 << " alive (frozen_hand) sampled=" << sampled_hand.toString() << "\n";
        } else if (holds_alternative<PlayerHandRange>(slot.hand)) {
            cout << "mixed_cards_tree_build: seat " << seat
                 << " alive (range) sampled=" << sampled_hand.toString() << "\n";
        } else {
            throw runtime_error("mixed_cards_tree_build: internal alive seat missing hand_data slot");
        }

        hands[seat] = sampled_hand;
        alive_hands.push_back(sampled_hand);
        alive_idx++;
    }
    cout << flush;

    const double stack_bb = startingStackBbFromGameInfo(g);
    const vector<int>& preflop = g.voluntary_action_history[PREFLOP];

    shared_ptr<const RoundNode> cur = RoundNode::applyInitialActions(
        stack_bb,
        g.num_players,
        mapper,
        std::move(hands),
        preflop,
        *g.flop_cards
    );

    if (cur->getType() != GameNode::Type::Decision) {
        throw runtime_error("mixed_cards_tree_build: expected flop betting decision after game_info replay");
    }
    if (cur->getRoundView().getCurrentStage() != Stage::FLOP) {
        throw runtime_error("mixed_cards_tree_build: expected mixed tree root on FLOP");
    }

    auto cards_data =
        make_shared<mixed_cards::CardsData>(g.num_players, dead_players, *g.flop_cards);

    cards_data->setAliveHands(alive_hands);

    return {std::move(cur), std::move(cards_data)};
}

struct CliOpts {
    optional<string> game_info_path;
    optional<string> equity_data_dir;
};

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
        EquityCalc::initializeFromEquityDataRoot(filesystem::path(*cli.equity_data_dir));
    } else {
        EquityCalc::initialize(nullopt, nullopt, nullopt);
    }

    shared_ptr<const RoundNode> cur;
    shared_ptr<mixed_cards::CardsData> cards_data;

    if (cli.game_info_path) {
        const GameInfo meta = GameInfo::deserialize(filesystem::path(*cli.game_info_path));
        shared_ptr<ActionIdAsChipsMapper> mapper = make_shared<ActionIdAsChipsMapper>(*meta.betting_rules);
        tie(cur, cards_data) = buildFromGameInfo(meta, mapper);
    } else {
        auto mapper = make_shared<ActionIdAsChipsMapper>(makeTwoPlayerPostflopBetRules());
        tie(cur, cards_data) = buildFromGameInfo(defaultMixedTreeGameInfo(), mapper);
    }

    mixed_cards::TreeBuilder builder;
    cerr << "mixed_cards_tree_build: expanding mixed_cards::TreeBuilder (progress: every "
         << kProgressLogEveryRoundNodes << " round-node visits, plus final snapshot)...\n"
         << flush;
    const auto built = builder.build(
        cur,
        cards_data,
        [](const TreeBuildProgress& p) {
            const double sec = chrono::duration<double>(
                chrono::steady_clock::now() - p.start_time
            ).count();
            cerr << "  progress: round_nodes_visited=" << p.round_nodes_visited
                 << " terminal_nodes_built=" << p.terminal_nodes_built
                 << " decision_nodes_built=" << p.decision_nodes_built
                 << " chance_nodes_built=" << p.chance_nodes_built
                 << " skip_hand_deal_nodes_built=" << p.skip_hand_deal_nodes_built
                 << " pending_stack_size=" << p.pending_stack_size
                 << " elapsed_s=" << fixed << setprecision(1) << sec << "\n"
                 << flush;
        },
        kProgressLogEveryRoundNodes
    );

    Counts cb{};
    countMixedTree(built, cb);

    if (!dynamic_pointer_cast<mixed_cards::DecisionNode>(built)) {
        cerr << "expected DecisionNode at mixed tree root (flop line)\n";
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
        cerr << "mixed_cards_tree_build failed: " << ex.what() << "\n";
        return 1;
    }
}
