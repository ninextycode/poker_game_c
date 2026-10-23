#include "solver/minimal_node/minimal_tree_builder.h"

#include "abstract/nodes/game_node.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <utility>

namespace {

using std::shared_ptr;
using std::vector;
using std::make_shared;

std::array<uint8_t, 3> decodeFlopActionToSortedTriple(int action_id) {
    int card_id = action_id;
    auto c0 = static_cast<uint8_t>(card_id % 52);
    card_id /= 52;
    auto c1 = static_cast<uint8_t>(card_id % 52);
    card_id /= 52;
    auto c2 = static_cast<uint8_t>(card_id % 52);
    std::array<uint8_t, 3> t{c0, c1, c2};
    std::sort(t.begin(), t.end());
    return t;
}

std::optional<int> findFlopActionForCards(
    const vector<int>& legal_actions,
    uint8_t c0,
    uint8_t c1,
    uint8_t c2
) {
    std::array<uint8_t, 3> want{c0, c1, c2};
    std::sort(want.begin(), want.end());
    for (int a : legal_actions) {
        if (decodeFlopActionToSortedTriple(a) == want) {
            return a;
        }
    }
    return std::nullopt;
}

/** Matches `RoundNode::computeDealHandActions`: `i * 52 + j` with `i < j`. */
int encodeDealHandAction(uint8_t card_a, uint8_t card_b) {
    const uint8_t lo = std::min(card_a, card_b);
    const uint8_t hi = std::max(card_a, card_b);
    return static_cast<int>(lo) * 52 + static_cast<int>(hi);
}

std::optional<int> findDealHandActionForHole(
    const vector<int>& legal_actions,
    uint8_t c0,
    uint8_t c1
) {
    const int enc = encodeDealHandAction(c0, c1);
    for (int a : legal_actions) {
        if (a == enc) {
            return a;
        }
    }
    return std::nullopt;
}

/** Frozen board cards must not be dealt as holes before the board is run out. */
bool mustReserveFrozenBoardCard(const MinimalTreeBuilder::Parameters& p, uint8_t c) {
    if (p.frozen_flop_) {
        for (uint8_t f : *p.frozen_flop_) {
            if (c == f) {
                return true;
            }
        }
    }
    if (p.frozen_turn_ && c == *p.frozen_turn_) {
        return true;
    }
    if (p.frozen_river_ && c == *p.frozen_river_) {
        return true;
    }
    return false;
}

/**
 * Before an active seat is dealt, earlier seats must not take any frozen combo of a still-to-be-
 * dealt active seat. `seat_counter` is the deal counter for the seat being dealt now.
 */
bool mustReserveFrozenOtherSeatCard(
    const MinimalTreeBuilder::Parameters& p,
    int seat_counter,
    uint8_t c
) {
    if (seat_counter != 0 && p.frozen_hand_sb_) {
        if (c == (*p.frozen_hand_sb_)[0] || c == (*p.frozen_hand_sb_)[1]) {
            return true;
        }
    }
    if (seat_counter != 1 && p.frozen_hand_bb_) {
        if (c == (*p.frozen_hand_bb_)[0] || c == (*p.frozen_hand_bb_)[1]) {
            return true;
        }
    }
    if (seat_counter != 2 && p.frozen_hand_utg_) {
        if (c == (*p.frozen_hand_utg_)[0] || c == (*p.frozen_hand_utg_)[1]) {
            return true;
        }
    }
    return false;
}

bool needsHoleDealFiltering(
    const MinimalTreeBuilder::Parameters& p,
    int hands_deal_counter_at_node
) {
    const bool board = p.frozen_flop_ || p.frozen_turn_ || p.frozen_river_;
    const bool any_frozen_hand = p.frozen_hand_sb_ || p.frozen_hand_bb_ || p.frozen_hand_utg_;
    // RoundNode consumes cards as seats are dealt, so only earlier-than-N seats must filter
    // combos reserved for the not-yet-dealt frozen seats.
    const bool before_frozen_seat = any_frozen_hand && hands_deal_counter_at_node <= 2;
    return board || before_frozen_seat;
}

/**
 * Preflop deals to every seat (6-max: 0..5) before the flop. Frozen flop/turn/river would be
 * impossible if any later seat is dealt one of those cards. An earlier seat also cannot take a
 * later seat's frozen hole combo before that seat is dealt.
 */
void filterDealHandActionsForFrozenBoardAndSb(
    const MinimalTreeBuilder::Parameters& p,
    int hands_deal_counter_at_node,
    const vector<int>& la,
    const vector<double>& probs,
    vector<int>& la_out,
    vector<double>& probs_out
) {
    if (!needsHoleDealFiltering(p, hands_deal_counter_at_node)) {
        la_out = la;
        probs_out = probs;
        return;
    }
    la_out.clear();
    la_out.reserve(la.size());
    for (int a : la) {
        const auto c0 = static_cast<uint8_t>(a % 52);
        const auto c1 = static_cast<uint8_t>(a / 52);
        if (mustReserveFrozenBoardCard(p, c0) || mustReserveFrozenBoardCard(p, c1)) {
            continue;
        }
        if (mustReserveFrozenOtherSeatCard(p, hands_deal_counter_at_node, c0)
            || mustReserveFrozenOtherSeatCard(p, hands_deal_counter_at_node, c1)) {
            continue;
        }
        la_out.push_back(a);
    }
    if (la_out.empty()) {
        throw std::invalid_argument(
            "MinimalTreeBuilder: no PREFLOP hole deal is compatible with frozen board / frozen "
            "SB-BB-UTG holes — check card overlaps across seats"
        );
    }
    const double u = 1.0 / static_cast<double>(la_out.size());
    probs_out.assign(la_out.size(), u);
}

struct ExpandCtx {
    const MinimalTreeBuilder::Parameters* params = nullptr;
    std::chrono::steady_clock::time_point start_time{};
    std::atomic<uint64_t> round_nodes_visited{0};
    std::atomic<uint64_t> terminal_nodes_built{0};
    std::atomic<uint64_t> decision_nodes_built{0};
    std::atomic<uint64_t> chance_nodes_built{0};
    std::atomic<uint64_t> skip_hand_deal_nodes_built{0};
    MinimalTreeBuilder::ProgressCallback progress_callback;
    uint64_t report_every = 1;

    void record_visit_and_maybe_report() {
        const uint64_t v = round_nodes_visited.fetch_add(1, std::memory_order_relaxed) + 1;
        if (!progress_callback || report_every == 0) {
            return;
        }
        if (v % report_every != 0) {
            return;
        }
        TreeBuildProgress snap{};
        snap.start_time = start_time;
        snap.round_nodes_visited = v;
        snap.terminal_nodes_built = terminal_nodes_built.load(std::memory_order_relaxed);
        snap.decision_nodes_built = decision_nodes_built.load(std::memory_order_relaxed);
        snap.chance_nodes_built = chance_nodes_built.load(std::memory_order_relaxed);
        snap.skip_hand_deal_nodes_built =
            skip_hand_deal_nodes_built.load(std::memory_order_relaxed);
        progress_callback(snap);
    }
};

shared_ptr<MinimalRoundNode> expand_round_node(
    shared_ptr<const RoundNode> node,
    ExpandCtx& ctx,
    bool preflop_script_consumed
) {
    ctx.record_visit_and_maybe_report();

    if (node->getType() == GameNode::Type::Terminal) {
        ctx.terminal_nodes_built.fetch_add(1, std::memory_order_relaxed);
        // RoundNode does not store terminal utilities by default; compute them for this leaf.
        return make_shared<MinimalTerminalNode>(node->computeAndReturnUtilitiesBB());
    }

    if (node->getType() == GameNode::Type::Chance) {
        ctx.chance_nodes_built.fetch_add(1, std::memory_order_relaxed);
        const vector<int>& la = node->getLegalActions();
        const vector<double>& probs = node->getChanceProbabilities();
        if (la.empty()) {
            throw std::logic_error("MinimalTreeBuilder: chance node with no legal actions");
        }
        if (la.size() != probs.size()) {
            throw std::logic_error("MinimalTreeBuilder: chance legal_actions size != probabilities");
        }

        if (node->getActionType() == RoundNode::ActionType::DEAL_FLOP && ctx.params->frozen_flop_) {
            const auto& f = *ctx.params->frozen_flop_;
            const auto flop_act = findFlopActionForCards(la, f[0], f[1], f[2]);
            if (!flop_act) {
                throw std::invalid_argument(
                    "MinimalTreeBuilder: frozen_flop cards are not a legal DEAL_FLOP outcome "
                    "(check hole cards already consume those ranks/suits)"
                );
            }
            shared_ptr<const RoundNode> child_rn = node->applyActionTyped(*flop_act);
            shared_ptr<MinimalRoundNode> child_mn =
                expand_round_node(std::move(child_rn), ctx, preflop_script_consumed);
            return make_shared<MinimalChanceNode>(
                vector<double>{1.0},
                vector<int>{*flop_act},
                vector<shared_ptr<MinimalRoundNode>>{std::move(child_mn)}
            );
        }

        if (node->getActionType() == RoundNode::ActionType::DEAL_TURN
            && ctx.params->frozen_turn_) {
            const int want = static_cast<int>(*ctx.params->frozen_turn_);
            if (std::find(la.begin(), la.end(), want) == la.end()) {
                throw std::invalid_argument(
                    "MinimalTreeBuilder: frozen_turn card is not a legal DEAL_TURN outcome"
                );
            }
            shared_ptr<const RoundNode> child_rn = node->applyActionTyped(want);
            shared_ptr<MinimalRoundNode> child_mn =
                expand_round_node(std::move(child_rn), ctx, preflop_script_consumed);
            return make_shared<MinimalChanceNode>(
                vector<double>{1.0},
                vector<int>{want},
                vector<shared_ptr<MinimalRoundNode>>{std::move(child_mn)}
            );
        }

        if (node->getActionType() == RoundNode::ActionType::DEAL_RIVER
            && ctx.params->frozen_river_) {
            const int want = static_cast<int>(*ctx.params->frozen_river_);
            if (std::find(la.begin(), la.end(), want) == la.end()) {
                throw std::invalid_argument(
                    "MinimalTreeBuilder: frozen_river card is not a legal DEAL_RIVER outcome"
                );
            }
            shared_ptr<const RoundNode> child_rn = node->applyActionTyped(want);
            shared_ptr<MinimalRoundNode> child_mn =
                expand_round_node(std::move(child_rn), ctx, preflop_script_consumed);
            return make_shared<MinimalChanceNode>(
                vector<double>{1.0},
                vector<int>{want},
                vector<shared_ptr<MinimalRoundNode>>{std::move(child_mn)}
            );
        }

        if (node->getActionType() == RoundNode::ActionType::DEAL_HAND) {
            const int counter = node->getHandsDealCounter();
            if (ctx.params->collapse_inactive_preflop_hole_deals_
                && ctx.params->scripted_preflop_stage_bets_) {
                const auto& inactive = ctx.params->inactive_preflop_hole_deal_seats_;
                const bool inactive_seat =
                    std::find(inactive.begin(), inactive.end(), counter) != inactive.end();
                if (inactive_seat) {
                    ctx.skip_hand_deal_nodes_built.fetch_add(1, std::memory_order_relaxed);
                    shared_ptr<const RoundNode> after_skip = node->skipDealHand(false);
                    shared_ptr<MinimalRoundNode> child_mn =
                        expand_round_node(std::move(after_skip), ctx, preflop_script_consumed);
                    return make_shared<MSkipHandDealNode>(std::move(child_mn));
                }
            }
        }

        vector<int> la_use = la;
        vector<double> probs_use = probs;

        if (node->getActionType() == RoundNode::ActionType::DEAL_HAND) {
            const int counter = node->getHandsDealCounter();
            filterDealHandActionsForFrozenBoardAndSb(*ctx.params, counter, la, probs, la_use, probs_use);
            if (counter == 0 && ctx.params->frozen_hand_sb_) {
                const auto& h = *ctx.params->frozen_hand_sb_;
                const auto act = findDealHandActionForHole(la_use, h[0], h[1]);
                if (!act) {
                    throw std::invalid_argument(
                        "MinimalTreeBuilder: frozen_hand_sb is not legal for DEAL_HAND to seat 0 (SB) "
                        "after frozen-board hole filtering (overlap with board?)"
                    );
                }
                la_use = {*act};
                probs_use = {1.0};
            } else if (counter == 1 && ctx.params->frozen_hand_bb_) {
                const auto& h = *ctx.params->frozen_hand_bb_;
                const auto act = findDealHandActionForHole(la_use, h[0], h[1]);
                if (!act) {
                    throw std::invalid_argument(
                        "MinimalTreeBuilder: frozen_hand_bb is not legal for DEAL_HAND to seat 1 (BB) "
                        "after frozen-board hole filtering (overlap with board or prior holes?)"
                    );
                }
                la_use = {*act};
                probs_use = {1.0};
            } else if (counter == 2 && ctx.params->frozen_hand_utg_) {
                const auto& h = *ctx.params->frozen_hand_utg_;
                const auto act = findDealHandActionForHole(la_use, h[0], h[1]);
                if (!act) {
                    throw std::invalid_argument(
                        "MinimalTreeBuilder: frozen_hand_utg is not legal for DEAL_HAND to seat 2 (UTG) "
                        "after frozen-board hole filtering"
                    );
                }
                la_use = {*act};
                probs_use = {1.0};
            }
        }

        if (la_use.size() != probs_use.size()) {
            throw std::logic_error("MinimalTreeBuilder: filtered chance actions/probs size mismatch");
        }

        const bool parallel_first_seat_hole =
            node->getActionType() == RoundNode::ActionType::DEAL_HAND
            && node->getHandsDealCounter() == 0;

        const size_t n_out = la_use.size();
        vector<shared_ptr<MinimalRoundNode>> children(n_out);

        if (parallel_first_seat_hole) {
            // Parallelise only the root DEAL_HAND chance (seat 0, ~C(52,2) branches). Deeper
            // deals and all other chance nodes stay sequential to avoid nested OpenMP storms.
            #pragma omp parallel for schedule(dynamic) \
                default(none) firstprivate(preflop_script_consumed, n_out) \
                shared(node, ctx, la_use, children)
            for (ptrdiff_t ii = 0; ii < static_cast<ptrdiff_t>(n_out); ++ii) {
                const size_t i = static_cast<size_t>(ii);
                children[i] = expand_round_node(
                    node->applyActionTyped(la_use[i]),
                    ctx,
                    preflop_script_consumed
                );
            }
        } else {
            for (size_t i = 0; i < n_out; ++i) {
                children[i] = expand_round_node(
                    node->applyActionTyped(la_use[i]),
                    ctx,
                    preflop_script_consumed
                );
            }
        }

        return make_shared<MinimalChanceNode>(probs_use, la_use, std::move(children));
    }

    if (node->getType() != GameNode::Type::Decision) {
        throw std::logic_error(
            "MinimalTreeBuilder: unexpected node type " + node->getTypeString()
        );
    }

    const auto& rv = node->getRoundView();
    const int n_players = rv.getNumberOfPlayers();
    const bool preflop_dealing_done =
        rv.allHandsDealt() || node->getHandsDealCounter() >= n_players;
    if (rv.getCurrentStage() == Stage::PREFLOP && preflop_dealing_done
        && ctx.params->scripted_preflop_stage_bets_ && !preflop_script_consumed) {
        shared_ptr<const RoundNode> after = node->applyStageBets(
            *ctx.params->scripted_preflop_stage_bets_,
            false
        );
        return expand_round_node(std::move(after), ctx, true);
    }

    const vector<int>& la = node->getLegalActions();
    vector<shared_ptr<MinimalRoundNode>> children;
    children.reserve(la.size());
    for (int a : la) {
        children.push_back(
            expand_round_node(node->applyActionTyped(a), ctx, preflop_script_consumed)
        );
    }

    ctx.decision_nodes_built.fetch_add(1, std::memory_order_relaxed);
    return make_shared<MinimalActionNode>(
        node->getCurrentPlayerInfoSet(),
        la,
        std::move(children)
    );
}

}  // namespace

std::shared_ptr<MinimalRoundNode> MinimalTreeBuilder::build(
    std::shared_ptr<const RoundNode> root_node,
    const Parameters& parameters,
    ProgressCallback progress_callback,
    std::uint64_t progress_callback_freq
) {
    using namespace std::chrono;

    if (!root_node) {
        throw std::invalid_argument("MinimalTreeBuilder::build: root_node is null");
    }
    const int n = root_node->getNumPlayers();
    if (parameters.preflop_ranges_.size() != static_cast<size_t>(n)) {
        throw std::invalid_argument(
            "MinimalTreeBuilder::build: preflop_ranges_.size() must equal root_node->getNumPlayers()"
        );
    }

    ExpandCtx ctx;
    ctx.params = &parameters;
    ctx.start_time = steady_clock::now();
    ctx.progress_callback = std::move(progress_callback);
    ctx.report_every = progress_callback_freq == 0 ? 1 : progress_callback_freq;

    return expand_round_node(std::move(root_node), ctx, false);
}
