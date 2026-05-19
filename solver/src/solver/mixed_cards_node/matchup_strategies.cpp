#include "solver/metrics/matchup_strategies.h"
#include "solver/round_cards/joint_hand_range.h"
#include <algorithm>
#include <random>
#include <stdexcept>

namespace {

void accumulateEv(
    vector<double>& acc,
    const vector<double>& ev,
    double scale
) {
    for (size_t i = 0; i < acc.size(); ++i) {
        acc[i] += ev[i] * scale;
    }
}

}

// ================================================================================
// EvaluateStrategies
// ================================================================================

MatchupStrategies::MatchupStrategies(
    int n_players,
    unordered_map<int, shared_ptr<StrategyInterface>> player_strategies,
    shared_ptr<mc::MixedCardsRoundNode> root_node,
    unordered_map<int, HandRange> preflop_ranges,
    array<uint8_t, 3> flop_cards,
    shared_ptr<mc::IEquityMap> equity_map
) :
    root_node_(std::move(root_node)),
    equity_map_(equity_map ? equity_map : make_shared<mc::TwoPlayerEquityMap>()),
    flop_cards_(flop_cards),
    player_strategies_(std::move(player_strategies)),
    preflop_ranges_(std::move(preflop_ranges)),
    seat_hands_random_{},
    prob_mass_of_sampled_(0.0),
    n_players_(n_players),
    evs_(n_players, 0),
    strategy_misses_(0),
    strategy_hits_(0)
{
    vector<optional<HandRange>> ranges_vec(n_players_, nullopt);
    for (const auto& [player_idx, range] : preflop_ranges_) {
        ranges_vec[player_idx] = range;
    }

    const vector<uint8_t> flop_dead = {
        flop_cards_[0],
        flop_cards_[1],
        flop_cards_[2],
    };
    JointHandRange root_joint(ranges_vec, flop_dead);
    JointHandRange::HandRangeData hand_range_data = root_joint.getHandRangeData();

    for (size_t i = 0; i < hand_range_data.joint_hands.size(); ++i) {
        const double probability = hand_range_data.probabilities[i];
        if (probability <= 0.0) {
            continue;
        }
        vector<Hand> seat_hands(n_players_, EMPTY_HAND);
        const vector<Hand>& joint = hand_range_data.joint_hands[i];
        for (size_t j = 0; j < joint.size(); ++j) {
            const int seat_idx = hand_range_data.player_idxs[j];
            seat_hands[seat_idx] = joint[j];
        }
        seat_hands_random_.push_back({probability, std::move(seat_hands)});
    }

    random_device rd;
    mt19937 gen(rd());
    shuffle(seat_hands_random_.begin(), seat_hands_random_.end(), gen);
    
    n_samples_total_ = seat_hands_random_.size();
}


void MatchupStrategies::sampleCompute(int n_samples, bool mp) {
    if (seat_hands_random_.empty()) {
        return;
    }

    if (n_samples == -1) {
        n_samples = seat_hands_random_.size();
    } else {
        n_samples = std::min(
            n_samples, int(seat_hands_random_.size())
        );
    }

    vector<double> probs(n_samples);
    vector<vector<Hand>> seat_hands_samples(n_samples);
    double new_sample_prob_mass = 0.0;

    for (int i = 0; i < n_samples; ++i) {
        auto [prob, hands_vec] = seat_hands_random_.back();
        seat_hands_random_.pop_back();
        probs[i] = prob;        
        seat_hands_samples[i] = hands_vec;
        new_sample_prob_mass += prob;
    }

    vector<vector<double>> sample_evs(n_samples);
    vector<size_t> strategy_hits(n_samples, 0);
    vector<size_t> strategy_misses(n_samples, 0);

    #pragma omp parallel for schedule(dynamic) if(mp)
    for (int i = 0; i < n_samples; ++i) {
        const vector<Hand>& seat_hands = seat_hands_samples[i];

        MatchupStrategiesSample sample(
            n_players_,
            player_strategies_,
            equity_map_,
            root_node_,
            flop_cards_,
            seat_hands
        );

        sample_evs[i] = sample.computePlayerEVs();
        strategy_hits[i] = sample.strategyHits();
        strategy_misses[i] = sample.strategyMisses();
    }

    for (int i = 0; i < n_samples; ++i) {
        strategy_hits_ += strategy_hits[i];
        strategy_misses_ += strategy_misses[i];
    }

    const double new_prob_mass_sampled = prob_mass_of_sampled_ + new_sample_prob_mass;

    for (int p = 0; p < n_players_; ++p) {
        double batch_player_ev = 0.0;
        for (int i = 0; i < n_samples; ++i) {
            batch_player_ev += sample_evs[i][p] * probs[i];
        }
        evs_[p] = (evs_[p] * prob_mass_of_sampled_ + batch_player_ev);
        evs_[p] /= new_prob_mass_sampled;
    }

    prob_mass_of_sampled_ = new_prob_mass_sampled;
}



// ================================================================================
// EvaluateStrategiesSample
// ================================================================================

MatchupStrategiesSample::MatchupStrategiesSample(
    int n_players,
    const unordered_map<int, shared_ptr<StrategyInterface>>& player_strategies,
    shared_ptr<mc::IEquityMap> equity_map,
    shared_ptr<mc::MixedCardsRoundNode> root_node,
    array<uint8_t, 3> flop_cards,
    vector<Hand> seat_hands
) :
    n_players_(n_players),
    live_cards_helper_(flop_cards),
    seat_hands_(std::move(seat_hands)),
    player_strategies_(player_strategies),
    equity_map_(std::move(equity_map)),
    root_node_(std::move(root_node))
{
    if (seat_hands_.size() != size_t(n_players_)) {
        throw logic_error("EvaluateStrategiesSample: seat_hands size mismatch");
    }

    for (int p = 0; p < n_players_; ++p) {
        if (seat_hands_[p] != EMPTY_HAND) {
            alive_player_hands_.push_back(seat_hands_[p]);
            alive_player_idxs_.push_back(p);
        }
    }

    live_cards_helper_.setHands(std::move(alive_player_hands_));
}

const vector<double>& MatchupStrategiesSample::uniformProbs(size_t n) {
    if (n == 0) {
        throw logic_error("EvaluateStrategiesSample: no children at internal node");
    }
    vector<double>& probs = uniform_probs_[n];
    if (probs.empty()) {
        probs.resize(n, 1.0 / double(n));
    }
    return probs;
}

vector<double> MatchupStrategiesSample::computePlayerEVs() const {
    return dfsEvaluate(root_node_);
}

vector<double> MatchupStrategiesSample::dfsEvaluate(
    const shared_ptr<mc::MixedCardsRoundNode>& node
) const {
    if (!node) {
        throw logic_error("EvaluateStrategiesSample: null node");
    }

    if (node->isTerminal()) {
        if (auto fold = dynamic_pointer_cast<mc::TerminalNodeFold>(node)) {
            return fold->getRoundEV();
        }
        if (auto eq = dynamic_pointer_cast<mc::TerminalNodeEquity>(node)) {
            return eq->getRoundEV(
                seat_hands_,
                live_cards_helper_,
                *equity_map_
            );
        }
        throw logic_error("EvaluateStrategiesSample: unknown terminal node type");
    }

    if (node->isDecision()) {
        auto decision_node = dynamic_pointer_cast<mc::DecisionNode>(node);
        if (!decision_node) {
            throw logic_error("EvaluateStrategiesSample: isDecision but not DecisionNode");
        }
        const auto& children = decision_node->getChildren();
        const size_t n_children = children.size();
        if (n_children == 0) {
            throw logic_error("EvaluateStrategiesSample: decision node has no children");
        }

        const int pidx = decision_node->getPlayerIndex();

        const auto& strategy_interface = player_strategies_.at(pidx);

        const Hand& hand = seat_hands_[pidx];
        const vector<uint8_t>& community_cards = 
            decision_node->getCommunityCards(live_cards_helper_);
        const RoundActions& action_history = decision_node->getActionHistory();
        const Stage stage = decision_node->getStage();

        optional<vector<double>> strategy_prob_opt = strategy_interface->getStrategy(
            stage, pidx, hand, community_cards, action_history
        );

        if (strategy_prob_opt.has_value()) {
            ++strategy_hits_;
        } else {
            ++strategy_misses_;
        }

        const vector<double>& strategy_prob =
            strategy_prob_opt.has_value() ? strategy_prob_opt.value() : uniformProbs(n_children);

        if (strategy_prob.size() != n_children) {
            throw logic_error("EvaluateStrategiesSample: strategy length does not match child count");
        }

        vector<double> value(static_cast<size_t>(n_players_), 0.0);
        for (size_t i = 0; i < n_children; ++i) {
            accumulateEv(value, dfsEvaluate(children[i]), strategy_prob[i]);
        }
        return value;
    }

    if (node->isChance()) {
        auto chance = dynamic_pointer_cast<mc::ChanceNode>(node);
        if (!chance) {
            throw logic_error("EvaluateStrategiesSample: isChance but not ChanceNode");
        }
        const auto& children = chance->getChildren();
        const size_t n_children = children.size();
        if (n_children == 0) {
            throw logic_error("EvaluateStrategiesSample: chance node has no children");
        }
        const double p = chance->getProbability();
        vector<double> value(static_cast<size_t>(n_players_), 0.0);
        for (size_t i = 0; i < n_children; ++i) {
            accumulateEv(value, dfsEvaluate(children[i]), p);
        }
        return value;
    }

    throw logic_error("EvaluateStrategiesSample: unknown MixedCardsRoundNode subtype");
}