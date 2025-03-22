#include "game_model/SimplePokerGame.h"
#include "game_model/interface/IPlayer.h"
#include "game_model/interface/IObserver.h"
#include "game_model/Card.h"
#include <iostream>
#include <string>
#include <memory>
#include <thread>
#include <chrono>
#include <mutex>
#include <condition_variable>

using namespace std;

class SimplePlayer : public IPlayer {
private:
    string name;
    bool verbose;
public:
    SimplePlayer(
        const string& name,
        bool verbose = false
    ) : name(name), verbose(verbose) {

    }

    const string& getName() override {
        return name;
    }
    void onHandDealt(const Hand& cards) override {
        if (verbose) {
            cout << name << " received cards: " 
                 << Card::cardIndexToString(cards[0]) << ", " 
                 << Card::cardIndexToString(cards[1]) << endl;
        }
    }

    void onBetTurn() override {
        if (verbose) {
            cout << name << "'s turn to bet" << endl;
        }
        // Always bet 10 chips
        player_bet_attempt(10);
    }

    void onIllegalBetOrder(const string& expected_player) override {
        if (verbose) {
            cout << "Illegal bet order, expected " << expected_player << endl;
        }
    }

    void onIllegalBetValue(int to_call, int min_raise, int player_stack) override {
        if (verbose) {
            cout << "Illegal bet value: to_call=" << to_call 
                  << ", min_raise=" << min_raise 
                  << ", stack=" << player_stack << endl;
        }
    }

    void onBetAccepted(
        const string& player_name,
        BetType bet_type,
        int amount,
        int new_stack
    ) override {
        if (verbose) {
            string bet_type_str;
            switch (bet_type) {
                case FOLD: bet_type_str = "FOLD"; break;
                case CHECK: bet_type_str = "CHECK"; break;
                case CALL: bet_type_str = "CALL"; break;
                case BET: bet_type_str = "BET"; break;
                case RAISE: bet_type_str = "RAISE"; break;
                case SMALL_BLIND: bet_type_str = "SMALL_BLIND"; break;
                case BIG_BLIND: bet_type_str = "BIG_BLIND"; break;
                case ALLIN_CALL: bet_type_str = "ALLIN_CALL"; break;
                case ALLIN_RAISE: bet_type_str = "ALLIN_RAISE"; break;
                default: bet_type_str = "UNKNOWN";
            }
            
            cout << "Bet accepted: " << player_name << " made " 
                      << bet_type_str << " of " << amount 
                      << ", new stack: " << new_stack << endl;
        }
    }
};

class SimpleObserver : public IObserver {
private:
    ostream& os;

public:
    string prefix;
    SimpleObserver(ostream& os = cout, const string& prefix = "[SimpleObserver]: ") : 
        os(os), prefix(prefix) {
    }

    void onGameStart(const vector<string>& player_names, const vector<int>& player_stacks) override {
        os << prefix << "Game started with players: ";
        for (size_t i = 0; i < player_names.size(); ++i) {
            os << player_names[i] << " (" << player_stacks[i] << " chips)";
            if (i < player_names.size() - 1) os << ", ";
        }
        os << endl;
    }

    void onGameEnd(const vector<string>& player_names, const vector<int>& player_stacks) override {
        os << prefix << "Game ended with final stacks: ";
        for (size_t i = 0; i < player_names.size(); ++i) {
            os << player_names[i] << " (" << player_stacks[i] << " chips)";
            if (i < player_names.size() - 1) os << ", ";
        }
        os << endl;
    }

    void onHandStart(const vector<string>& player_names, const vector<int>& player_stacks) override {
        os << prefix << "Hand started with players: ";
        for (size_t i = 0; i < player_names.size(); ++i) {
            os << player_names[i] << " (" << player_stacks[i] << " chips)";
            if (i < player_names.size() - 1) os << ", ";
        }
        os << endl;
    }

    void onHandEnd(const vector<string>& names, const vector<int>& stacks, const vector<SPot>& winning_pots) override {
        os << prefix << "Hand ended with stacks: ";
        for (size_t i = 0; i < names.size(); ++i) {
            os << names[i] << " (" << stacks[i] << " chips)";
            if (i < names.size() - 1) os << ", ";
        }
        os << prefix << endl;
        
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

    void onPreflopStart() override {
        os << prefix << "Preflop round started" << endl;
    }

    void onPreflopEnd() override {
        os << prefix << "Preflop round ended" << endl;
    }

    void onFlopStart(int card1, int card2, int card3) override {
        os << prefix << "Flop: " << Card::cardIndexToString(card1) << ", " 
           << Card::cardIndexToString(card2) << ", " 
           << Card::cardIndexToString(card3) << endl;
    }

    void onFlopEnd() override {
        os << prefix << "Flop round ended" << endl;
    }

    void onTurnStart(int card) override {
        os << prefix << "Turn: " << Card::cardIndexToString(card) << endl;
    }

    void onTurnEnd() override {
        os << prefix << "Turn round ended" << endl;
    }

    void onRiverStart(int card) override {
        os << prefix << "River: " << Card::cardIndexToString(card) << endl;
    }

    void onRiverEnd() override {
        os << prefix << "River round ended" << endl;
    }

    void onShowdown() override {
        os << prefix << "Showdown!" << endl;
    }

    void onPlayerHandDealt(const string& player_name, const Hand& cards) override {
        os << prefix << "Player " << player_name << " was dealt: " 
           << Card::cardIndexToString(cards[0]) << " " 
           << Card::cardIndexToString(cards[1]) << endl;
    }

    void onPlayerBetTurn(const string& player_name) override {
        os << prefix << "It's " << player_name << "'s turn to bet" << endl;
    }

    void onPlayerBetAccepted(const string& player_name, BetType bet_type, int amount, int new_stack) override {
        string bet_type_str;
        switch (bet_type) {
            case FOLD: bet_type_str = "FOLD"; break;
            case CHECK: bet_type_str = "CHECK"; break;
            case CALL: bet_type_str = "CALL"; break;
            case BET: bet_type_str = "BET"; break;
            case RAISE: bet_type_str = "RAISE"; break;
            case SMALL_BLIND: bet_type_str = "SMALL_BLIND"; break;
            case BIG_BLIND: bet_type_str = "BIG_BLIND"; break;
            case ALLIN_CALL: bet_type_str = "ALLIN_CALL"; break;
            case ALLIN_RAISE: bet_type_str = "ALLIN_RAISE"; break;
            case WRONG_STATE: bet_type_str = "WRONG_STATE"; break;
            case WRONG_VALUE: bet_type_str = "WRONG_VALUE"; break;
            default: bet_type_str = "UNKNOWN";
        }
        
        os << prefix << player_name << " made " << bet_type_str << " of " << amount 
           << ", new stack: " << new_stack << endl;
    }
};

int main() {
    // Create players with initial stacks of 1000 chips each
    auto player1 = make_shared<SimplePlayer>("Player1");
    auto player2 = make_shared<SimplePlayer>("Player2");
    auto player3 = make_shared<SimplePlayer>("Player3");
    vector<shared_ptr<IPlayer>> players = {player1, player2, player3};
    
    // Create an observer
    auto observer = make_shared<SimpleObserver>();
    vector<shared_ptr<IObserver>> observers = {observer};
    
    // Create initial stacks
    vector<int> stacks = {1000, 1000, 1000};
    
    // Create seeded dealer
    shared_ptr<SimpleDealer> dealer = make_shared<SimpleDealer>(0);

    // Create the game with small blind 5, big blind 10
    SimplePokerGame game(stacks, players, 5, 10, observers, dealer);
    
    // Get signals for controlling the game
    auto launch_signal = game.getLaunchGameSignal();
    auto stop_signal = game.getStopGameSignal();
    auto advance_signal = game.getAdvanceToNextHandSignal();
    
    // Launch the game
    cout << "Starting the game..." << endl;
    (*launch_signal)();
    
    // Play a few hands
    this_thread::sleep_for(chrono::seconds(2));
    cout << "\nAdvancing to next hand..." << endl;
    (*advance_signal)();
    
    this_thread::sleep_for(chrono::seconds(2));
    cout << "\nAdvancing to next hand..." << endl;
    (*advance_signal)();
    
    // Stop the game
    this_thread::sleep_for(chrono::seconds(2));
    cout << "\nStopping the game..." << endl;
    (*stop_signal)();
    
    return 0;
}



/*

#include <iostream>
#include "ompeval/Constants.h"  // For HAND_CATEGORY_SHIFT and hand category constants

void printHandType(uint16_t handRank) {
    // Extract the hand category
    unsigned category = handRank >> HAND_CATEGORY_SHIFT;
    
    // Convert category number to string representation
    std::string categoryName;
    switch(category) {
        case 1: categoryName = "High Card"; break;
        case 2: categoryName = "Pair"; break;
        case 3: categoryName = "Two Pair"; break;
        case 4: categoryName = "Three of a Kind"; break;
        case 5: categoryName = "Straight"; break;
        case 6: categoryName = "Flush"; break;
        case 7: categoryName = "Full House"; break;
        case 8: categoryName = "Four of a Kind"; break;
        case 9: categoryName = "Straight Flush"; break;
        default: categoryName = "Unknown"; break;
    }
    
    std::cout << "Hand category: " << categoryName << " (" << category << ")" << std::endl;
    std::cout << "Rank within category: " << (handRank & ((1 << HAND_CATEGORY_SHIFT) - 1)) << std::endl;
}

// Usage example:
// printHandType(rank0);

*/