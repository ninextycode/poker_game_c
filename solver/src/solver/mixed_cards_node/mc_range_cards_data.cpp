#include "solver/mixed_cards_node/mc_range_cards_data.h"

#include "solver/round_cards/equity_calc.h"
#include "solver/round_cards/hand_range.h"

#include <algorithm>
#include <stdexcept>
#include <unordered_set>
#include <utility>


namespace mixed_cards {

namespace {

struct OpponentEnumContext {
    const vector<vector<size_t>>& live_hand_indices;
    int n_opponents;
    int n_turns;
    int n_rivers;
    Hand sampled_hand;
    const LiveCardsHelper& live_cards;
    const EquityCalc& equity_calc;

    RangeCardsData::PlayerEquityMap& flop_store;
    vector<RangeCardsData::PlayerEquityMap>& turn_stores;
    vector<RangeCardsData::PlayerEquityMap>& river_stores;

    array<bool, 52> dead_cards_iter;
    vector<Hand> current_opponents;
    vector<Hand> eval_hands;
};

void recordEquityForCombination(OpponentEnumContext& ctx) {
    vector<Hand> opponent_hands = ctx.current_opponents;
    std::sort(opponent_hands.begin(), opponent_hands.end());

    ctx.eval_hands.clear();
    ctx.eval_hands.push_back(ctx.sampled_hand);
    for (const Hand& h : opponent_hands) { ctx.eval_hands.push_back(h); }

    const vector<uint8_t>& flop = ctx.live_cards.getFlop();

    const vector<double> flop_eq = ctx.equity_calc.calculateEquity(ctx.eval_hands, flop);
    ctx.flop_store.emplace(opponent_hands, static_cast<float>(flop_eq[0]));

    for (int t = 0; t < ctx.n_turns; ++t) {
        const uint8_t turn_card = ctx.live_cards.getTurn(static_cast<uint8_t>(t));
        if (ctx.dead_cards_iter[turn_card]) { continue; }

        vector<uint8_t> turn_community = flop;
        turn_community.push_back(turn_card);

        const vector<double> turn_eq = ctx.equity_calc.calculateEquity(
            ctx.eval_hands, turn_community
        );
        ctx.turn_stores[static_cast<size_t>(t)].emplace(
            opponent_hands, static_cast<float>(turn_eq[0])
        );

        for (int r = 0; r < ctx.n_rivers; ++r) {
            const uint8_t river_card = ctx.live_cards.getRiver(
                static_cast<uint8_t>(t), static_cast<uint8_t>(r)
            );
            if (ctx.dead_cards_iter[river_card] || river_card == turn_card) { continue; }

            vector<uint8_t> river_community = turn_community;
            river_community.push_back(river_card);

            const vector<double> river_eq = ctx.equity_calc.calculateEquity(
                ctx.eval_hands, river_community
            );
            const size_t store_idx = ctx.live_cards.getRiverDataStoreIndex(
                static_cast<uint8_t>(t), static_cast<uint8_t>(r)
            );
            ctx.river_stores[store_idx].emplace(
                opponent_hands, static_cast<float>(river_eq[0])
            );
        }
    }
}

void enumerateOpponentHands(OpponentEnumContext& ctx, int opp_idx) {
    if (opp_idx == ctx.n_opponents) {
        recordEquityForCombination(ctx);
        return;
    }

    for (size_t hi : ctx.live_hand_indices[static_cast<size_t>(opp_idx)]) {
        const Hand h = HandRange::getHandByIndex(hi);
        if (ctx.dead_cards_iter[h[0]] || ctx.dead_cards_iter[h[1]]) { continue; }

        ctx.dead_cards_iter[h[0]] = true;
        ctx.dead_cards_iter[h[1]] = true;
        ctx.current_opponents.push_back(h);

        enumerateOpponentHands(ctx, opp_idx + 1);

        ctx.current_opponents.pop_back();
        ctx.dead_cards_iter[h[0]] = false;
        ctx.dead_cards_iter[h[1]] = false;
    }
}

}  // namespace


RangeCardsData::RangeCardsData(
    vector<RangeMask> range_masks,
    array<uint8_t, 3> flop
) :
    sampled_hand_(EMPTY_HAND),
    range_masks_(std::move(range_masks)),
    live_cards_(flop)
{}


void RangeCardsData::setSampledHand(Hand hand) {
    sampled_hand_ = hand;
    live_cards_.setHands({sampled_hand_});

    initPlayerEquityStores();
    initRoundCardsStores();
}

const Hand& RangeCardsData::getSampledHand() const {
    return sampled_hand_;
}

const vector<uint8_t>& RangeCardsData::getFlop() const {
    return live_cards_.getFlop();
}

int RangeCardsData::getNumberOfTurns() const {
    return live_cards_.getNumberOfTurns();
}

int RangeCardsData::getNumberOfRivers() const {
    return live_cards_.getNumberOfRivers();
}

uint8_t RangeCardsData::getTurn(uint8_t turn_live_index) const {
    return live_cards_.getTurn(turn_live_index);
}

uint8_t RangeCardsData::getRiver(
    uint8_t turn_live_index,
    uint8_t river_live_index
) const {
    return live_cards_.getRiver(turn_live_index, river_live_index);
}

double RangeCardsData::getSampledHandPlayerEquity(
    vector<Hand> opponent_hands,
    uint8_t turn_live_index,
    uint8_t river_live_index
) {
    Stage stage = live_cards_.getStage(turn_live_index, river_live_index);

    sort(opponent_hands.begin(), opponent_hands.end());

    if (stage == Stage::FLOP) {
        return sampled_player_flop_equity_store_.at(opponent_hands);
    } else if (stage == Stage::TURN) {
        PlayerEquityMap& equity_store = sampled_player_turn_equity_stores_[turn_live_index];
        return equity_store.at(opponent_hands);
    } else if (stage == Stage::RIVER) {
        const size_t river_data_store_index = live_cards_.getRiverDataStoreIndex(
            turn_live_index, river_live_index
        );
        PlayerEquityMap& equity_store = sampled_player_river_equity_stores_[river_data_store_index];
        return equity_store.at(opponent_hands);
    } else {
        throw invalid_argument("RangeCardsData::getSampledHandPlayerEquity: invalid stage");
    }
}

const vector<uint8_t>& RangeCardsData::getCanonicalHand(const Hand& hand) const {
    return preflop_canonical_cards_.at(hand).getStageIndepCanonicalCards();
}

uint64_t RangeCardsData::getCanonicalHandId(const Hand& hand) const {
    return preflop_canonical_cards_.at(hand).getStageIndepId();
}

const vector<uint8_t>& RangeCardsData::getSampledCanonicalHand() const {
    return getCanonicalHand(sampled_hand_);
}

uint64_t RangeCardsData::getSampledCanonicalHandId() const {
    return getCanonicalHandId(sampled_hand_);
}

const PlayerStageCanonicalCards& RangeCardsData::getCanonicalCardsData(
    const Hand& hand,
    uint8_t turn_live_index,
    uint8_t river_live_index
) const {
    Stage stage = live_cards_.getStage(turn_live_index, river_live_index);
    if (stage == Stage::FLOP) {
        return flop_canonical_cards_.at(hand);
    } else if (stage == Stage::TURN) {
        return turn_canonical_cards_[turn_live_index].at(hand);
    } else if (stage == Stage::RIVER) {
        const size_t river_data_store_index = live_cards_.getRiverDataStoreIndex(
            turn_live_index, river_live_index
        );
        return river_canonical_cards_[river_data_store_index].at(hand);
    } else {
        throw invalid_argument("RangeCardsData::getCanonicalCardsData: invalid stage");
    }
}

const vector<uint8_t>& RangeCardsData::getStageIndepCanonicalCards(
    const Hand& hand,
    uint8_t turn_live_index,
    uint8_t river_live_index
) const {
    const PlayerStageCanonicalCards& canonical_cards = getCanonicalCardsData(
        hand, turn_live_index, river_live_index
    );
    return canonical_cards.getStageIndepCanonicalCards();
}

const vector<uint8_t>& RangeCardsData::getStageDepCanonicalCards(
    const Hand& hand,
    uint8_t turn_live_index,
    uint8_t river_live_index
) const {
    const PlayerStageCanonicalCards& canonical_cards = getCanonicalCardsData(
        hand, turn_live_index, river_live_index
    );
    return canonical_cards.getStageDepCanonicalCards();
}

uint64_t RangeCardsData::getStateIndepId(
    const Hand& hand,
    uint8_t turn_live_index,
    uint8_t river_live_index
) const {
    const PlayerStageCanonicalCards& canonical_cards = getCanonicalCardsData(
        hand, turn_live_index, river_live_index
    );
    return canonical_cards.getStageIndepId();
}

uint64_t RangeCardsData::getStateDepId(
    const Hand& hand,
    uint8_t turn_live_index,
    uint8_t river_live_index
) const {
    const PlayerStageCanonicalCards& canonical_cards = getCanonicalCardsData(
        hand, turn_live_index, river_live_index
    );
    return canonical_cards.getStageDepId();
}

const vector<uint8_t>& RangeCardsData::getSampledStageIndepCanonicalCards(
    uint8_t turn_live_index,
    uint8_t river_live_index
) const {
    return getStageIndepCanonicalCards(sampled_hand_, turn_live_index, river_live_index);
}

const vector<uint8_t>& RangeCardsData::getSampledStageDepCanonicalCards(
    uint8_t turn_live_index,
    uint8_t river_live_index
) const {
    return getStageDepCanonicalCards(sampled_hand_, turn_live_index, river_live_index);
}

uint64_t RangeCardsData::getSampledStateIndepId(
    uint8_t turn_live_index,
    uint8_t river_live_index
) const {
    return getStateIndepId(sampled_hand_, turn_live_index, river_live_index);
}

uint64_t RangeCardsData::getSampledStateDepId(
    uint8_t turn_live_index,
    uint8_t river_live_index
) const {
    return getStateDepId(sampled_hand_, turn_live_index, river_live_index);
}


// --- private init helpers ----------------------------------------------------

void RangeCardsData::initPlayerEquityStores() {
    const int n_turns = live_cards_.getNumberOfTurns();
    const int n_rivers = live_cards_.getNumberOfRivers();
    const int n_opponents = static_cast<int>(range_masks_.size());
    const array<bool, 52>& dead_cards = live_cards_.getDeadCardsMask();

    sampled_player_flop_equity_store_.clear();
    sampled_player_turn_equity_stores_.assign(
        static_cast<size_t>(n_turns), PlayerEquityMap{}
    );
    sampled_player_river_equity_stores_.assign(
        static_cast<size_t>(n_turns) * static_cast<size_t>(n_rivers), PlayerEquityMap{}
    );

    // Per-opponent live hand indices: hands inside the range mask that do not clash with
    // the flop or the sampled hand. Turn/river clashes are checked per-combination below.
    vector<vector<size_t>> live_hand_indices(n_opponents);
    for (int i = 0; i < n_opponents; ++i) {
        for (size_t hi = 0; hi < 1326; ++hi) {
            if (!range_masks_[i][hi]) { continue; }
            const Hand h = HandRange::getHandByIndex(hi);
            if (dead_cards[h[0]] || dead_cards[h[1]]) { continue; }
            live_hand_indices[i].push_back(hi);
        }
    }

    OpponentEnumContext ctx{
        .live_hand_indices = live_hand_indices,
        .n_opponents = n_opponents,
        .n_turns = n_turns,
        .n_rivers = n_rivers,
        .sampled_hand = sampled_hand_,
        .live_cards = live_cards_,
        .equity_calc = EquityCalc::instance(),
        .flop_store = sampled_player_flop_equity_store_,
        .turn_stores = sampled_player_turn_equity_stores_,
        .river_stores = sampled_player_river_equity_stores_,
        .dead_cards_iter = dead_cards,
        .current_opponents = {},
        .eval_hands = {},
    };
    ctx.current_opponents.reserve(static_cast<size_t>(n_opponents));
    ctx.eval_hands.reserve(static_cast<size_t>(n_opponents + 1));

    enumerateOpponentHands(ctx, 0);
}


void RangeCardsData::initRoundCardsStores() {
    const int n_turns = live_cards_.getNumberOfTurns();
    const int n_rivers = live_cards_.getNumberOfRivers();
    const array<bool, 52>& dead_cards = live_cards_.getDeadCardsMask();
    const vector<uint8_t>& flop = live_cards_.getFlop();

    preflop_canonical_cards_.clear();
    flop_canonical_cards_.clear();
    turn_canonical_cards_.assign(static_cast<size_t>(n_turns), PlayerCanonicalMap{});
    river_canonical_cards_.assign(
        static_cast<size_t>(n_turns) * static_cast<size_t>(n_rivers), PlayerCanonicalMap{}
    );

    // Hands we need canonical data for: sampled hand plus any hand present in any opponent range.
    unordered_set<Hand, HandHash> relevant_hands;
    relevant_hands.insert(sampled_hand_);
    for (const RangeMask& mask : range_masks_) {
        for (size_t hi = 0; hi < 1326; ++hi) {
            if (!mask[hi]) { continue; }
            relevant_hands.insert(HandRange::getHandByIndex(hi));
        }
    }

    const vector<uint8_t> empty_community;
    for (const Hand& h : relevant_hands) {
        preflop_canonical_cards_.emplace(h, PlayerStageCanonicalCards(h, empty_community));

        if (dead_cards[h[0]] || dead_cards[h[1]]) {
            continue;
        }
        flop_canonical_cards_.emplace(h, PlayerStageCanonicalCards(h, flop));
    }

    for (int t = 0; t < n_turns; ++t) {
        const uint8_t turn_card = live_cards_.getTurn(static_cast<uint8_t>(t));
        vector<uint8_t> turn_community = flop;
        turn_community.push_back(turn_card);

        PlayerCanonicalMap& turn_map = turn_canonical_cards_[static_cast<size_t>(t)];
        for (const Hand& h : relevant_hands) {
            if (dead_cards[h[0]] || dead_cards[h[1]]) { continue; }
            if (h[0] == turn_card || h[1] == turn_card) { continue; }
            turn_map.emplace(h, PlayerStageCanonicalCards(h, turn_community));
        }

        for (int r = 0; r < n_rivers; ++r) {
            const uint8_t river_card = live_cards_.getRiver(
                static_cast<uint8_t>(t), static_cast<uint8_t>(r)
            );
            if (river_card == turn_card) { continue; }

            vector<uint8_t> river_community = turn_community;
            river_community.push_back(river_card);

            const size_t store_idx = live_cards_.getRiverDataStoreIndex(
                static_cast<uint8_t>(t), static_cast<uint8_t>(r)
            );
            PlayerCanonicalMap& river_map = river_canonical_cards_[store_idx];
            for (const Hand& h : relevant_hands) {
                if (dead_cards[h[0]] || dead_cards[h[1]]) { continue; }
                if (h[0] == turn_card || h[1] == turn_card) { continue; }
                if (h[0] == river_card || h[1] == river_card) { continue; }
                river_map.emplace(h, PlayerStageCanonicalCards(h, river_community));
            }
        }
    }
}

}  // namespace mixed_cards
