#include "game_model/SimplePokerGame.h"
#include "game_model/SimpleObserver.h"
#include "game_model/interface/IPlayer.h"
#include "game_model/interface/IObserver.h"
#include "game_model/hand_data/Card.h"
#include "game_model/Combination.h"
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
public:
    SimplePlayer(
        const string& name
    ) : name(name) {

    }

    const string& getName() override {
        return name;
    }
    
    void onHandDealt(const Hand& cards) override {
        // Empty implementation
    }
    
    void onBetTurn(int total_stage_bet, int to_call, int min_raise, int player_stack) override {
        // Generate a random number between 0-99
        int decision = rand() % 100;
        
        if (decision < 5) {
            // try to fold even if can call
            player_bet_attempt(-1);
        } else if (decision < 20) {
            // check-fold
            player_bet_attempt(to_call > 0 ? -1 : 0);
    
        } else if (decision < 60) {
            // Call
            int call_amount = min(to_call, player_stack);
            player_bet_attempt(call_amount);

        } else if (decision < 80) {
            // Raise by random valid amount
            if (player_stack > min_raise) {
                int min_raise_by_amount = min_raise;
                int max_raise_by_amount = player_stack;
                
                // Generate random raise between min_raise_amount and max_raise_amount
                int random_additional = \
                    rand() % (max_raise_by_amount - min_raise_by_amount + 1);
                int raise_amount = min_raise_by_amount + random_additional;
                player_bet_attempt(raise_amount);

            } else {
                // Can't raise, so allin instead
                player_bet_attempt(player_stack);
            }

        } else {
            // All-in
            player_bet_attempt(player_stack);
        }
    }

    void onIllegalBetValue(int attempted_bet, int total_stage_bet, int to_call, int min_raise, int player_stack) override {
        int to_call_amount = min(to_call, player_stack);

        cout << "Illegal bet value " << attempted_bet << ": to_call=" << to_call 
                << ", min_raise=" << min_raise 
                << ", stack=" << player_stack << endl;
        cout << "to_call_amount " << to_call_amount << endl;
        
        player_bet_attempt(to_call_amount); 
    }
    
    void onBetAccepted(
        const string& player_name,
        BetType bet_type,
        int current_bet, int total_stage_bet,
        int new_stack
    ) override {
        // Empty implementation
    }

    void onShowdown(
        const vector<int>& community_cards,
        const vector<string>& player_names,
        const vector<Hand>& player_hands
    ) override {
        // Empty implementation
    }
    
    void onGameStart(const vector<string>& player_names, const vector<int>& player_stacks) override {
        // Empty implementation
    }
    
    void onGameEnd(const vector<string>& player_names, const vector<int>& player_stacks) override {
        // Empty implementation
    }
    
    void onPreflopStart() override {
        // Empty implementation
    }
    
    void onPreflopEnd(const vector<SPot>& pots) override {
        // Empty implementation
    }
    
    void onFlopStart(int card1, int card2, int card3) override {
        // Empty implementation
    }
    
    void onFlopEnd(const vector<SPot>& pots) override {
        // Empty implementation
    }
    
    void onTurnStart(int card) override {
        // Empty implementation
    }
    
    void onTurnEnd(const vector<SPot>& pots) override {
        // Empty implementation
    }
    
    void onRiverStart(int card) override {
        // Empty implementation
    }
    
    void onRiverEnd(const vector<SPot>& pots) override {
        // Empty implementation
    }
    
    void onHandStart(const vector<string>& player_names, const vector<int>& player_stacks) override {
        // Empty implementation
    }
    
    void onHandEnd(const vector<string>& names, const vector<int>& stacks, const vector<SPot>& winning_pots) override {
        // Empty implementation
    }
};

int main() {
    // Set a seed for the random number generator for reproducible results
    // Generate two random seeds
    unsigned int seed_rand = static_cast<unsigned int>(time(nullptr));
    unsigned int seed_deck = static_cast<unsigned int>(time(nullptr) * 2 + 123);

    // seed_rand = 1742775151;
    // seed_deck = 3485550425;

    cout << "Using seed_rand " << seed_rand << endl;
    cout << "Using seed_deck " << seed_deck << endl;

    // Set the random seed for this run
    srand(seed_rand);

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
    shared_ptr<SimpleDealer> dealer = make_shared<SimpleDealer>(seed_deck);

    // Create the game with small blind 5, big blind 10
    SimplePokerGame game(stacks, players, 5, 10, observers, dealer);
    
    // Get signals for controlling the game
    auto launch_signal = game.getLaunchGameSignal();
    auto stop_signal = game.getStopGameSignal();
    auto next_hand_signal = game.getNextHandSignal();
    
    // Launch the game
    cout << "Starting the game..." << endl;
    (*launch_signal)();
    
    // Play a few hands
    for (int i = 0; i < 300; i++) {
        cout << "\nAdvancing to hand " << i + 1 << endl;
        (*next_hand_signal)();

        if (game.gameFinished()) {
            cout << "Game finished" << endl;
            break;
        }
        this_thread::sleep_for(chrono::milliseconds(100));
    }

    // Stop the game
    this_thread::sleep_for(chrono::seconds(1));
    cout << "\nStopping the game..." << endl;
    (*stop_signal)();
    
    return 0;
}

