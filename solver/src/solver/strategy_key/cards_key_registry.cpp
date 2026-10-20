#include "solver/straregy_key/cards_key_registry.h"
#include "solver/misc_utils/collapase_flops_board_it.h"

#include <stdexcept>

using namespace std;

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
