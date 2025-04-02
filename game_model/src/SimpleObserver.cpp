#include "game_model/SimpleObserver.h"

SimpleObserver::SimpleObserver(ostream* os, const string& prefix) : 
    os(os), prefix(prefix) {
}

SimpleObserver::SimpleObserver(const string& prefix) : 
    SimpleObserver(&cout, prefix) {
}

void SimpleObserver::switchStream(ostream* os) {
    this->os = os;
}

ostream& SimpleObserver::get_os() {
    return *os;
}


void SimpleObserver::onGameStart(
    const vector<string>& player_names, const vector<int>& player_stacks,
    int small_blind, int big_blind
) {
    get_os() << prefix << "Game started with players: ";
    for (size_t i = 0; i < player_names.size(); ++i) {
        get_os() << player_names[i] << " (" << player_stacks[i] << " chips)";
        if (i < player_names.size() - 1) {
            get_os() << ", ";
        }
    }
    get_os() << endl;
    get_os() << prefix << "Small blind: " << small_blind << ", Big blind: " << big_blind << endl;
}

void SimpleObserver::onGameEnd(const vector<string>& player_names, const vector<int>& player_stacks) {
    get_os() << prefix << "Game ended with final stacks: ";
    for (size_t i = 0; i < player_names.size(); ++i) {
        get_os() << player_names[i] << " (" << player_stacks[i] << " chips)";
        if (i < player_names.size() - 1) get_os() << ", ";
    }
    get_os() << endl;
}

void SimpleObserver::onHandStart(const vector<string>& player_names, const vector<int>& player_stacks) {
    get_os() << prefix << "Hand started with players: ";
    for (size_t i = 0; i < player_names.size(); ++i) {
        get_os() << player_names[i];
        if (i == player_names.size() - 1) {
            get_os() << " (dealer)";
        }
        get_os() << " (" << player_stacks[i] << " chips)";
        if (i < player_names.size() - 1) get_os() << ", ";
    }
    get_os() << endl;
}

void SimpleObserver::onHandEnd(const vector<string>& names, const vector<int>& stacks, const vector<SPot>& winning_pots) {
    get_os() << prefix << "Hand ended with stacks: ";
    for (size_t i = 0; i < names.size(); ++i) {
        get_os() << names[i] << " (" << stacks[i] << " chips)";
        if (i < names.size() - 1) get_os() << ", ";
    }
    get_os() << endl;
    
    get_os() << prefix << "Winning pots:" << endl;
    for (const auto& pot : winning_pots) {
        get_os() << prefix << "  Pot of " << pot.amount << " chips won by: ";
        for (size_t i = 0; i < pot.players.size(); ++i) {
            get_os() << pot.players[i];
            if (i < pot.players.size() - 1) get_os() << ", ";
        }
        get_os() << endl;
    }

    // separate hands with a new line
    get_os() << endl;
}

void SimpleObserver::onPreflopStart() {
    get_os() << prefix << "Preflop round started" << endl;
}

void SimpleObserver::onPreflopEnd(const vector<SPot>& pots) {
    get_os() << prefix << "Preflop round ended" << endl;
    printHandPots(pots);
}

void SimpleObserver::onFlopStart(int card1, int card2, int card3) {
    get_os() << prefix << "Flop: " << Card::cardIndexToString(card1) << ", " 
       << Card::cardIndexToString(card2) << ", " 
       << Card::cardIndexToString(card3) << endl;
}

void SimpleObserver::onFlopEnd(const vector<SPot>& pots) {
    get_os() << prefix << "Flop round ended" << endl;
    printHandPots(pots);
}

void SimpleObserver::onTurnStart(int card) {
    get_os() << prefix << "Turn: " << Card::cardIndexToString(card) << endl;
}

void SimpleObserver::onTurnEnd(const vector<SPot>& pots) {
    get_os() << prefix << "Turn round ended" << endl;
    printHandPots(pots);
}

void SimpleObserver::onRiverStart(int card) {
    get_os() << prefix << "River: " << Card::cardIndexToString(card) << endl;
}

void SimpleObserver::onRiverEnd(const vector<SPot>& pots) {
    get_os() << prefix << "River round ended" << endl;
    printHandPots(pots);
}

void SimpleObserver::onShowdown(
    const vector<int>& community_cards,
    const vector<string>& player_names,
    const vector<Hand>& player_hands
) {
    get_os() << prefix << "Showdown!" << endl;
    get_os() << prefix << "Community cards: ";
    for (size_t i = 0; i < community_cards.size(); ++i) {
        get_os() << Card::cardIndexToString(community_cards[i]);
        if (i < community_cards.size() - 1) get_os() << ", ";
    }

    vector<Combination> player_combinations = \
        Combination::calculateCombinations(community_cards, player_hands);

    get_os() << endl << prefix << "Player hands: " << endl;
    for (size_t i = 0; i < player_names.size(); ++i) {
        get_os() << prefix << "  " << player_names[i] << ": ";
        if (player_hands[i][0] != -1) {
            get_os() << Card::cardIndexToString(player_hands[i][0]) << " " 
               << Card::cardIndexToString(player_hands[i][1]);
        }
        get_os() << " | " << (string) player_combinations[i] << endl;
    }
}

void SimpleObserver::onPlayerHandDealt(const string& player_name, const Hand& cards) {
    get_os() << prefix << "Player " << player_name << " was dealt: " 
             << Card::cardIndexToString(cards[0]) << " " 
             << Card::cardIndexToString(cards[1]) << endl;
}

void SimpleObserver::onPlayerBetTurn(const string& player_name, int total_stage_bet, int to_call, int min_raise, int player_stack) {
    get_os() << prefix << "It's " << player_name << "'s turn to bet" << endl;
}


void SimpleObserver::onPlayerBetAccepted(const string& player_name, BetType bet_type, int current_bet, int total_stage_bet, int new_stack) {
    string bet_type_str = betTypeToString(bet_type);
    string action_info;
    
    switch (bet_type) {
        case SMALL_BLIND:
        case BIG_BLIND:
            action_info = " " + to_string(current_bet);
            break;

        case BET:
        case ALLIN_BET:
            action_info = " " + to_string(total_stage_bet);
            break;

        case CALL:
        case ALLIN_CALL:
            action_info = " with " + to_string(current_bet) + " to " + to_string(total_stage_bet); 
            break;

        case RAISE:
        case ALLIN_RAISE:
            action_info = " with " + to_string(current_bet) + " to " + to_string(total_stage_bet);
            break;
            
        default:
            break;
    }
    
    get_os() << prefix << "Bet accepted: " 
       << player_name << " " << bet_type_str << action_info;
    if (bet_type != FOLD) {
        get_os() << ", new stack: " << new_stack;
    }
    get_os() << endl;
}

void SimpleObserver::printHandPots(const vector<SPot>& pots) {
    for (size_t pot_i = 0; pot_i < pots.size(); ++pot_i) {
        const SPot& pot = pots[pot_i];
        get_os() << prefix << "Pot #" << (pot_i+1) << " of " << pot.amount << " chips contested by: ";
        for (size_t i = 0; i < pot.players.size(); ++i) {
            get_os() << pot.players[i];
            if (i < pot.players.size() - 1) get_os() << ", ";
        }
        get_os() << endl;
    }
}