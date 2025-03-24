#include "game_model/SimpleObserver.h"

SimpleObserver::SimpleObserver(ostream& os, const string& prefix) : 
    os(os), prefix(prefix) {
}

void SimpleObserver::onGameStart(const vector<string>& player_names, const vector<int>& player_stacks) {
    os << prefix << "Game started with players: ";
    for (size_t i = 0; i < player_names.size(); ++i) {
        os << player_names[i] << " (" << player_stacks[i] << " chips)";
        if (i < player_names.size() - 1) os << ", ";
    }
    os << endl;
}

void SimpleObserver::onGameEnd(const vector<string>& player_names, const vector<int>& player_stacks) {
    os << prefix << "Game ended with final stacks: ";
    for (size_t i = 0; i < player_names.size(); ++i) {
        os << player_names[i] << " (" << player_stacks[i] << " chips)";
        if (i < player_names.size() - 1) os << ", ";
    }
    os << endl;
}

void SimpleObserver::onHandStart(const vector<string>& player_names, const vector<int>& player_stacks) {
    os << prefix << "Hand started with players: ";
    for (size_t i = 0; i < player_names.size(); ++i) {
        os << player_names[i];
        if (i == player_names.size() - 1) {
            os << " (dealer)";
        }
        os << " (" << player_stacks[i] << " chips)";
        if (i < player_names.size() - 1) os << ", ";
    }
    os << endl;
}

void SimpleObserver::onHandEnd(const vector<string>& names, const vector<int>& stacks, const vector<SPot>& winning_pots) {
    os << prefix << "Hand ended with stacks: ";
    for (size_t i = 0; i < names.size(); ++i) {
        os << names[i] << " (" << stacks[i] << " chips)";
        if (i < names.size() - 1) os << ", ";
    }
    os << endl;
    
    os << prefix << "Winning pots:" << endl;
    for (const auto& pot : winning_pots) {
        os << prefix << "  Pot of " << pot.amount << " chips won by: ";
        for (size_t i = 0; i < pot.players.size(); ++i) {
            os << pot.players[i];
            if (i < pot.players.size() - 1) os << ", ";
        }
        os << endl;
    }
}

void SimpleObserver::onPreflopStart() {
    os << prefix << "Preflop round started" << endl;
}

void SimpleObserver::onPreflopEnd() {
    os << prefix << "Preflop round ended" << endl;
}

void SimpleObserver::onFlopStart(int card1, int card2, int card3) {
    os << prefix << "Flop: " << Card::cardIndexToString(card1) << ", " 
       << Card::cardIndexToString(card2) << ", " 
       << Card::cardIndexToString(card3) << endl;
}

void SimpleObserver::onFlopEnd() {
    os << prefix << "Flop round ended" << endl;
}

void SimpleObserver::onTurnStart(int card) {
    os << prefix << "Turn: " << Card::cardIndexToString(card) << endl;
}

void SimpleObserver::onTurnEnd() {
    os << prefix << "Turn round ended" << endl;
}

void SimpleObserver::onRiverStart(int card) {
    os << prefix << "River: " << Card::cardIndexToString(card) << endl;
}

void SimpleObserver::onRiverEnd() {
    os << prefix << "River round ended" << endl;
}

void SimpleObserver::onShowdown(
    const vector<int>& community_cards,
    const vector<string>& player_names,
    const vector<Hand>& player_hands
) {
    os << prefix << "Showdown!" << endl;
    os << prefix << "Community cards: ";
    for (size_t i = 0; i < community_cards.size(); ++i) {
        os << Card::cardIndexToString(community_cards[i]);
        if (i < community_cards.size() - 1) os << ", ";
    }

    vector<Combination> player_combinations = \
        Combination::calculateCombinations(community_cards, player_hands);

    os << endl << prefix << "Player hands: " << endl;
    for (size_t i = 0; i < player_names.size(); ++i) {
        os << prefix << "  " << player_names[i] << ": ";
        if (player_hands[i][0] != -1) {
            os << Card::cardIndexToString(player_hands[i][0]) << " " 
               << Card::cardIndexToString(player_hands[i][1]);
        }
        os << " | " << (string) player_combinations[i] << endl;
    }
}

void SimpleObserver::onPlayerHandDealt(const string& player_name, const Hand& cards) {
    os << prefix << "Player " << player_name << " was dealt: " 
       << Card::cardIndexToString(cards[0]) << " " 
       << Card::cardIndexToString(cards[1]) << endl;
}

void SimpleObserver::onPlayerBetTurn(const string& player_name, int total_bet, int to_call, int min_raise, int player_stack) {
    os << prefix << "It's " << player_name << "'s turn to bet" << endl;
}

void SimpleObserver::onPlayerBetAccepted(const string& player_name, BetType bet_type, int current_bet, int total_bet, int new_stack) {
    string bet_type_str;
    string action_info;
    
    switch (bet_type) {
        case FOLD: 
            bet_type_str = "FOLD"; 
            break;
        case CHECK: 
            bet_type_str = "CHECK"; 
            break;
        case SMALL_BLIND: 
            bet_type_str = "SMALL_BLIND";
            action_info = " " + to_string(current_bet);
            break;
        case BIG_BLIND: 
            bet_type_str = "BIG_BLIND";
            action_info = " " + to_string(current_bet);
            break;

        case BET: 
            bet_type_str = "BET";
            action_info = " " + to_string(total_bet);
            break;
        case ALLIN_BET: 
            bet_type_str = "ALL-IN BET";
            action_info = " " + to_string(total_bet);
            break;

        case CALL: 
            bet_type_str = "CALL";
            action_info = \
                " with " + to_string(current_bet) + " to " + to_string(total_bet); 
            break;
        case ALLIN_CALL: 
            bet_type_str = "ALL-IN CALL";
            action_info = \
                " with " + to_string(current_bet) + " to " + to_string(total_bet); 
            break;

        case RAISE: 
            bet_type_str = "RAISE";
            action_info = \
                " with " + to_string(current_bet) + " to " + to_string(total_bet);
            break;
        case ALLIN_RAISE: 
            bet_type_str = "ALL-IN RAISE";
            action_info = \
                " with " + to_string(current_bet) + " to " + to_string(total_bet);
            break;
        default: 
            bet_type_str = "UNKNOWN";
    }
    
    cout << prefix << "Bet accepted: " \
         << player_name << " " << bet_type_str << action_info;
    if (bet_type != FOLD) {
        cout << ", new stack: " << new_stack;
    }
    cout << endl;
}
