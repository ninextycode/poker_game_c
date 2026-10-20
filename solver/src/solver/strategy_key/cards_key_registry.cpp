#include "solver/straregy_key/cards_key_registry.h"
#include "solver/misc_utils/collapase_flops_board_it.h"
#include "solver/serialization/binary_utils.h"

#include <array>
#include <fstream>
#include <istream>
#include <ostream>
#include <stdexcept>

using namespace std;


// ============================================================================
// CardsKeyRegistrySingle
// ============================================================================

CardsKeyRegistrySingle CardsKeyRegistrySingle::buildRegistry(
    const HandRange& hand_range,
    Stage stage,
    span<const uint8_t> fixed_community_cards,
    shared_ptr<const ICardsClusterKeyMap> cluster_key_map
) {
    CardsKeyRegistrySingle registry;

    for (Hand hand : hand_range.getAliveHands(fixed_community_cards)) {
        CollapseFlopsBoardIt board_it(
            fixed_community_cards, stage, hand.span()
        );
        while (board_it.hasNext()) {
            const CommunityCards& board = board_it.next();
            CardsClusterKey key = cluster_key_map->getClusterCardsKey(
                hand, board.span()
            );
            registry.getOrAddCardsKeyId(key);
        }
    }

    return registry;
}

uint32_t CardsKeyRegistrySingle::getOrAddCardsKeyId(const CardsClusterKey& key) {
    auto it = cards_key_ids_.find(key);
    if (it != cards_key_ids_.end()) {
        return it->second;
    }

    uint32_t id = uint32_t(cards_keys_.size());
    cards_keys_.push_back(key);
    cards_key_ids_.emplace(key, id);
    return id;
}

uint32_t CardsKeyRegistrySingle::getCardsKeyId(const CardsClusterKey& key) const {
    auto it = cards_key_ids_.find(key);
    if (it == cards_key_ids_.end()) {
        throw invalid_argument("CardsKeyRegistrySingle::getCardsKeyId: unknown cards key");
    }
    return it->second;
}

const CardsClusterKey& CardsKeyRegistrySingle::getCardsClusterKey(uint32_t id) const {
    if (id >= cards_keys_.size()) {
        throw out_of_range("CardsKeyRegistrySingle::getCardsClusterKey: invalid cards id");
    }
    return cards_keys_[id];
}

size_t CardsKeyRegistrySingle::size() const {
    return cards_keys_.size();
}

namespace {

// CardsClusterKey serializes as one packed __uint128_t
constexpr size_t kCardsKeyBytes = 16;

constexpr array<char, 8> kCardsKeyRegistryMagic = {'C', 'A', 'R', 'D', 'K', 'R', 'G', '1'};

}  // namespace

void CardsKeyRegistrySingle::serializeInto(ostream& out) const {
    BinaryUtils::write<uint64_t>(out, uint64_t(cards_keys_.size()));
    for (const CardsClusterKey& key : cards_keys_) {
        vector<byte> key_payload = key.serialize();
        if (key_payload.size() != kCardsKeyBytes) {
            throw invalid_argument(
                "CardsKeyRegistrySingle::serializeInto: unexpected cards key payload size"
            );
        }
        out.write(reinterpret_cast<const char*>(key_payload.data()), streamsize(kCardsKeyBytes));
    }
}

CardsKeyRegistrySingle CardsKeyRegistrySingle::deserializeFrom(istream& in) {
    uint64_t n_keys = BinaryUtils::read<uint64_t>(in);

    CardsKeyRegistrySingle registry;
    registry.cards_keys_.reserve(n_keys);
    registry.cards_key_ids_.reserve(n_keys);

    vector<byte> key_payload(kCardsKeyBytes);
    for (uint64_t expected_id = 0; expected_id < n_keys; ++expected_id) {
        if (!in.read(reinterpret_cast<char*>(key_payload.data()), streamsize(kCardsKeyBytes))) {
            throw runtime_error("CardsKeyRegistrySingle::deserializeFrom: truncated payload");
        }

        // ids are assigned in write order, so a duplicate key in the payload
        // would return an earlier id and break the id sequence
        uint32_t id = registry.getOrAddCardsKeyId(CardsClusterKey::deserialize(key_payload));
        if (id != expected_id) {
            throw invalid_argument("CardsKeyRegistrySingle::deserializeFrom: duplicate cards key");
        }
    }
    return registry;
}

// ============================================================================
// CardsKeyRegistry
// ============================================================================

CardsKeyRegistry::CardsKeyRegistry(
    vector<optional<CardsKeyRegistryStages>>&& registries,
    shared_ptr<const ICardsClusterKeyMap> cluster_key_map
) :
    registries_(std::move(registries)),
    cluster_key_map_(std::move(cluster_key_map))
{}

CardsKeyRegistry
CardsKeyRegistry::buildRegistry(
    const vector<optional<HandRange>>& hand_ranges,
    shared_ptr<const ICardsClusterKeyMap> cluster_key_map,
    span<const uint8_t> fixed_community_cards
) {
    // stages before the fixed board cannot be played, their registries stay empty
    Stage first_stage = stageFromNCommunityCards(int(fixed_community_cards.size()));
    vector<optional<CardsKeyRegistryStages>> registries;
    registries.reserve(hand_ranges.size());
    for (size_t player = 0; player < hand_ranges.size(); player++) {
        optional<CardsKeyRegistryStages> stage_registries = nullopt;
        auto& hand_range = hand_ranges[player];
        if (hand_range.has_value()) {
            stage_registries = CardsKeyRegistryStages();
            for (Stage s = first_stage; s <= Stage::RIVER; s = Stage(s + 1)) {
                stage_registries->at(s) = CardsKeyRegistrySingle::buildRegistry(
                    *hand_range, s,
                    fixed_community_cards,
                    cluster_key_map
                );
            }
        }
        registries.push_back(std::move(stage_registries));
    }
    return CardsKeyRegistry(
        std::move(registries),
        std::move(cluster_key_map)
    );
}

uint32_t CardsKeyRegistry::getCardsKeyId(
    Stage stage,
    int player,
    const CardsClusterKey& key
) const {
    return registries_.at(player)->at(stage).getCardsKeyId(key);
}

CardsKeyIdsByStages CardsKeyRegistry::getCardsKeyIds(
    const Hand& hand,
    span<const uint8_t> community_cards,
    int player,
    Stage first_stage,
    Stage last_stage
) const {
    const CardsKeyRegistryStages& stage_registries = registries_.at(player).value();

    // preflop to river keys are computed in one call
    ICardsClusterKeyMap::KeysByStages keys = cluster_key_map_->getClusterCardsKeys(
        hand, community_cards, first_stage, last_stage
    );

    CardsKeyIdsByStages ids;
    ids.fill(INVALID_ID);
    for (Stage s = first_stage; s <= last_stage; s = Stage(s + 1)) {
        const optional<CardsClusterKey>& key = keys.at(s);
        ids[s] = stage_registries[s].getCardsKeyId(key.value());
    }
    return ids;
}

const CardsClusterKey& CardsKeyRegistry::getCardsClusterKey(
    Stage stage,
    int player,
    uint32_t id
) const {
    return registries_.at(player)->at(stage).getCardsClusterKey(id);
}

size_t CardsKeyRegistry::size(Stage stage, int player) const {
    return registries_.at(player)->at(stage).size();
}

void CardsKeyRegistry::serialize(const filesystem::path& path) const {
    ofstream out(path, ios::binary);
    if (!out) {
        throw runtime_error("CardsKeyRegistry::serialize: cannot open " + path.string());
    }

    BinaryUtils::writeMagic8(out, kCardsKeyRegistryMagic);
    BinaryUtils::write<uint64_t>(out, uint64_t(registries_.size()));

    for (const optional<CardsKeyRegistryStages>& stage_registries : registries_) {
        BinaryUtils::write<uint8_t>(out, uint8_t(stage_registries.has_value()));
        if (!stage_registries.has_value()) {
            continue;
        }
        // every stage is written, an unplayable stage simply has zero keys
        for (const CardsKeyRegistrySingle& registry : *stage_registries) {
            registry.serializeInto(out);
        }
    }

    if (!out) {
        throw runtime_error("CardsKeyRegistry::serialize: write failed " + path.string());
    }
}

CardsKeyRegistry CardsKeyRegistry::deserialize(
    const filesystem::path& path,
    shared_ptr<const ICardsClusterKeyMap> cluster_key_map
) {
    ifstream in(path, ios::binary);
    if (!in) {
        throw runtime_error("CardsKeyRegistry::deserialize: cannot open " + path.string());
    }

    BinaryUtils::readExpectMagic8(in, kCardsKeyRegistryMagic, "CardsKeyRegistry::deserialize: bad magic");
    uint64_t n_players = BinaryUtils::read<uint64_t>(in);

    vector<optional<CardsKeyRegistryStages>> registries;
    registries.reserve(n_players);
    for (uint64_t player = 0; player < n_players; ++player) {
        bool has_registry = BinaryUtils::read<uint8_t>(in) != 0;
        optional<CardsKeyRegistryStages> stage_registries = nullopt;
        if (has_registry) {
            stage_registries = CardsKeyRegistryStages();
            for (CardsKeyRegistrySingle& registry : *stage_registries) {
                registry = CardsKeyRegistrySingle::deserializeFrom(in);
            }
        }
        registries.push_back(std::move(stage_registries));
    }

    BinaryUtils::ensureNoTrailingData(in, "CardsKeyRegistry::deserialize: trailing bytes after payload");
    return CardsKeyRegistry(std::move(registries), std::move(cluster_key_map));
}
