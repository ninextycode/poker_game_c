#include "round_view/round_infoset.h"
#include "hand_data/stage.h"
#include "round_view/round_view.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <nlohmann/json.hpp>

void hash_combine(size_t& seed, size_t value) {
    seed ^= value + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2);
}

void hash_combine_int(size_t& seed, int value) {
    hash_combine(seed, std::hash<int>{}(value));
}

void hash_combine_uint8(size_t& seed, uint8_t value) {
    hash_combine(seed, std::hash<uint8_t>{}(value));
}

void hash_combine_vector_uint8(size_t& seed, const vector<uint8_t>& values) {
    hash_combine(seed, std::hash<size_t>{}(values.size()));
    for (uint8_t value : values) {
        hash_combine_uint8(seed, value);
    }
}

void hash_combine_vector_int(size_t& seed, const vector<int>& values) {
    hash_combine(seed, std::hash<size_t>{}(values.size()));
    for (int value : values) {
        hash_combine_int(seed, value);
    }
}


array<byte, 4> IRoundInfoSet::intToBytes(int value) {
    return {
        static_cast<byte>(value & 0xFF),
        static_cast<byte>((value >> 8) & 0xFF),
        static_cast<byte>((value >> 16) & 0xFF),
        static_cast<byte>((value >> 24) & 0xFF)
    };
}

int IRoundInfoSet::bytesToInt(const array<byte, 4>& bytes) {
    return (int(bytes[0])
         | (int(bytes[1]) << 8)
         | (int(bytes[2]) << 16) 
         | (int(bytes[3]) << 24));
}


size_t InfoSetIdRep::operator()(const IRoundInfoSet& round_info_set) const noexcept {
    size_t hash = 0;
    const vector<uint8_t>& cards = round_info_set.getCanonicalFormCards();
    hash_combine_vector_uint8(hash, cards);

    const AllPlayersRoundActions& action_history = round_info_set.getActionHistory();
    int n_players = action_history.size();
    hash_combine_int(hash, n_players);
    for (const OnePlayerRoundActions& player_round_actions : action_history) {
        // hash_combine_int(hash, player_round_actions.size());  // always 4
        for (const OnePlayerStreetActions& player_street_actions : player_round_actions) {
            hash_combine_vector_int(hash, player_street_actions);
        }
    }

    const vector<int>& starting_stacks = round_info_set.getStartingStacks();
    hash_combine_vector_int(hash, starting_stacks);

    const vector<int>& current_stacks = round_info_set.getCurrentStacks();
    hash_combine_vector_int(hash, current_stacks);
    return hash;
}


string IRoundInfoSet::toJsonString() const {
    return toJson().dump();
}

json IRoundInfoSet::toJson() const {
    nlohmann::json j;
    j["cards"] = getCanonicalFormCards();
    j["starting_stacks"] = getStartingStacks();
    j["current_stacks"] = getCurrentStacks();

    nlohmann::json actions = nlohmann::json::array();
    for (const OnePlayerRoundActions& player_round_actions : getActionHistory()) {
        nlohmann::json player_actions = nlohmann::json::array();
        for (const OnePlayerStreetActions& street_actions : player_round_actions) {
            player_actions.push_back(street_actions);
        }
        actions.push_back(player_actions);
    }
    j["action_history"] = actions;

    return j;
}

vector<uint8_t> IRoundInfoSet::getCanonicalFormCards() const {
    const Hand& hand = getHand();
    const vector<uint8_t>& community_cards = getCommunityCards();
    vector<uint8_t> all_cards{hand[0], hand[1]};
    all_cards.insert(
        all_cards.end(),
        community_cards.begin(), community_cards.end()
    );
    return CanonicalFormCards::cardsToCanonicalForm(all_cards);
}


vector<byte> IRoundInfoSet::toBytes() const {
    const vector<uint8_t>& all_cards = getCanonicalFormCards();
    const vector<int>& starting_stacks = getStartingStacks();
    const AllPlayersRoundActions& action_history = getActionHistory();

    vector<byte> bytes;
    // Cards fit in a single byte (0-51)
    for (uint8_t card : all_cards) {
        bytes.push_back(byte(card));
    }

    uint8_t n_players = action_history.size();
    bytes.push_back(byte(n_players));
    // Stacks need full int encoding
    for (int stack : starting_stacks) {
        array<byte, 4> stack_bytes = intToBytes(stack);
        bytes.insert(bytes.end(), stack_bytes.begin(), stack_bytes.end());
    }

    for (const OnePlayerRoundActions& player_round_actions : action_history) {
        for (int street = PREFLOP; street <= RIVER; street++) {
            const OnePlayerStreetActions& player_street_actions = player_round_actions[street];
            uint8_t n_actions_on_street = player_street_actions.size();
            bytes.push_back(byte(n_actions_on_street));
            for (int action : player_street_actions) {
                array<byte, 4> action_bytes = IRoundInfoSet::intToBytes(action);
                bytes.insert(bytes.end(), action_bytes.begin(), action_bytes.end());
            }
        }
    }
    return bytes;
}




RoundInfoSet::RoundInfoSet(
    const Hand& hand,
    const vector<uint8_t>& community_cards,
    const vector<int>& starting_stacks,
    const vector<int>& current_stacks,
    const AllPlayersRoundActions& action_history
) :
    hand_(hand),
    starting_stacks_(starting_stacks),
    current_stacks_(current_stacks),
    community_cards_(community_cards),
    canonical_form_cards_(),
    action_history_(action_history)
{
    // sort hand
    sort(hand_.begin(), hand_.end());

    // sort first 3 community cards - flop
    if (community_cards.size() >= 3) {
        sort(community_cards_.begin(), community_cards_.begin() + 3);
    }

    // compute canonical form cards
    vector<int> all_cards{hand[0], hand[1]};
    all_cards.insert(
        all_cards.end(),
        community_cards.begin(), community_cards.end()
    );
    canonical_form_cards_ = CanonicalFormCards::cardsToCanonicalForm(all_cards);
}


const Hand& RoundInfoSet::getHand() const {
    return hand_;
}

const vector<uint8_t>& RoundInfoSet::getCommunityCards() const {
    return community_cards_;
}

vector<uint8_t> RoundInfoSet::getCanonicalFormCards() const {
    return getCanonicalFormCardsRef();
}

const vector<uint8_t>& RoundInfoSet::getCanonicalFormCardsRef() const {
    return canonical_form_cards_;
}

const vector<int>& RoundInfoSet::getStartingStacks() const {
    return starting_stacks_;
}

const vector<int>& RoundInfoSet::getCurrentStacks() const {
    return current_stacks_;
}

const AllPlayersRoundActions& RoundInfoSet::getActionHistory() const {
    return action_history_;
}

RoundInfoSetView::RoundInfoSetView(const RoundView& round_view)
    : round_view_(&round_view) {
}

const Hand& RoundInfoSetView::getHand() const {
    return round_view_->getCurrentPlayerHand();
}

const vector<uint8_t>& RoundInfoSetView::getCommunityCards() const {
    return round_view_->getCommunityCards();
}

const vector<int>& RoundInfoSetView::getStartingStacks() const {
    return round_view_->getPlayerInitialStacks();
}

const vector<int>& RoundInfoSetView::getCurrentStacks() const {
    return round_view_->getPlayerStacks();
}

const AllPlayersRoundActions& RoundInfoSetView::getActionHistory() const {
    return round_view_->getActionHistory();
}


RoundInfoSet RoundInfoSet::fromBytes(const vector<byte>& bytes) {
    size_t byte_idx = 0;
    Hand hand({uint8_t(bytes[byte_idx++]), uint8_t(bytes[byte_idx++])});
    vector<uint8_t> community_cards;
    for (int i = 0; i < 5; i++) {
        community_cards.push_back(uint8_t(bytes[byte_idx++]));
    }

    uint8_t n_players = uint8_t(bytes[byte_idx++]);

    vector<int> starting_stacks;
    for (int i = 0; i < n_players; i++) {
        array<byte, 4> stack_bytes{
            bytes[byte_idx++], bytes[byte_idx++], bytes[byte_idx++], bytes[byte_idx++]
        };
        starting_stacks.push_back(IRoundInfoSet::bytesToInt(stack_bytes));
    }

    AllPlayersRoundActions action_history;
    for (uint8_t i = 0; i < n_players; i++) {
        OnePlayerRoundActions player_round_actions;
        for (int street = PREFLOP; street <= RIVER; street++) {
            OnePlayerStreetActions player_street_actions;

            uint8_t n_actions_on_street = uint8_t(bytes[byte_idx++]);
            for (int k = 0; k < n_actions_on_street; k++) {
                array<byte, 4> action_bytes{
                    bytes[byte_idx++], bytes[byte_idx++], bytes[byte_idx++], bytes[byte_idx++]
                };
                player_street_actions.push_back(IRoundInfoSet::bytesToInt(action_bytes));
            }
            player_round_actions[street] = player_street_actions;
        }
        action_history.push_back(player_round_actions);
    }

    vector<int> current_stacks(starting_stacks);
    for (int i = 0; i < n_players; i++) {
        bool player_finished = false;
        const OnePlayerRoundActions& player_round_actions = action_history[i];
        for (int street = PREFLOP; street <= RIVER; street++) {
            const OnePlayerStreetActions& player_street_actions = player_round_actions[street];
            for (int bet : player_street_actions) {
                if (bet < 0) { player_finished = true; break; }
                current_stacks[i] -= bet;
            }
            if (player_finished) { break; }
        }
    }

    return RoundInfoSet(hand, community_cards, starting_stacks, current_stacks, action_history);


}