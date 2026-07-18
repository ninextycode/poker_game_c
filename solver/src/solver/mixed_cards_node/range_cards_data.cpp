#include "solver/mixed_cards_node/range_cards_data.h"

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


// --- ClusterCardsKeyMap ----------------------------------------------------------------------

CardsClusterKeyMap::CardsClusterKeyMap(
    shared_ptr<const CardsClusterMap> cards_cluster_map
) : 
    cards_cluster_map_(std::move(cards_cluster_map)) 
{}

uint64_t CardsClusterKeyMap::sdCanonIdFromCards(
    vector<uint8_t> cards,
    mutex& raw_to_sd_mu,
    gtl::flat_hash_map<uint64_t, uint64_t>& raw_id_to_sd_canon_id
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

uint64_t CardsClusterKeyMap::getFlopSdCanonId(
    const Hand& hand, span<const uint8_t> flop
) const {
    vector<uint8_t> cards{hand[0], hand[1], flop[0], flop[1], flop[2]};
    return sdCanonIdFromCards(cards, flop_raw_to_sd_mu_, flop_raw_id_to_sd_canon_id_);
}

uint64_t CardsClusterKeyMap::getTurnSdCanonId(
    const Hand& hand, span<const uint8_t> turn
) const {
    vector<uint8_t> cards{hand[0], hand[1], turn[0], turn[1], turn[2], turn[3]};
    return sdCanonIdFromCards(cards, turn_raw_to_sd_mu_, turn_raw_id_to_sd_canon_id_);
}

uint64_t CardsClusterKeyMap::getRiverSdCanonId(
    const Hand& hand, span<const uint8_t> river
) const {
    vector<uint8_t> cards{
        hand[0], hand[1], river[0], river[1], river[2], river[3], river[4]
    };
    return sdCanonIdFromCards(cards, river_raw_to_sd_mu_, river_raw_id_to_sd_canon_id_);
}

const CardsClusterKey& CardsClusterKeyMap::getFlopClusterCardsKey(uint64_t flop_sd_canon_id) const {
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
        auto [it, _] = flop_sd_canon_id_to_cluster_key_.emplace(
            flop_sd_canon_id, CardsClusterKey(clusters)
        );
        return it->second;
    }
}

const CardsClusterKey& CardsClusterKeyMap::getTurnClusterCardsKey(uint64_t turn_sd_canon_id) const {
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
        auto [it, _] = turn_sd_canon_id_to_cluster_key_.emplace(
            turn_sd_canon_id, CardsClusterKey(clusters)
        );
        return it->second;
    }
}

const CardsClusterKey& CardsClusterKeyMap::getRiverClusterCardsKey(uint64_t river_sd_canon_id) const {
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
        auto [it, _] = river_sd_canon_id_to_cluster_key_.emplace(
            river_sd_canon_id, CardsClusterKey(clusters)
        );
        return it->second;
    }
}

CardsClusterKey CardsClusterKeyMap::getClusterCardsKey(
    const Hand& hand,
    span<const uint8_t> community_cards
) const {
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
    span<const Hand> opponents,
    span<const uint8_t> community_cards
) const {
    if(opponents.size() != 1) {
        throw invalid_argument("TwoPlayerEquityMap::calculateEquityFirstPlayer: opponents size must be 1");
    }

    vector<Hand> hands = {first_player, opponents[0]};
    
    // TODO update when canonical form is using span
    CanonicalFormCards::RelabeledHandsAndBoard canonical_form =
        CanonicalFormCards::handsAndBoardToCanonical(
            hands, vector<uint8_t>(community_cards.begin(), community_cards.end()),
            CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
        );
    
    uint64_t equity_key = canonical_form.form_id;
    
    bool hands_swapped = canonical_form.hands[0].original_index != 0;

    {
        lock_guard<mutex> lock(equity_map_mutex_);
        auto it = state_indep_to_first_equity_.find(equity_key);
        if (it != state_indep_to_first_equity_.end()) {
            float value = it->second;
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

vector<double> TwoPlayerEquityMap::calculateEquity(
    span<const Hand> hands,
    span<const uint8_t> community_cards
) const {
    if (hands.size() != 2) {
        throw invalid_argument("TwoPlayerEquityMap::calculateEquity: hands size must be 2");
    }
    
    double eq_0 = calculateEquityFirstPlayer(
        hands[0], hands.subspan(1, 1), community_cards
    );

    return {eq_0, 1.0 - eq_0};
}


}  // namespace mixed_cards
