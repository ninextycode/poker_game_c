#include "solver/round_cards/cards_data_interface.h"
#include "solver/round_cards/default_equity_lookup.h"

using namespace std;

unique_ptr<IPlayerEquityLookup> IEquityMap::makePlayerEquityLookup(
    span<const Hand> hands_by_seat,
    span<const uint8_t> community_cards_for_stage
) const {
    return make_unique<DefaultEquityLookup>(
        hands_by_seat, community_cards_for_stage, *this
    );
}

void ICardsClusterKeyMap::KeysByStages::reset() {
    preflop_key.reset();
    flop_key.reset();
    turn_key.reset();
    river_key.reset();
}

optional<CardsClusterKey>& ICardsClusterKeyMap::KeysByStages::at(Stage stage) {
    switch (stage) {
        case PREFLOP: return preflop_key;
        case FLOP: return flop_key;
        case TURN: return turn_key;
        case RIVER:
        case SHOWDOWN: return river_key;
        default:
            throw invalid_argument(
                "ICardsClusterKeyMap::KeysByStages::at: invalid stage"
            );
    }
}

const optional<CardsClusterKey>& ICardsClusterKeyMap::KeysByStages::at(Stage stage) const {
    switch (stage) {
        case PREFLOP: return preflop_key;
        case FLOP: return flop_key;
        case TURN: return turn_key;
        case RIVER:
        case SHOWDOWN: return river_key;
        default:
            throw invalid_argument(
                "ICardsClusterKeyMap::KeysByStages::at: invalid stage"
            );
    }
}

ICardsClusterKeyMap::KeysByStages ICardsClusterKeyMap::getClusterCardsKeys(
    const Hand& hand,
    span<const uint8_t> community_cards,
    Stage first_stage,
    Stage last_stage
) const {
    // This function implementation is based on the CardsClusterKey structure
    // It depends on the key storing clusters for all stages up to the last stage
    // Preserving the community cards board dynamics, not just the last state
    // It wont apply for an arbitrary abstract key

    size_t n_board = nCardsOnStage(last_stage);
    if (community_cards.size() < n_board) {
        throw invalid_argument(
            "ICardsClusterKeyMap::getClusterCardsKeys: board too short for last_stage"
        );
    }

    span<const uint8_t> board = community_cards.subspan(0, n_board);
    CardsClusterKey last_key = getClusterCardsKey(hand, board);

    size_t expected_clusters = size_t(last_stage) + 1;
    if (last_key.size() != expected_clusters) {
        throw logic_error(
            "ICardsClusterKeyMap::getClusterCardsKeys: "
            "key for last stage must contain clusters for all stages up to last_stage"
        );
    }

    KeysByStages keys;
    for (Stage stage = first_stage; stage < last_stage; stage = Stage(stage + 1)) {
        keys.at(stage) = last_key.getSubKey(stage);
    }
    keys.at(last_stage) = std::move(last_key);
    return keys;
}
