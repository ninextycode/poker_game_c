#include "solver/exec/bet_rules.h"
#include "solver/exec/postflop_deal_ranges.h"
#include "solver/game_node/round_node.h"
#include "solver/minimal_node/minimal_tree_builder.h"
#include "solver/round_cards/equity_calc.h"
#include "solver/round_cards/hand_range.h"
#include "solver/round_cards/joint_hand_range.h"
#include "hand_data/card.h"

#include <CLI/CLI.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cctype>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

using namespace std;

namespace {

constexpr int kSixMaxPlayers = 6;
constexpr double kStartingStackBb = 50.0;

struct CliOptions {
    optional<string> flop_spec;
    optional<string> turn_spec;
    optional<string> river_spec;
    optional<string> hand_bb_spec;
    optional<string> hand_utg_spec;
    optional<string> hand_sb_spec;
    uint64_t progress_every = 50'000;
    /** If set: branch all hole deals for folded seats (huge tree). Default is collapsed. */
    bool enumerate_inactive_holes = false;
    /**
     * If true: script a 3-player postflop (SB flat-calls 2.5bb alongside BB), so seats 0, 1, 2
     * are all active on the flop. Otherwise the default 2-player line is used (SB folds).
     */
    bool three_player = false;
    /** Directory with mph.bin + flat_equity_f32.bin (or u16) for HU flop (3-card board). */
    string flop_equity_dir = "data/flop_equity";
    bool no_flop_equity = false;
    /** Optional: separate table for HU turn (4-card board); omit until built. */
    optional<string> turn_equity_dir;
};

static int expandFlopCardStrings(const string& spec, vector<string>& out) {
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

static int parseThreeDistinctFlopCards(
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

/** Two distinct cards: compact `AsKd` or `As Kd`. Returns 0 on success. */
static int parseTwoCardHole(const string& spec, uint8_t& c0, uint8_t& c1) {
    size_t i = 0;
    size_t j = spec.size();
    while (i < j && isspace(static_cast<unsigned char>(spec[i]))) {
        ++i;
    }
    while (j > i && isspace(static_cast<unsigned char>(spec[j - 1]))) {
        --j;
    }
    const string t = spec.substr(i, j - i);
    if (t.size() == 4) {
        c0 = Card::cardStringToIndex(t.substr(0, 2));
        c1 = Card::cardStringToIndex(t.substr(2, 2));
    } else {
        istringstream iss(t);
        string a;
        string b;
        if (!(iss >> a >> b) || a.size() < 2 || b.size() < 2) {
            cerr << "Expected two cards like AsKd or \"As Kd\"\n";
            return 1;
        }
        c0 = Card::cardStringToIndex(a);
        c1 = Card::cardStringToIndex(b);
    }
    if (c0 == c1) {
        cerr << "Hole cards must be two different cards\n";
        return 1;
    }
    return 0;
}

static int parseOneCard(const string& spec, uint8_t& out) {
    size_t i = 0;
    size_t j = spec.size();
    while (i < j && isspace(static_cast<unsigned char>(spec[i]))) {
        ++i;
    }
    while (j > i && isspace(static_cast<unsigned char>(spec[j - 1]))) {
        --j;
    }
    const string t = spec.substr(i, j - i);
    if (t.size() < 2) {
        cerr << "Expected one card label, e.g. Td\n";
        return 1;
    }
    if (t.size() == 2) {
        out = Card::cardStringToIndex(t);
        return 0;
    }
    istringstream iss(t);
    string w;
    if (!(iss >> w)) {
        cerr << "Expected one card label\n";
        return 1;
    }
    out = Card::cardStringToIndex(w);
    return 0;
}

using clock_steady = chrono::steady_clock;

static double elapsed_sec(clock_steady::time_point t0) {
    return chrono::duration<double>(clock_steady::now() - t0).count();
}

static void log_progress(const TreeBuildProgress& progress) {
    cout << "[minimal-tree-build] visited=" << progress.round_nodes_visited
         << " chances=" << progress.chance_nodes_built
         << " skip_deals=" << progress.skip_hand_deal_nodes_built
         << " terminals=" << progress.terminal_nodes_built
         << " decisions=" << progress.decision_nodes_built
         << " elapsed=" << fixed << setprecision(2) << elapsed_sec(progress.start_time) << "s\n";
}

static uint64_t round_actions_heap_bytes(const RoundActions& ra) {
    uint64_t s = 0;
    for (const auto& street : ra) {
        s += static_cast<uint64_t>(street.capacity()) * sizeof(int);
    }
    return s;
}

static uint64_t round_info_set_heap_bytes(const RoundInfoSet& ris) {
    return static_cast<uint64_t>(ris.getCanonicalFormCardsRef().capacity())
        + round_actions_heap_bytes(ris.getActionHistory());
}

/** Node structs plus vector heaps (excludes malloc / shared_ptr control-block overhead). */
static uint64_t estimate_minimal_tree_bytes(const shared_ptr<MinimalRoundNode>& root) {
    if (!root) {
        return 0;
    }
    uint64_t total = 0;
    vector<shared_ptr<MinimalRoundNode>> stack;
    stack.push_back(root);
    while (!stack.empty()) {
        auto node = stack.back();
        stack.pop_back();
        if (!node) {
            continue;
        }
        if (node->isTerminal()) {
            const auto& t = *static_pointer_cast<MinimalTerminalNode>(node);
            total += sizeof(MinimalTerminalNode);
            total += static_cast<uint64_t>(t.utilities().capacity()) * sizeof(double);
            continue;
        }
        const uint8_t tag = node->getTypeTag();
        if (tag == MinimalActionNode::TYPE_TAG) {
            const auto& a = *static_pointer_cast<MinimalActionNode>(node);
            total += sizeof(MinimalActionNode);
            total += static_cast<uint64_t>(a.getChildrenActions().capacity()) * sizeof(int);
            total += static_cast<uint64_t>(a.getChildren().capacity())
                * sizeof(shared_ptr<MinimalRoundNode>);
            total += round_info_set_heap_bytes(a.getRoundInfoSet());
            for (const auto& ch : a.getChildren()) {
                if (ch) {
                    stack.push_back(ch);
                }
            }
            continue;
        }
        if (tag == MinimalChanceNode::TYPE_TAG) {
            const auto& c = *static_pointer_cast<MinimalChanceNode>(node);
            total += sizeof(MinimalChanceNode);
            total += static_cast<uint64_t>(c.getOutcomeProbabilities().capacity()) * sizeof(double);
            total += static_cast<uint64_t>(c.getOutcomeActions().capacity()) * sizeof(int);
            total += static_cast<uint64_t>(c.getChildren().capacity())
                * sizeof(shared_ptr<MinimalRoundNode>);
            for (const auto& ch : c.getChildren()) {
                if (ch) {
                    stack.push_back(ch);
                }
            }
            continue;
        }
        if (tag == MSkipHandDealNode::TYPE_TAG) {
            total += sizeof(MSkipHandDealNode);
            if (const auto& ch = static_pointer_cast<MSkipHandDealNode>(node)->getChild()) {
                stack.push_back(ch);
            }
            continue;
        }
    }
    return total;
}

static TreeBuildProgress count_minimal_nodes(const shared_ptr<MinimalRoundNode>& root) {
    TreeBuildProgress stats;
    stats.start_time = clock_steady::now();
    vector<shared_ptr<MinimalRoundNode>> stack;
    stack.push_back(root);
    while (!stack.empty()) {
        auto node = stack.back();
        stack.pop_back();
        ++stats.round_nodes_visited;
        if (node->isTerminal()) {
            ++stats.terminal_nodes_built;
        } else if (node->getTypeTag() == MinimalActionNode::TYPE_TAG) {
            ++stats.decision_nodes_built;
            const auto& kids = static_pointer_cast<MinimalActionNode>(node)->getChildren();
            for (const auto& ch : kids) {
                stack.push_back(ch);
            }
        } else if (node->getTypeTag() == MinimalChanceNode::TYPE_TAG) {
            ++stats.chance_nodes_built;
            const auto& kids = static_pointer_cast<MinimalChanceNode>(node)->getChildren();
            for (const auto& ch : kids) {
                stack.push_back(ch);
            }
        } else if (node->getTypeTag() == MSkipHandDealNode::TYPE_TAG) {
            ++stats.skip_hand_deal_nodes_built;
            stack.push_back(static_pointer_cast<MSkipHandDealNode>(node)->getChild());
        }
    }
    return stats;
}

}  // namespace

int main(int argc, char** argv) {
    CliOptions cli;
    CLI::App app{
        "Build a minimal (no cluster/equity store) abstract tree for 6-max 50bb: "
        "UTG (seat 2) vs BB (seat 1) after a scripted preflop line (add --three-player to also "
        "keep SB in, flat-calling 2.5bb); optional fixed flop/turn/river. "
        "For fast runs or CI, pass --flop, --turn, and --river together so runout stays single-path."
    };
    app.add_option(
        "--flop",
        cli.flop_spec,
        "Freeze flop — three distinct cards legal on some path (e.g. AhKd7c). Omit for all flops."
    );
    app.add_option(
        "--turn",
        cli.turn_spec,
        "Freeze turn card (one label, e.g. Td). With --river, keeps the tree small; omit for all legal "
        "turn cards."
    );
    app.add_option(
        "--river",
        cli.river_spec,
        "Freeze river card (one label). Prefer setting with --flop and --turn for quick builds; omit "
        "for all legal river cards."
    );
    app.add_option(
        "--hand-bb",
        cli.hand_bb_spec,
        "Freeze BB (seat 1) hole cards only: AsKd or \"As Kd\". `HandRange` for seat 1 is all "
        "zeros except this combo; tree deals only that hand to BB."
    );
    app.add_option(
        "--hand-utg",
        cli.hand_utg_spec,
        "Freeze UTG (seat 2) hole cards; `HandRange` seat 2 is all zeros except this combo."
    );
    app.add_option(
        "--hand-sb",
        cli.hand_sb_spec,
        "Freeze SB (seat 0) hole cards (only active with --three-player); `HandRange` seat 0 "
        "is all zeros except this combo."
    );
    app.add_flag(
        "--three-player",
        cli.three_player,
        "Script 3-player postflop: UTG opens 3bb, SB flat-calls 2.5bb, BB calls 2bb. Seats 0, 1, 2 "
        "are all active on the flop."
    );
    app.add_option(
        "--progress-every",
        cli.progress_every,
        "Progress callback every N RoundNode visits (0 uses 1)"
    )
        ->default_val(50'000);
    app.add_option(
        "--flop-equity-dir",
        cli.flop_equity_dir,
        "HU flop precompute dir (mph.bin, flat_equity_f32.bin or flat_equity_u16.bin). Use --no-flop-equity to skip."
    )
        ->default_val("data/flop_equity");
    app.add_option(
        "--turn-equity-dir",
        cli.turn_equity_dir,
        "HU turn precompute dir (same format; 4-card board). Omit if unused."
    );
    app.add_flag(
        "--no-flop-equity",
        cli.no_flop_equity,
        "Do not load flop precompute; flop uses ompeval + per-street HU cache if enabled."
    );

    try {
        app.parse(argc, argv);
    } catch (const CLI::ParseError& e) {
        return app.exit(e);
    }

    const uint64_t progress_every = cli.progress_every == 0 ? 1 : cli.progress_every;

    optional<uint8_t> f0, f1, f2;
    if (cli.flop_spec) {
        vector<string> flop_strs;
        if (expandFlopCardStrings(*cli.flop_spec, flop_strs) != 0) {
            return 1;
        }
        uint8_t a, b, c;
        if (parseThreeDistinctFlopCards(flop_strs, a, b, c) != 0) {
            return 1;
        }
        f0 = a;
        f1 = b;
        f2 = c;
    }

    optional<uint8_t> turn_c;
    if (cli.turn_spec) {
        uint8_t t = 0;
        if (parseOneCard(*cli.turn_spec, t) != 0) {
            return 1;
        }
        turn_c = t;
    }

    optional<uint8_t> river_c;
    if (cli.river_spec) {
        uint8_t r = 0;
        if (parseOneCard(*cli.river_spec, r) != 0) {
            return 1;
        }
        river_c = r;
    }

    optional<uint8_t> bb_h0, bb_h1, utg_h0, utg_h1, sb_h0, sb_h1;
    if (cli.hand_bb_spec) {
        uint8_t a = 0;
        uint8_t b = 0;
        if (parseTwoCardHole(*cli.hand_bb_spec, a, b) != 0) {
            return 1;
        }
        bb_h0 = a;
        bb_h1 = b;
    }
    if (cli.hand_utg_spec) {
        uint8_t a = 0;
        uint8_t b = 0;
        if (parseTwoCardHole(*cli.hand_utg_spec, a, b) != 0) {
            return 1;
        }
        utg_h0 = a;
        utg_h1 = b;
    }
    if (cli.hand_sb_spec) {
        if (!cli.three_player) {
            cerr << "--hand-sb requires --three-player (SB is inactive in the default 2-player line)\n";
            return 1;
        }
        uint8_t a = 0;
        uint8_t b = 0;
        if (parseTwoCardHole(*cli.hand_sb_spec, a, b) != 0) {
            return 1;
        }
        sb_h0 = a;
        sb_h1 = b;
    }

    ActionIdAsChipsMapper::BetSizeRules bet_size_rules = makeTwoPlayerPostflopBetRules();
    auto mapper = make_shared<ActionIdAsChipsMapper>(bet_size_rules);

    auto poker_root = make_shared<RoundNode>(
        kStartingStackBb,
        kSixMaxPlayers,
        mapper
    );

    const int bb = poker_root->getRoundView().getBigBlindValue();
    if (cli.three_player && (bb % 2) != 0) {
        cerr << "--three-player requires an even big-blind chip value so 2.5bb is an integer "
                "call amount (got bb=" << bb << ")\n";
        return 1;
    }
    const int open_3bb = 3 * bb;
    const int call_2bb = 2 * bb;
    const int call_2_5bb = (5 * bb) / 2;

    const vector<int> preflop_bets = cli.three_player
        ? vector<int>{open_3bb, -1, -1, -1, call_2_5bb, call_2bb}
        : vector<int>{open_3bb, -1, -1, -1, -1, call_2bb};

    MinimalTreeBuilder::Parameters params;
    params.preflop_ranges_.resize(kSixMaxPlayers);
    if (bb_h0) {
        HandRange only_bb;
        only_bb.setWeight(*bb_h0, *bb_h1, 1.0);
        params.preflop_ranges_[1] = std::move(only_bb);
        params.frozen_hand_bb_ = array<uint8_t, 2>{*bb_h0, *bb_h1};
    } else {
        HandRange range_bb = HandRange::createRangeFromWeights(makeBBCallCappedRangeWeights());
        params.preflop_ranges_[1] = std::move(range_bb);
    }

    if (utg_h0) {
        HandRange only_utg = HandRange::createRangeFromWeights(makeUtgOpenRangeWeights());
        only_utg.setWeight(*utg_h0, *utg_h1, 1.0);
        params.preflop_ranges_[2] = std::move(only_utg);
        params.frozen_hand_utg_ = array<uint8_t, 2>{*utg_h0, *utg_h1};
    } else {
        HandRange range_utg = HandRange::createRangeFromWeights(makeUtgOpenRangeWeights());
        params.preflop_ranges_[2] = std::move(range_utg);
    }

    if (cli.three_player) {
        if (sb_h0) {
            HandRange only_sb;
            only_sb.setWeight(*sb_h0, *sb_h1, 1.0);
            params.preflop_ranges_[0] = std::move(only_sb);
            params.frozen_hand_sb_ = array<uint8_t, 2>{*sb_h0, *sb_h1};
        } else {
            HandRange range_sb = HandRange::createRangeFromWeights(makeBBCallCappedRangeWeights());
            params.preflop_ranges_[0] = std::move(range_sb);
        }
        params.inactive_preflop_hole_deal_seats_ = {3, 4, 5};
    }

    params.scripted_preflop_stage_bets_ = preflop_bets;
    params.collapse_inactive_preflop_hole_deals_ = !cli.enumerate_inactive_holes;

    if (f0) {
        params.frozen_flop_ = array<uint8_t, 3>{*f0, *f1, *f2};
        params.community_cards_[0] = *f0;
        params.community_cards_[1] = *f1;
        params.community_cards_[2] = *f2;
    }
    if (turn_c) {
        params.frozen_turn_ = *turn_c;
        params.community_cards_[3] = *turn_c;
    }
    if (river_c) {
        params.frozen_river_ = *river_c;
        params.community_cards_[4] = *river_c;
    }

    cout << "=== Minimal tree build ===\n";
    if (cli.three_player) {
        cout << "6-max " << static_cast<int>(kStartingStackBb)
             << "bb; preflop: scripted UTG open 3bb / HJ, CO, BTN fold / SB call 2.5bb / BB call\n";
    } else {
        cout << "6-max " << static_cast<int>(kStartingStackBb)
             << "bb; preflop: scripted UTG open 3bb / folds / BB call\n";
    }
    if (bb_h0) {
        cout << "BB (seat 1) hole frozen: " << Card::cardIndexToString(*bb_h0) << ' '
             << Card::cardIndexToString(*bb_h1) << " (range weights 0 except this combo)\n";
    } else {
        cout << "BB: full weighted range; all legal deal outcomes for seat 1\n";
    }
    if (utg_h0) {
        cout << "UTG (seat 2) hole frozen: " << Card::cardIndexToString(*utg_h0) << ' '
             << Card::cardIndexToString(*utg_h1) << "\n";
    } else {
        cout << "UTG: full weighted range; all legal deal outcomes for seat 2\n";
    }
    if (cli.three_player) {
        if (sb_h0) {
            cout << "SB (seat 0) hole frozen: " << Card::cardIndexToString(*sb_h0) << ' '
                 << Card::cardIndexToString(*sb_h1) << " (range weights 0 except this combo)\n";
        } else {
            cout << "SB: full weighted range; all legal deal outcomes for seat 0\n";
        }
    }
    if (f0) {
        cout << "Flop frozen: " << Card::cardIndexToString(*f0) << ' '
             << Card::cardIndexToString(*f1) << ' ' << Card::cardIndexToString(*f2) << "\n";
    } else {
        cout << "Flop: all legal outcomes\n";
    }
    if (turn_c) {
        cout << "Turn frozen: " << Card::cardIndexToString(*turn_c) << "\n";
    }
    if (river_c) {
        cout << "River frozen: " << Card::cardIndexToString(*river_c) << "\n";
    }
    cerr << "Warning: full board/hole enumeration without freezes can be extreme on memory and time.\n";
    if (params.collapse_inactive_preflop_hole_deals_ && params.scripted_preflop_stage_bets_) {
        if (cli.three_player) {
            cout << "Inactive preflop seats (HJ, CO, BTN): single hole sample each "
                    "(use --enumerate-inactive-holes for full product)\n";
        } else {
            cout << "Inactive preflop seats (SB, HJ, CO, BTN): single hole sample each "
                    "(use --enumerate-inactive-holes for full product)\n";
        }
    } else if (cli.enumerate_inactive_holes) {
        cout << "Inactive preflop seats: full hole enumeration (--enumerate-inactive-holes)\n";
    }

    {
        vector<uint8_t> joint_dead;
        if (f0) {
            joint_dead.push_back(*f0);
            joint_dead.push_back(*f1);
            joint_dead.push_back(*f2);
        }
        if (turn_c) {
            joint_dead.push_back(*turn_c);
        }
        if (river_c) {
            joint_dead.push_back(*river_c);
        }
        const HandRange bb_for_joint = params.preflop_ranges_[1].value_or(HandRange{});
        const HandRange utg_for_joint = params.preflop_ranges_[2].value_or(HandRange{});
        vector<HandRange> joint_ranges{bb_for_joint, utg_for_joint};
        string joint_label = "BB x UTG";
        if (cli.three_player) {
            const HandRange sb_for_joint = params.preflop_ranges_[0].value_or(HandRange{});
            joint_ranges.push_back(sb_for_joint);
            joint_label = "BB x UTG x SB";
        }
        const uint64_t joint_support = countJointSupport(joint_ranges, joint_dead);
        cout << "Joint preflop distribution support (" << joint_label
             << ", disjoint; frozen board excluded from holes): "
             << joint_support << "\n";
    }

    try {
        MinimalTreeBuilder builder;
        const auto t0 = clock_steady::now();
        shared_ptr<MinimalRoundNode> minimal_root = builder.build(
            static_pointer_cast<const RoundNode>(poker_root),
            params,
            log_progress,
            progress_every
        );
        const double sec = elapsed_sec(t0);

        const TreeBuildProgress counts = count_minimal_nodes(minimal_root);
        const uint64_t tree_bytes = estimate_minimal_tree_bytes(minimal_root);
        cout << "Build finished in " << fixed << setprecision(2) << sec << " s\n";
        cout << "Minimal tree DFS: total=" << counts.round_nodes_visited
             << " decisions=" << counts.decision_nodes_built
             << " terminals=" << counts.terminal_nodes_built
             << " chances=" << counts.chance_nodes_built << "\n";
        cout << "Minimal tree estimated memory: " << fixed << setprecision(2)
             << (static_cast<double>(tree_bytes) / (1024.0 * 1024.0))
             << " MB (node objects + vector storage; allocator / shared_ptr metadata extra)\n";
    } catch (const exception& ex) {
        cerr << "Build failed: " << ex.what() << "\n";
        return 1;
    }

    return 0;
}
