#include "round_view/round_infoset.h"
#include "round_view/round_view.h"
#include <cstddef>
#include <functional>
#include <nlohmann/json.hpp>

void hash_combine(size_t& seed, size_t value) {
    seed ^= value + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2);
}

void hash_combine_int(size_t& seed, int value) {
    hash_combine(seed, std::hash<int>{}(value));
}

void hash_combine_vector(size_t& seed, const vector<int>& values) {
    hash_combine(seed, std::hash<size_t>{}(values.size()));
    for (int value : values) {
        hash_combine_int(seed, value);
    }
}

size_t RoundInfoSetHash::operator()(const IRoundInfoSet& round_info_set) const noexcept {
    size_t hash = 0;
    const vector<int>& cards = round_info_set.getCanonicalFormCards();
    hash_combine_vector(hash, cards);

    const AllPlayersRoundActions& action_history = round_info_set.getActionHistory();
    int n_players = action_history.size();
    hash_combine_int(hash, n_players);
    for (const OnePlayerRoundActions& player_round_actions : action_history) {
        // hash_combine_int(hash, player_round_actions.size());  // always 4
        for (const OnePlayerStreetActions& player_street_actions : player_round_actions) {
            hash_combine_vector(hash, player_street_actions);
        }
    }

    const vector<int>& starting_stacks = round_info_set.getStartingStacks();
    hash_combine_vector(hash, starting_stacks);

    const vector<int>& current_stacks = round_info_set.getCurrentStacks();
    hash_combine_vector(hash, current_stacks);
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



vector<int> IRoundInfoSet::getCanonicalFormCards() const {
    const Hand& hand = getHand();
    const vector<int>& community_cards = getCommunityCards();
    vector<int> all_cards{hand[0], hand[1]};
    all_cards.insert(
        all_cards.end(),
        community_cards.begin(), community_cards.end()
    );
    return cardsToCanonicalForm(all_cards);
}


vector<int> IRoundInfoSet::cardsToCanonicalForm(const vector<int>& cards) {
    int smallest_form_id = getCardFormId(cards);
    vector<int> smallest_form_cards = cards;
    
    for (int suit_relabel_idx = 1; suit_relabel_idx < 24; suit_relabel_idx++) {
        vector<int> canonical_cards = relabelSuits(cards, suit_relabels[suit_relabel_idx]);
        int canonical_form_id = getCardFormId(canonical_cards);
        if (canonical_form_id < smallest_form_id) {
            smallest_form_id = canonical_form_id;
            smallest_form_cards = std::move(canonical_cards);
        }
    }
    return smallest_form_cards;

}


vector<int> IRoundInfoSet::relabelSuits(const vector<int>& cards, const array<int, 4>& suit_relabel) {
    vector<int> relabeled_cards;
    for (int card : cards) {
        int rank = card / 4;
        int suit = card % 4;
        int new_suit = suit_relabel[suit];
        int new_card = rank * 4 + new_suit;
        relabeled_cards.push_back(new_card);
    }
    return relabeled_cards;
}


int IRoundInfoSet::getCardFormId(const vector<int>& cards) {
    int form_id = 0;
    for (int card : cards) {
        form_id *= 52;
        form_id += card;
    }
    return form_id;

}



RoundInfoSet::RoundInfoSet(
    const Hand& hand,
    const vector<int>& community_cards,
    const vector<int>& starting_stacks,
    const vector<int>& current_stacks,
    const AllPlayersRoundActions& action_history
) :
    hand_(hand),
    community_cards_(community_cards),
    starting_stacks_(starting_stacks),
    current_stacks_(current_stacks),
    action_history_(action_history)
{
    // sort hand
    sort(hand_.begin(), hand_.end());

    // sort first 3 community cards - flop
    if (community_cards.size() >= 3) {
        sort(community_cards_.begin(), community_cards_.begin() + 3);
    }
}

const Hand& RoundInfoSet::getHand() const {
    return hand_;
}

const vector<int>& RoundInfoSet::getCommunityCards() const {
    return community_cards_;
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

const vector<int>& RoundInfoSetView::getCommunityCards() const {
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
