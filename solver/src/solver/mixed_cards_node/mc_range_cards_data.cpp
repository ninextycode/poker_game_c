#include "solver/mixed_cards_node/mc_range_cards_data.h"

#include "hand_data/hand.h"
#include "hand_data/stage.h"
#include "round_view/canonical_form_cards.h"
#include "solver/round_cards/equity_calc.h"
#include "solver/round_cards/player_round_cards.h"
#include "solver/straregy_key/cards_cluster_map.h"
#include <algorithm>
#include <mutex>
#include <stdexcept>
#include <unordered_set>
#include <utility>


namespace mixed_cards {

namespace {

vector<uint32_t> cardsToObservedClusters(
    const vector<uint8_t>& cards,
    const CardsClusterMap& cards_cluster_map
) {
    vector<uint32_t> observed_clusters;

    if (cards.size() >= 2) {
        Hand hand(cards[0], cards[1]);
        observed_clusters.push_back(cards_cluster_map.getPreflopCluster(hand));
    } 
    
    if (cards.size() >= 5) {
        vector<uint8_t> flop_cards(cards.begin(), cards.begin() + 5);
        vector<uint8_t> stage_indep_flop = CanonicalFormCards::cardsToCanonicalForm(
            flop_cards, CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
        );
        observed_clusters.push_back(cards_cluster_map.getFlopCluster(stage_indep_flop));
    }
    
    if (cards.size() >= 6) {
        vector<uint8_t> turn_cards(cards.begin(), cards.begin() + 6);
        vector<uint8_t> stage_indep_turn = CanonicalFormCards::cardsToCanonicalForm(
            turn_cards, CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
        );
        observed_clusters.push_back(cards_cluster_map.getTurnCluster(stage_indep_turn));
    }
    
    if (cards.size() == 7) {
        const vector<uint8_t>& river_cards = cards;
        vector<uint8_t> stage_indep_river = CanonicalFormCards::cardsToCanonicalForm(
            river_cards, CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
        );
        observed_clusters.push_back(cards_cluster_map.getRiverCluster(stage_indep_river));
    } else if (cards.size() > 7) {
        throw invalid_argument("cardsToObservedClusters: invalid cards size");
    }

    return observed_clusters;
}

} // namespace

/* 

RangeCardsData::RangeCardsData(
    vector<RangeMask> range_masks,
    array<uint8_t, 3> flop
) :
    sampled_hand_(EMPTY_HAND),
    range_masks_(std::move(range_masks)),
    live_cards_helper_(flop)
{
    live_cards_helper_.setHands({EMPTY_HAND});
}


void RangeCardsData::setSampledHand(Hand hand) {
    sampled_hand_ = hand;
    live_cards_helper_.setHands({sampled_hand_});

    initLiveRangeHands();
    initPlayerEquityStores();
    initRoundCardsStores();
}

const Hand& RangeCardsData::getSampledHand() const {
    return sampled_hand_;
}

const vector<uint8_t>& RangeCardsData::getFlop() const {
    return live_cards_helper_.getFlop();
}

int RangeCardsData::getNumberOfTurns() const {
    return live_cards_helper_.getNumberOfTurns();
}

int RangeCardsData::getNumberOfRivers() const {
    return live_cards_helper_.getNumberOfRivers();
}

uint8_t RangeCardsData::getCardByLiveIndex(uint8_t turn_live_index, uint8_t river_live_index) const {
    return live_cards_helper_.getCardByLiveIndex(turn_live_index, river_live_index);
}

uint8_t RangeCardsData::getTurn(uint8_t turn_live_index) const {
    return live_cards_helper_.getTurn(turn_live_index);
}

uint8_t RangeCardsData::getRiver(
    uint8_t turn_live_index,
    uint8_t river_live_index
) const {
    return live_cards_helper_.getRiver(turn_live_index, river_live_index);
}

double RangeCardsData::getSampledHandPlayerEquity(
    vector<Hand> opponent_hands,
    uint8_t turn_live_index,
    uint8_t river_live_index
) {
    Stage stage = live_cards_helper_.getStage(turn_live_index, river_live_index);

    sort(opponent_hands.begin(), opponent_hands.end());

    if (stage == Stage::FLOP) {
        return sampled_player_flop_equity_map_.at(opponent_hands);
    } else if (stage == Stage::TURN) {
        PlayerEquityMap& equity_store = sampled_player_turn_equity_map_[turn_live_index];
        return equity_store.at(opponent_hands);
    } else if (stage == Stage::RIVER) {
        const size_t river_data_store_index = live_cards_helper_.getRiverDataStoreIndex(
            turn_live_index, river_live_index
        );
        PlayerEquityMap& equity_store = sampled_player_river_equity_map_[river_data_store_index];
        return equity_store.at(opponent_hands);
    } else {
        throw invalid_argument("RangeCardsData::getSampledHandPlayerEquity: invalid stage");
    }
}

const vector<uint8_t>& RangeCardsData::getCanonicalHand(const Hand& hand) const {
    return preflop_canonical_cards_.at(hand).getStageIndepCanonicalCards();
}

uint64_t RangeCardsData::getPreflopClusterMapKey(const Hand& hand) const {
    return preflop_canonical_cards_.at(hand).getClusterMapKey();
}

const vector<uint8_t>& RangeCardsData::getSampledCanonicalHand() const {
    return getCanonicalHand(sampled_hand_);
}

uint64_t RangeCardsData::getSampledPreflopClusterMapKey() const {
    return getPreflopClusterMapKey(sampled_hand_);
}

const PlayerStageCanonicalCards& RangeCardsData::getCanonicalCardsData(
    const Hand& hand,
    uint8_t turn_live_index,
    uint8_t river_live_index
) const {
    Stage stage = live_cards_helper_.getStage(turn_live_index, river_live_index);
    if (stage == Stage::FLOP) {
        return flop_canonical_cards_.at(hand);
    } else if (stage == Stage::TURN) {
        return turn_canonical_cards_[turn_live_index].at(hand);
    } else if (stage == Stage::RIVER) {
        const size_t river_data_store_index = live_cards_helper_.getRiverDataStoreIndex(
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

uint64_t RangeCardsData::getClusterMapKey(
    const Hand& hand,
    uint8_t turn_live_index,
    uint8_t river_live_index
) const {
    const PlayerStageCanonicalCards& canonical_cards = getCanonicalCardsData(
        hand, turn_live_index, river_live_index
    );
    return canonical_cards.getClusterMapKey();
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

uint64_t RangeCardsData::getSampledClusterMapKey(
    uint8_t turn_live_index,
    uint8_t river_live_index
) const {
    return getClusterMapKey(sampled_hand_, turn_live_index, river_live_index);
}

void RangeCardsData::initLiveRangeHands() {
    // includes the sampled hand and the flop
    const array<bool, 52>& dead_cards = live_cards_helper_.getDeadCardsMask();

    live_range_hands_.clear();
    for (size_t pl_idx = 0; pl_idx < range_masks_.size(); ++pl_idx) {
        const RangeMask& mask = range_masks_[pl_idx];
        vector<Hand> hands;
        for (size_t hi = 0; hi < 1326; ++hi) {
            if (!mask[hi]) { continue; }
            
            Hand h = Hand::from1326Index(hi);
            if (dead_cards[h[0]] || dead_cards[h[1]]) { continue; }

            hands.push_back(h);
        }
        live_range_hands_.push_back(std::move(hands));
    }
}


void RangeCardsData::initPlayerEquityStores() {
    const int n_turns = live_cards_helper_.getNumberOfTurns();
    const int n_rivers = live_cards_helper_.getNumberOfRivers();

    sampled_player_flop_equity_map_.clear();
    sampled_player_turn_equity_map_.assign(n_turns, PlayerEquityMap{});
    sampled_player_river_equity_map_.assign(n_turns * n_rivers, PlayerEquityMap{});

    // consider all possible opponent sets
    uint32_t n_ranged_players = range_masks_.size();
    uint32_t max_pl_bit_mask = (1 << n_ranged_players) - 1;
    vector<vector<int>> opponent_sets;
    for (uint32_t pl_bit_mask = 0; pl_bit_mask <= max_pl_bit_mask; ++pl_bit_mask) {
        vector<int> pl_indices;
        for (uint32_t i = 0; i < n_ranged_players; ++i) {
            if (pl_bit_mask & (1 << i)) {
                pl_indices.push_back(i);
            }
        }
        opponent_sets.push_back(pl_indices);
    }

    // for each opponent set, iterate over all possible hands for flop, turn and river
    for (const vector<int>& opponent_set : opponent_sets) {
        initPlayerEquityStoresForOpponentSet(opponent_set);
    }
}

void RangeCardsData::initPlayerEquityStoresForOpponentSet(const vector<int>& opponent_set) {
    size_t n_unique_hand_combs = 1;
    for (int pl_idx : opponent_set) {
        n_unique_hand_combs *= live_range_hands_[pl_idx].size();
    }

    vector<uint8_t> community_cards = live_cards_helper_.getFlop();
    
    const EquityCalc& equity_calc = EquityCalc::instance();

    for (size_t hand_comb_idx = 0; hand_comb_idx < n_unique_hand_combs; ++hand_comb_idx) {
        array<bool, 52> opp_hands_cards_mask = live_cards_helper_.getDeadCardsMask();
        vector<Hand> opponent_hands;
        size_t curr_hand_comb_idx = hand_comb_idx;
        for (int pl_idx : opponent_set) {
            size_t hand_idx = curr_hand_comb_idx % live_range_hands_[pl_idx].size();
            curr_hand_comb_idx /= live_range_hands_[pl_idx].size();
            Hand h = live_range_hands_[pl_idx][hand_idx];

            if (opp_hands_cards_mask[h[0]] || opp_hands_cards_mask[h[1]]) {
                opponent_hands.clear();
                break;
            }

            opp_hands_cards_mask[h[0]] = true;
            opp_hands_cards_mask[h[1]] = true;
            opponent_hands.push_back(h);
        }

        if (opponent_hands.empty()) {
            continue;
        }

        std::sort(opponent_hands.begin(), opponent_hands.end());

        if (sampled_player_flop_equity_map_.contains(opponent_hands)) {
            continue;
        }

        vector<Hand> all_hands = {sampled_hand_};
        for (const Hand& h : opponent_hands) { all_hands.push_back(h); }

        double sampled_hand_flop_eq = equity_calc.calculateEquity(
            all_hands, community_cards
        )[0];

        sampled_player_flop_equity_map_.emplace(opponent_hands, float(sampled_hand_flop_eq));

        const int n_turns = live_cards_helper_.getNumberOfTurns();
        for (int t = 0; t < n_turns; ++t) {
            const uint8_t turn_card = live_cards_helper_.getTurn(t);
            if (opp_hands_cards_mask[turn_card]) { continue; }

            community_cards.push_back(turn_card);

            double sampled_hand_turn_eq = equity_calc.calculateEquity(
                all_hands, community_cards
            )[0];
            sampled_player_turn_equity_map_[t].emplace(
                opponent_hands, float(sampled_hand_turn_eq)
            );

            const int n_rivers = live_cards_helper_.getNumberOfRivers();
            for (int r = 0; r < n_rivers; ++r) {
                const uint8_t river_card = live_cards_helper_.getRiver(t, r);
                if (opp_hands_cards_mask[river_card]) { continue; }

                community_cards.push_back(river_card);

                double sampled_hand_river_eq = equity_calc.calculateEquity(
                    all_hands, community_cards
                )[0];

                size_t river_idx = live_cards_helper_.getRiverDataStoreIndex(t, r);
                sampled_player_river_equity_map_[river_idx].emplace(
                    opponent_hands, float(sampled_hand_river_eq)
                );

                community_cards.pop_back();
            }

            community_cards.pop_back();
        }
    }
}

void RangeCardsData::initRoundCardsStores() {
    // TODO avoid full recompute, even though the storage is based on live indexing
    // and they change with each sampled hand, we need to review the data design

    const int n_turns = live_cards_helper_.getNumberOfTurns();
    const int n_rivers = live_cards_helper_.getNumberOfRivers();
    const array<bool, 52>& dead_cards = live_cards_helper_.getDeadCardsMask();
    const vector<uint8_t>& flop = live_cards_helper_.getFlop();

    preflop_canonical_cards_.clear();
    flop_canonical_cards_.clear();
    turn_canonical_cards_.assign(n_turns, PlayerCanonicalMap{});
    river_canonical_cards_.assign(n_turns * n_rivers, PlayerCanonicalMap{});

    // Hands we need canonical data for: sampled hand plus any hand present in any opponent range.
    unordered_set<Hand, HandHash> relevant_hands;
    relevant_hands.insert(sampled_hand_);
    for (const RangeMask& mask : range_masks_) {
        for (size_t hi = 0; hi < 1326; ++hi) {
            if (!mask[hi]) { continue; }
            relevant_hands.insert(Hand::from1326Index(hi));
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
        const uint8_t turn_card = live_cards_helper_.getTurn(t);
        vector<uint8_t> turn_community = flop;
        turn_community.push_back(turn_card);

        PlayerCanonicalMap& turn_map = turn_canonical_cards_[t];
        for (const Hand& h : relevant_hands) {
            if (dead_cards[h[0]] || dead_cards[h[1]]) { continue; }
            if (h[0] == turn_card || h[1] == turn_card) { continue; }
            turn_map.emplace(h, PlayerStageCanonicalCards(h, turn_community));
        }

        for (int r = 0; r < n_rivers; ++r) {
            const uint8_t river_card = live_cards_helper_.getRiver(t, r);

            if (river_card == turn_card) { continue; }

            vector<uint8_t> river_community = turn_community;
            river_community.push_back(river_card);

            const size_t store_idx = live_cards_helper_.getRiverDataStoreIndex(t, r);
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


// --- ARangeCardsDataView ---------------------------------------------------------------------

ARangeCardsDataView::ARangeCardsDataView(
    const RangeCardsData& range_cards_data,
    int player_index,
    Stage stage,
    uint8_t turn_live_index,
    uint8_t river_live_index
) :
    range_cards_data_(range_cards_data),
    player_index_(player_index),
    stage_(stage),
    turn_live_index_(turn_live_index),
    river_live_index_(river_live_index)
{
    raiseOnInvalidLiveIndex(stage, turn_live_index, river_live_index);
}

Stage ARangeCardsDataView::getStage() const {
    return stage_;
}

int ARangeCardsDataView::getPlayerIndex() const {
    return player_index_;
}

uint8_t ARangeCardsDataView::getTurnLiveIndex() const {
    return turn_live_index_;
}

uint8_t ARangeCardsDataView::getRiverLiveIndex() const {
    return river_live_index_;
}

void ARangeCardsDataView::raiseOnInvalidStage(Stage stage) const {
    if (stage > stage_) {
        throw invalid_argument(
            "ARangeCardsDataView::getCommunityCards: stage is greater than the stage of the view"
        );
    }
}

void ARangeCardsDataView::raiseOnInvalidLiveIndex(
    Stage stage,
    uint8_t turn_live_index,
    uint8_t river_live_index
) const {
    if (stage == Stage::TURN && turn_live_index == Card::NOT_SET) {
        throw invalid_argument(
            "ARangeCardsDataView: turn_live_index must be set if stage is TURN"
        );
    }
    if (stage == Stage::RIVER && (river_live_index == Card::NOT_SET || turn_live_index == Card::NOT_SET)) {
        throw invalid_argument(
            "ARangeCardsDataView: river_live_index and turn_live_index must be set if stage is RIVER"
        );
    }

    const int n_turns = range_cards_data_.getNumberOfTurns();
    const int n_rivers = range_cards_data_.getNumberOfRivers();

    if (turn_live_index != Card::NOT_SET && turn_live_index >= static_cast<uint8_t>(n_turns)) {
        throw invalid_argument("ARangeCardsDataView: turn_live_index out of range");
    }
    if (river_live_index != Card::NOT_SET && river_live_index >= static_cast<uint8_t>(n_rivers)) {
        throw invalid_argument("ARangeCardsDataView: river_live_index out of range");
    }
}

vector<uint8_t> ARangeCardsDataView::getCommunityCards(Stage stage) const {
    raiseOnInvalidStage(stage);

    vector<uint8_t> community_cards;
    if (stage >= Stage::FLOP) {
        const vector<uint8_t>& flop = range_cards_data_.getFlop();
        community_cards.assign(flop.begin(), flop.end());
    } else if (stage >= Stage::TURN) {
        const uint8_t turn = range_cards_data_.getTurn(turn_live_index_);
        community_cards.push_back(turn);
    } else if (stage >= Stage::RIVER) {
        const uint8_t river = range_cards_data_.getRiver(turn_live_index_, river_live_index_);
        community_cards.push_back(river);
    } else {
        throw invalid_argument("ARangeCardsDataView::getCommunityCards: invalid stage");
    }
    return community_cards;
}

vector<uint8_t> ARangeCardsDataView::getCommunityCards() const {
    return getCommunityCards(stage_);
}


// --- ExploiterCardsDataView ------------------------------------------------------------------

ExploiterCardsDataView::ExploiterCardsDataView(
    const RangeCardsData& range_cards_data,
    int player_index,
    Stage stage,
    uint8_t turn_live_index,
    uint8_t river_live_index
) :
    ARangeCardsDataView(
        range_cards_data,
        player_index,
        stage,
        turn_live_index,
        river_live_index
    )
{}

const Hand& ExploiterCardsDataView::getHand() const {
    return range_cards_data_.getSampledHand();
}

const vector<uint8_t>& ExploiterCardsDataView::getStageIndepCanonicalCards(Stage stage) const {
    raiseOnInvalidStage(stage);

    if (stage == Stage::PREFLOP) {
        return range_cards_data_.getSampledCanonicalHand();
    } else if (stage == Stage::FLOP) {
        return range_cards_data_.getSampledStageIndepCanonicalCards(
            Card::NOT_SET,
            Card::NOT_SET
        );
    } else if (stage == Stage::TURN) {
        return range_cards_data_.getSampledStageIndepCanonicalCards(
            turn_live_index_,
            Card::NOT_SET
        );
    } else if (stage == Stage::RIVER || stage == Stage::SHOWDOWN) {
        return range_cards_data_.getSampledStageIndepCanonicalCards(
            turn_live_index_,
            river_live_index_
        );
    } else {
        throw invalid_argument("ExploiterCardsDataView::getStageIndepCanonicalCards: invalid stage");
    }
}

const vector<uint8_t>& ExploiterCardsDataView::getStageDepCanonicalCards(Stage stage) const {
    raiseOnInvalidStage(stage);

    if (stage == Stage::PREFLOP) {
        return range_cards_data_.getSampledCanonicalHand();
    } else if (stage == Stage::FLOP) {
        return range_cards_data_.getSampledStageDepCanonicalCards(
            Card::NOT_SET,
            Card::NOT_SET
        );
    } else if (stage == Stage::TURN) {
        return range_cards_data_.getSampledStageDepCanonicalCards(
            turn_live_index_,
            Card::NOT_SET
        );
    } else if (stage == Stage::RIVER || stage == Stage::SHOWDOWN) {
        return range_cards_data_.getSampledStageDepCanonicalCards(
            turn_live_index_,
            river_live_index_
        );
    } else {
        throw invalid_argument("ExploiterCardsDataView::getStageDepCanonicalCards: invalid stage");
    }
}

uint64_t ExploiterCardsDataView::getClusterMapKey(Stage stage) const {
    raiseOnInvalidStage(stage);

    if (stage == Stage::PREFLOP) {
        return range_cards_data_.getSampledPreflopClusterMapKey();
    } else if (stage == Stage::FLOP) {
        return range_cards_data_.getSampledClusterMapKey(Card::NOT_SET, Card::NOT_SET);
    } else if (stage == Stage::TURN) {
        return range_cards_data_.getSampledClusterMapKey(turn_live_index_, Card::NOT_SET);
    } else if (stage == Stage::RIVER || stage == Stage::SHOWDOWN) {
        return range_cards_data_.getSampledClusterMapKey(turn_live_index_, river_live_index_);
    } else {
        throw invalid_argument("ExploiterCardsDataView::getClusterMapKey: invalid stage");
    }
}

// --- RangeCardsDataView ----------------------------------------------------------------------

RangeCardsDataView::RangeCardsDataView(
    const RangeCardsData& range_cards_data,
    int player_index,
    Stage stage,
    uint8_t turn_live_index,
    uint8_t river_live_index
) :
    ARangeCardsDataView(
        range_cards_data,
        player_index,
        stage,
        turn_live_index,
        river_live_index
    )
{}


const vector<uint8_t>& RangeCardsDataView::getStageIndepCanonicalCards(
    const Hand& hand,
    Stage stage
) const {
    raiseOnInvalidStage(stage);
    raiseOnInvalidLiveIndex(stage, turn_live_index_, river_live_index_);

    if (stage == Stage::PREFLOP) {
        return range_cards_data_.getCanonicalHand(hand);
    } else if (stage == Stage::FLOP) {
        return range_cards_data_.getStageIndepCanonicalCards(hand, Card::NOT_SET, Card::NOT_SET);
    } else if (stage == Stage::TURN) {
        return range_cards_data_.getStageIndepCanonicalCards(hand, turn_live_index_, Card::NOT_SET);
    } else if (stage == Stage::RIVER || stage == Stage::SHOWDOWN) {
        return range_cards_data_.getStageIndepCanonicalCards(
            hand,
            turn_live_index_,
            river_live_index_
        );
    } else {
        throw invalid_argument("RangeCardsDataView::getStageIndepCanonicalCards: invalid stage");
    }
}

const vector<uint8_t>& RangeCardsDataView::getStageDepCanonicalCards(
    const Hand& hand,
    Stage stage
) const {
    raiseOnInvalidStage(stage);

    if (stage == Stage::PREFLOP) {
        return range_cards_data_.getCanonicalHand(hand);
    } else if (stage == Stage::FLOP) {
        return range_cards_data_.getStageDepCanonicalCards(hand, Card::NOT_SET, Card::NOT_SET);
    } else if (stage == Stage::TURN) {
        return range_cards_data_.getStageDepCanonicalCards(hand, turn_live_index_, Card::NOT_SET);
    } else if (stage == Stage::RIVER || stage == Stage::SHOWDOWN) {
        return range_cards_data_.getStageDepCanonicalCards(hand, turn_live_index_, river_live_index_);
    } else {
        throw invalid_argument("RangeCardsDataView::getStageDepCanonicalCards: invalid stage");
    }
}

uint64_t RangeCardsDataView::getClusterMapKey(const Hand& hand, Stage stage) const {
    raiseOnInvalidStage(stage);

    if (stage == Stage::PREFLOP) {
        return range_cards_data_.getPreflopClusterMapKey(hand);
    } else if (stage == Stage::FLOP) {
        return range_cards_data_.getClusterMapKey(hand, Card::NOT_SET, Card::NOT_SET);
    } else if (stage == Stage::TURN) {
        return range_cards_data_.getClusterMapKey(hand, turn_live_index_, Card::NOT_SET);
    } else if (stage == Stage::RIVER || stage == Stage::SHOWDOWN) {
        return range_cards_data_.getClusterMapKey(hand, turn_live_index_, river_live_index_);
    } else {
        throw invalid_argument("RangeCardsDataView::getClusterMapKey: invalid stage");
    }
}

*/

// --- ClusterCardsKeyMap ----------------------------------------------------------------------

ClusterCardsKeyMap::ClusterCardsKeyMap(
    shared_ptr<const CardsClusterMap> cards_cluster_map
) : 
    cards_cluster_map_(std::move(cards_cluster_map)) 
{}

uint64_t ClusterCardsKeyMap::sdCanonIdFromCards(
    vector<uint8_t> cards,
    mutex& raw_to_sd_mu,
    unordered_map<uint64_t, uint64_t>& raw_id_to_sd_canon_id
) {
    uint64_t raw_id = CanonicalFormCards::getCardsFormId(cards.data(), cards.size());

    {
        lock_guard<mutex> lock(raw_to_sd_mu);
        auto it = raw_id_to_sd_canon_id.find(raw_id);
        if (it != raw_id_to_sd_canon_id.end()) {
            return it->second;
        }
    }

    vector<uint8_t> sd_canon_cards = CanonicalFormCards::cardsToCanonicalForm(
        cards,
        CanonicalFormCards::CanonicalFormType::STAGE_DEPENDENT
    );
    uint64_t sd_canon_id = CanonicalFormCards::getCardsFormId(
        sd_canon_cards.data(), sd_canon_cards.size()
    );

    {
        lock_guard<mutex> lock(raw_to_sd_mu);
        auto [it, _] = raw_id_to_sd_canon_id.emplace(raw_id, sd_canon_id);
        return it->second;
    }
}

uint64_t ClusterCardsKeyMap::getFlopSdCanonId(const Hand& hand, const vector<uint8_t>& flop) {
    vector<uint8_t> cards{hand[0], hand[1], flop[0], flop[1], flop[2]};
    return sdCanonIdFromCards(cards, flop_raw_to_sd_mu_, flop_raw_id_to_sd_canon_id_);
}

uint64_t ClusterCardsKeyMap::getTurnSdCanonId(const Hand& hand, const vector<uint8_t>& turn) {
    vector<uint8_t> cards{hand[0], hand[1], turn[0], turn[1], turn[2], turn[3]};
    return sdCanonIdFromCards(cards, turn_raw_to_sd_mu_, turn_raw_id_to_sd_canon_id_);
}

uint64_t ClusterCardsKeyMap::getRiverSdCanonId(const Hand& hand, const vector<uint8_t>& river) {
    vector<uint8_t> cards{
        hand[0], hand[1], river[0], river[1], river[2], river[3], river[4]
    };
    return sdCanonIdFromCards(cards, river_raw_to_sd_mu_, river_raw_id_to_sd_canon_id_);
}

const ClusterCardsKey& ClusterCardsKeyMap::getFlopClusterCardsKey(uint64_t flop_sd_canon_id) {
    {
        lock_guard<mutex> lock(flop_key_mu_);
        auto it = flop_sd_canon_id_to_cluster_key_.find(flop_sd_canon_id);
        if (it != flop_sd_canon_id_to_cluster_key_.end()) {
            return it->second;
        }
    }

    vector<uint8_t> flop_cards = CanonicalFormCards::getCardsById(flop_sd_canon_id, 5);
    vector<uint32_t> clusters = cardsToObservedClusters(flop_cards, *cards_cluster_map_);

    {
        lock_guard<mutex> lock(flop_key_mu_);
        auto [it, _] = flop_sd_canon_id_to_cluster_key_.emplace(flop_sd_canon_id, std::move(clusters));
        return it->second;
    }
}

const ClusterCardsKey& ClusterCardsKeyMap::getTurnClusterCardsKey(uint64_t turn_sd_canon_id) {
    {
        lock_guard<mutex> lock(turn_key_mu_);
        auto it = turn_sd_canon_id_to_cluster_key_.find(turn_sd_canon_id);
        if (it != turn_sd_canon_id_to_cluster_key_.end()) {
            return it->second;
        }
    }

    vector<uint8_t> turn_cards = CanonicalFormCards::getCardsById(turn_sd_canon_id, 6);
    vector<uint32_t> clusters = cardsToObservedClusters(turn_cards, *cards_cluster_map_);

    {
        lock_guard<mutex> lock(turn_key_mu_);
        auto [it, _] = turn_sd_canon_id_to_cluster_key_.emplace(turn_sd_canon_id, std::move(clusters));
        return it->second;
    }
}

const ClusterCardsKey& ClusterCardsKeyMap::getRiverClusterCardsKey(uint64_t river_sd_canon_id) {
    {
        lock_guard<mutex> lock(river_key_mu_);
        auto it = river_sd_canon_id_to_cluster_key_.find(river_sd_canon_id);
        if (it != river_sd_canon_id_to_cluster_key_.end()) {
            return it->second;
        }
    }

    vector<uint8_t> river_cards = CanonicalFormCards::getCardsById(river_sd_canon_id, 7);
    vector<uint32_t> clusters = cardsToObservedClusters(river_cards, *cards_cluster_map_);

    {
        lock_guard<mutex> lock(river_key_mu_);
        auto [it, _] = river_sd_canon_id_to_cluster_key_.emplace(river_sd_canon_id, std::move(clusters));
        return it->second;
    }
}

const ClusterCardsKey& ClusterCardsKeyMap::getClusterCardsKey(
    const Hand& hand,
    const vector<uint8_t>& community_cards
) {
    switch (community_cards.size()) {
        case 3:
            return getFlopClusterCardsKey(getFlopSdCanonId(hand, community_cards));
        case 4:
            return getTurnClusterCardsKey(getTurnSdCanonId(hand, community_cards));
        case 5:
            return getRiverClusterCardsKey(getRiverSdCanonId(hand, community_cards));
        default:
            throw invalid_argument("ClusterCardsKeyMap::getClusterCardsKey: invalid community cards size");
    }
}


// --- TwoPlayerEquityMap ----------------------------------------------------------------------


double TwoPlayerEquityMap::calculateEquityFirstPlayer(
    const Hand& first_player,
    const vector<Hand>& opponents,
    const vector<uint8_t>& community_cards
) {
    assert(opponents.size() == 1);

    vector<Hand> hands = {first_player, opponents[0]};
    
    CanonicalFormCards::RelabeledHandsAndBoard canonical_form =
        CanonicalFormCards::handsAndBoardToCanonical(
            hands, community_cards,
            CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
        );
    
    uint64_t equity_key = canonical_form.form_id;
    
    bool hands_swapped = canonical_form.hands[0].original_index != 0;

    {
        lock_guard<mutex> lock(equity_map_mutex_);
        auto it = state_indep_to_first_equity_.find(equity_key);
        if (it != state_indep_to_first_equity_.end()) {
            double value = it->second;
            if (hands_swapped) {
                return 1.0 - value;
            } else {
                return value;
            }
        }
    }

    bool is_canonical = true;
    
    double value = EquityCalc::instance().calculateEquityFirstPlayer(
        canonical_form.hands[0].hand,
        canonical_form.hands[1].hand,
        canonical_form.community_cards,
        is_canonical
    );

    {
        lock_guard<mutex> lock(equity_map_mutex_);
        state_indep_to_first_equity_.emplace(equity_key, value);
        if (hands_swapped) {
            return 1.0 - value;
        } else {
            return value;
        }
    }
}


}  // namespace mixed_cards
