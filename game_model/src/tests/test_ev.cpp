#include "game_model/hand_data/HandData.h"
#include "game_model/hand_data/Card.h"
#include "ompeval/EquityCalculator.h"
#include "ompeval/CardRange.h"
#include <iostream>
#include <vector>

using namespace std;

int main(int argc, char** argv) {

    vector<Hand> cards = {
        {Card("8c"), Card("7c")},
        {Card("6d"), Card("5d")},
        {Card("4s"), Card("3s")},
        {Card("2h"), Card("2d")}
    };

    vector<int> stacks(cards.size(), 100);
    HandData hand_data(stacks, 25, 25);

    hand_data.postBlinds();
    hand_data.dealPlayerHands(cards);

    for (int i = 0; i < (int) cards.size() - 2; i++) {
        hand_data.collectBet(25);
    }
    hand_data.collectBet(0);
    hand_data.collectBet(0);

    hand_data.advanceToFlop(
        Card("As"), Card("Ah"), Card("Kd")
    );

    vector<double> ev = hand_data.getEV();

    for (size_t i = 0; i < ev.size(); i++) {
        Hand hand = hand_data.getPlayerHand(i);
        cout << "(" << Card(hand[0]) << ", " << Card(hand[1]) << ") ";
        cout << "Player " << i << " EV: " << ev[i] << endl;
    }

    array<int, 3> flop = hand_data.getFlop();
    string flop_str = (string) Card(flop[0]) + (string) Card(flop[1]) + (string) Card(flop[2]);
    cout << "Board: " << flop_str << endl;

    cout << "Manual test" << endl;

    ompeval::EquityCalculator calculator;
    vector<ompeval::CardRange> ranges;
    for (size_t i = 0; i < ev.size(); i++) {
        Hand hand = hand_data.getPlayerHand(i);
        ranges.push_back(ompeval::CardRange({toUInt8Hand(hand)}));
    }

    bool success = calculator.start(
        ranges,
        ompeval::CardRange::getCardMask(flop_str), 
        0, true
    );
    calculator.wait();
    ompeval::EquityCalculator::Results results = \
        calculator.getResults();

    for (size_t i = 0; i < ev.size(); i++) {
        Hand hand = hand_data.getPlayerHand(i);
        cout << "(" << Card(hand[0]) << ", " << Card(hand[1]) << ") ";
        cout << "Player " << i << " EV: " <<  results.equity[i];
        cout << "(Wins: " << results.wins[i] << ", Ties: " << results.ties[i] << ")" << endl;
    }

              

    return 0;
}