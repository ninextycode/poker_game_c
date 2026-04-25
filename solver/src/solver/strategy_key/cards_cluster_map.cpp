#include "solver/straregy_key/cards_cluster_map.h"
#include "solver/binary_utils/binary_utils.h"
#include "hand_data/stage.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

template <size_t N>
array<uint8_t, N> first_n_uint8(const vector<uint8_t>& v) {
    assert(v.size() >= N);
    array<uint8_t, N> out;
    memcpy(out.data(), v.data(), N);
    return out;
}

bool all_ascii_digits(std::string_view s) {
    for (char c : s) {
        if (!isdigit(static_cast<unsigned char>(c)))
            return false;
    }
    return !s.empty();
}

uint32_t parse_u32_strict(std::string_view s) {
    uint32_t v = 0;
    for (char c : s) {
        int d = c - '0';
        if (v > (UINT32_MAX - static_cast<uint32_t>(d)) / 10u)
            throw std::runtime_error("cluster count in filename overflows uint32_t");
        v = v * 10u + static_cast<uint32_t>(d);
    }
    return v;
}

/** Resolves exactly one `folder/{stage}_clusters_gtl_k{N}.bin`; N is the cluster count for the constructor. */
pair<filesystem::path, uint32_t> resolveStageClusterFile(const filesystem::path& folder, string_view stage) {
    const string k_prefix = string(stage) + "_clusters_gtl_k";

    optional<filesystem::path> k_path;
    optional<uint32_t> k_count;

    for (const auto& ent : filesystem::directory_iterator(folder)) {
        if (!ent.is_regular_file())
            continue;
        const string fname = ent.path().filename().string();
        if (!fname.starts_with(k_prefix) || !fname.ends_with(".bin"))
            continue;
        const size_t num_begin = k_prefix.size();
        const size_t num_len = fname.size() - num_begin - 4; // ".bin"
        const string_view num_sv(fname.data() + num_begin, num_len);
        if (!all_ascii_digits(num_sv))
            continue;
        const uint32_t n = parse_u32_strict(num_sv);
        if (k_path.has_value())
            throw runtime_error(
                "Multiple " + string(stage) + " cluster files matching *_clusters_gtl_k<N>.bin in " + folder.string()
            );
        k_path = ent.path();
        k_count = n;
    }

    if (!k_path.has_value() || !k_count.has_value())
        throw runtime_error(
            "No " + string(stage) + " cluster file (expected " + k_prefix + "<N>.bin) in " + folder.string()
        );
    return {*k_path, *k_count};
}

} // namespace

uint64_t CardsClusterMap::cardsToKey(const uint8_t* cards, int n_cards) noexcept {
    return BinaryUtils::uintFromBytes(cards, static_cast<size_t>(n_cards));
}

uint64_t CardsClusterMap::cardsToKey(const uint8_t* cards, Stage stage) noexcept {
    switch (stage) {
        case Stage::PREFLOP:
            return cardsToKey(cards, 2);
        case Stage::FLOP:
            return cardsToKey(cards, 5);
        case Stage::TURN:
            return cardsToKey(cards, 6);
        case Stage::RIVER:
        case Stage::SHOWDOWN:
            return cardsToKey(cards, 7);
        default:
            return 0;
    }
}

Stage CardsClusterMap::getStageFromNumberOfCards(int n_cards) {
    switch (n_cards) {
        case 2:
            return Stage::PREFLOP;
        case 5:
            return Stage::FLOP;
        case 6:
            return Stage::TURN;
        case 7:
            return Stage::RIVER;
        default:
            throw invalid_argument("Invalid number of cards");
    }
}

uint32_t CardsClusterMap::getCluster(const vector<uint8_t>& canonical_cards) const {
    Stage stage = getStageFromNumberOfCards(static_cast<int>(canonical_cards.size()));
    return getCluster(canonical_cards, stage);
}


#include <iostream>

CardsToIntMap CardsClusterMap::readStageCardsMap(const filesystem::path& file_name) {
    CardsToIntMap m;
    gtl::BinaryInputArchive ar(file_name.string().c_str());
    if (!m.phmap_load(ar)) {
        throw runtime_error("Failed to load cluster map (phmap): " + file_name.string());
    }
    return m;
}

CardsToIntMap CardsClusterMap::readStageCardsMapMP(const filesystem::path& file_name) {
    return readStageCardsMap(file_name);
}

CardsClusterMap CardsClusterMap::readCardsClusterMap(const filesystem::path& folder) {
    auto [flop_path, n_flop] = resolveStageClusterFile(folder, "flop");
    cout << "loading flop clusters from " << flop_path.filename() << endl;
    auto flop_cluster_map = readStageCardsMapMP(flop_path);
    cout << "loaded flop clusters" << endl;

    auto [turn_path, n_turn] = resolveStageClusterFile(folder, "turn");
    cout << "loading turn clusters from " << turn_path.filename() << endl;
    auto turn_cluster_map = readStageCardsMapMP(turn_path);
    cout << "loaded turn clusters" << endl;

    auto [river_path, n_river] = resolveStageClusterFile(folder, "river");
    cout << "loading river clusters from " << river_path.filename() << endl;
    auto river_cluster_map = readStageCardsMapMP(river_path);
    cout << "loaded river clusters" << endl;

    return CardsClusterMap(
        std::move(flop_cluster_map),
        std::move(turn_cluster_map),
        std::move(river_cluster_map),
        n_flop,
        n_turn,
        n_river
    );
}

CardsClusterMap::CardsClusterMap(
    CardsToIntMap flop_cluster_map,
    CardsToIntMap turn_cluster_map,
    CardsToIntMap river_cluster_map,
    optional<uint32_t> n_flop_clusters,
    optional<uint32_t> n_turn_clusters,
    optional<uint32_t> n_river_clusters
) :
    flop_cluster_map_(std::move(flop_cluster_map)),
    turn_cluster_map_(std::move(turn_cluster_map)),
    river_cluster_map_(std::move(river_cluster_map)),
    n_preflop_clusters_(13 * 13),  // 13 ranks, 2 cards, suited and off-suit
    n_flop_clusters_(0),
    n_turn_clusters_(0),
    n_river_clusters_(0)
{
    if (n_flop_clusters) {
        n_flop_clusters_ = *n_flop_clusters;
    } else {
        for (const auto& [key, cluster] : flop_cluster_map_) {
            n_flop_clusters_ = max(n_flop_clusters_, cluster);
        }
        n_flop_clusters_++;
    }

    if (n_turn_clusters) {
        n_turn_clusters_ = *n_turn_clusters;
    } else {
        for (const auto& [key, cluster] : turn_cluster_map_) {
            n_turn_clusters_ = max(n_turn_clusters_, cluster);
        }
        n_turn_clusters_++;
    }

    if (n_river_clusters) {
        n_river_clusters_ = *n_river_clusters;
    } else {
        for (const auto& [key, cluster] : river_cluster_map_) {
            n_river_clusters_ = max(n_river_clusters_, cluster);
        }
        n_river_clusters_++;
    }
}

uint32_t CardsClusterMap::getNClusters(Stage stage) const {
    switch (stage) {
        case Stage::PREFLOP:
            return n_preflop_clusters_;
        case Stage::FLOP:
            return n_flop_clusters_;
        case Stage::TURN:
            return n_turn_clusters_;
        case Stage::RIVER:
            return n_river_clusters_;
        default:
            throw invalid_argument("Invalid stage");
    }
}

uint32_t CardsClusterMap::getCluster(const vector<uint8_t>& sorted_canonical_cards, Stage stage) const {
    switch (stage) {
        case Stage::PREFLOP:
            return getPreflopCluster(sorted_canonical_cards);
        case Stage::FLOP:
            return getFlopCluster(sorted_canonical_cards);
        case Stage::TURN:
            return getTurnCluster(sorted_canonical_cards);
        case Stage::RIVER:
            return getRiverCluster(sorted_canonical_cards);
        default:
            throw invalid_argument("Invalid stage");
    }
}

uint32_t CardsClusterMap::getPreflopCluster(const Hand& hand) const {
    // assert(hand[0] < hand[1]);
    uint8_t min_hand = hand[0];
    uint8_t max_hand = hand[1];
    if (min_hand > max_hand) {
        std::swap(min_hand, max_hand);
    }
    uint8_t rank1 = min_hand / 4;
    uint8_t suit1 = min_hand % 4;
    uint8_t rank2 = max_hand / 4;
    uint8_t suit2 = max_hand % 4;
    bool same_suit = suit1 == suit2;

    if (same_suit) {
        return rank2 * 13 + rank1;
    }
    return rank1 * 13 + rank2;
}

uint32_t CardsClusterMap::getFlopCluster(const array<uint8_t, 5>& cards) const {
    return flop_cluster_map_.at(cardsToKey(cards.data(), 5));
}

uint32_t CardsClusterMap::getTurnCluster(const array<uint8_t, 6>& cards) const {
    return turn_cluster_map_.at(cardsToKey(cards.data(), 6));
}

uint32_t CardsClusterMap::getRiverCluster(const array<uint8_t, 7>& cards) const {
    return river_cluster_map_.at(cardsToKey(cards.data(), 7));
}

uint32_t CardsClusterMap::getPreflopCluster(const vector<uint8_t>& canonical_cards) const {
    return getPreflopCluster(Hand::fromArray(first_n_uint8<2>(canonical_cards)));
}

uint32_t CardsClusterMap::getFlopCluster(const vector<uint8_t>& sorted_canonical_cards) const {
    return getFlopCluster(first_n_uint8<5>(sorted_canonical_cards));
}

uint32_t CardsClusterMap::getTurnCluster(const vector<uint8_t>& sorted_canonical_cards) const {
    return getTurnCluster(first_n_uint8<6>(sorted_canonical_cards));
}

uint32_t CardsClusterMap::getRiverCluster(const vector<uint8_t>& sorted_canonical_cards) const {
    return getRiverCluster(first_n_uint8<7>(sorted_canonical_cards));
}

uint32_t CardsClusterMap::getClusterByKey(Stage stage, uint64_t key) const {
    switch (stage) {
        case Stage::PREFLOP:
            return getPreflopClusterByKey(key);
        case Stage::FLOP:
            return getFlopClusterByKey(key);
        case Stage::TURN:
            return getTurnClusterByKey(key);
        case Stage::RIVER:
            return getRiverClusterByKey(key);
        default:
            throw invalid_argument("Invalid stage");
    }
}

uint32_t CardsClusterMap::getPreflopClusterByKey(uint64_t key) const {
    uint8_t c0 = static_cast<uint8_t>(key & 0xFFu);
    uint8_t c1 = static_cast<uint8_t>((key >> 8) & 0xFFu);
    Hand hand{c0, c1};
    if (hand[0] > hand[1]) {
        std::swap(hand[0], hand[1]);
    }
    return getPreflopCluster(hand);
}

uint32_t CardsClusterMap::getFlopClusterByKey(uint64_t key) const {
    return flop_cluster_map_.at(key);
}

uint32_t CardsClusterMap::getTurnClusterByKey(uint64_t key) const {
    return turn_cluster_map_.at(key);
}

uint32_t CardsClusterMap::getRiverClusterByKey(uint64_t key) const {
    return river_cluster_map_.at(key);
}
