#include "round_view/round_infoset.h"
#include "round_view/canonical_form_cards.h"
#include "hand_data/stage.h"
#include "round_view/round_view.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <nlohmann/json.hpp>
#include <stdexcept>

void hash_combine(size_t& seed, size_t value) {
    seed ^= value + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2);
}

void hash_combine_int(size_t& seed, int value) {
    hash_combine(seed, std::hash<int>{}(value));
}

void hash_combine_uint8(size_t& seed, uint8_t value) {
    hash_combine(seed, std::hash<uint8_t>{}(value));
}

void hash_combine_span_uint8(size_t& seed, span<const uint8_t> values) {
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
    hash_combine_span_uint8(hash, round_info_set.getCanonicalFormCards());

    const RoundActions& action_history = round_info_set.getActionHistory();
    for (const auto& street_actions : action_history) {
        hash_combine_vector_int(hash, street_actions);
    }

    return hash;
}

string IRoundInfoSet::toJsonString() const {
    return toJson().dump();
}

json IRoundInfoSet::toJson() const {
    nlohmann::json j;
    json cards = json::array();
    for (uint8_t card : getCanonicalFormCards().span()) {
        cards.push_back(card);
    }
    j["cards"] = std::move(cards);

    nlohmann::json actions = nlohmann::json::array();
    for (const auto& street_actions : getActionHistory()) {
        actions.push_back(street_actions);
    }
    j["action_history"] = actions;

    return j;
}

vector<byte> IRoundInfoSet::toBytes() const {
    span<const uint8_t> all_cards = getCanonicalFormCards().span();
    const RoundActions& action_history = getActionHistory();

    if (all_cards.size() > 255) {
        throw std::length_error("IRoundInfoSet::toBytes: canonical card count exceeds 255");
    }

    vector<byte> bytes;
    bytes.push_back(byte(all_cards.size()));
    for (uint8_t card : all_cards) {
        bytes.push_back(byte(card));
    }

    for (int street = PREFLOP; street <= RIVER; street++) {
        const auto& street_actions = action_history[street];
        uint8_t n_actions = street_actions.size();
        bytes.push_back(byte(n_actions));
        for (int action : street_actions) {
            array<byte, 4> action_bytes = intToBytes(action);
            bytes.insert(bytes.end(), action_bytes.begin(), action_bytes.end());
        }
    }
    return bytes;
}

RoundInfoSet::RoundInfoSet(
    const Hand& hand,
    const vector<uint8_t>& community_cards,
    const RoundActions& action_history
) :
    action_history_(action_history)
{
    Hand sorted_hand = hand;
    sort(sorted_hand.begin(), sorted_hand.end());

    vector<uint8_t> comm = community_cards;
    if (comm.size() >= 3) {
        sort(comm.begin(), comm.begin() + 3);
    }

    array<uint8_t, 7> all_cards{};
    const size_t n_cards = 2 + comm.size();
    all_cards[0] = sorted_hand[0];
    all_cards[1] = sorted_hand[1];
    copy(comm.begin(), comm.end(), all_cards.begin() + 2);
    canonical_form_cards_ = CanonicalFormCards::cardsToCanonicalForm(
        span<const uint8_t>(all_cards.data(), n_cards)
    );
}

RoundInfoSet::RoundInfoSet(
    vector<uint8_t> canonical_form_cards,
    RoundActions action_history
) :
    canonical_form_cards_(span<const uint8_t>(canonical_form_cards)),
    action_history_(std::move(action_history)) {
}

const HandAndCommunityCards& RoundInfoSet::getCanonicalFormCardsRef() const {
    return canonical_form_cards_;
}

HandAndCommunityCards RoundInfoSet::getCanonicalFormCards() const {
    return getCanonicalFormCardsRef();
}

const RoundActions& RoundInfoSet::getActionHistory() const {
    return action_history_;
}

RoundInfoSetView::RoundInfoSetView(const RoundView& round_view)
    : round_view_(&round_view) {
}

HandAndCommunityCards RoundInfoSetView::getCanonicalFormCards() const {
    const Hand& hand = round_view_->getCurrentPlayerHand();
    const vector<uint8_t>& community_cards = round_view_->getCommunityCards();
    array<uint8_t, 7> all_cards{};
    const size_t n_cards = 2 + community_cards.size();
    all_cards[0] = hand[0];
    all_cards[1] = hand[1];
    copy(community_cards.begin(), community_cards.end(), all_cards.begin() + 2);
    return CanonicalFormCards::cardsToCanonicalForm(
        span<const uint8_t>(all_cards.data(), n_cards)
    );
}

const RoundActions& RoundInfoSetView::getActionHistory() const {
    return round_view_->getVoluntaryActionHistory();
}

RoundInfoSet RoundInfoSet::fromBytes(const vector<byte>& bytes) {
    size_t byte_idx = 0;
    if (bytes.empty()) {
        throw invalid_argument("RoundInfoSet::fromBytes: empty buffer");
    }
    const size_t n_canonical = size_t(uint8_t(bytes[byte_idx++]));
    if (byte_idx + n_canonical > bytes.size()) {
        throw invalid_argument("RoundInfoSet::fromBytes: truncated canonical cards");
    }
    vector<uint8_t> canonical;
    canonical.reserve(n_canonical);
    for (size_t i = 0; i < n_canonical; i++) {
        canonical.push_back(uint8_t(bytes[byte_idx++]));
    }

    RoundActions action_history;
    for (int street = PREFLOP; street <= RIVER; street++) {
        if (byte_idx >= bytes.size()) {
            throw invalid_argument("RoundInfoSet::fromBytes: truncated action history");
        }
        uint8_t n_actions = uint8_t(bytes[byte_idx++]);
        OneStreetActions street_actions;
        for (int k = 0; k < n_actions; k++) {
            if (byte_idx + 4 > bytes.size()) {
                throw invalid_argument("RoundInfoSet::fromBytes: truncated action");
            }
            array<byte, 4> action_bytes{
                bytes[byte_idx++], bytes[byte_idx++], bytes[byte_idx++], bytes[byte_idx++]
            };
            street_actions.push_back(IRoundInfoSet::bytesToInt(action_bytes));
        }
        action_history[street] = street_actions;
    }

    if (byte_idx != bytes.size()) {
        throw invalid_argument("RoundInfoSet::fromBytes: trailing bytes");
    }

    return RoundInfoSet(std::move(canonical), std::move(action_history));
}
