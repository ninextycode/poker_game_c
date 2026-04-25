#include "round_view/round.h"
#include "hand_data/card.h"
#include "ompeval/EquityCalculator.h"
#include "ompeval/CardRange.h"
#include <array>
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
    Round round(stacks, 25, 25);

    round.view().postBlinds();
    round.view().dealPlayerHands(cards);

    for (int i = 0; i < (int) cards.size() - 2; i++) {
        round.view().collectBet(25);
    }
    round.view().collectBet(0);
    round.view().collectBet(0);

    round.view().advanceToFlop(
        Card("As"), Card("Ah"), Card("Kd")
    );

    vector<double> ev = round.view().getExpectedStack();

    for (size_t i = 0; i < ev.size(); i++) {
        Hand hand = round.view().getPlayerHand(i);
        cout << "(" << Card(hand[0]) << ", " << Card(hand[1]) << ") ";
        cout << "Player " << i << " EV: " << ev[i] << endl;
    }

    array<int, 3> flop = round.view().getFlop();
    string flop_str = (string) Card(flop[0]) + (string) Card(flop[1]) + (string) Card(flop[2]);
    cout << "Board: " << flop_str << endl;

    cout << "Manual test" << endl;

    ompeval::EquityCalculator calculator;
    vector<ompeval::CardRange> ranges;
    for (size_t i = 0; i < ev.size(); i++) {
        Hand hand = round.view().getPlayerHand(i);
        const vector<array<uint8_t, 2>> combos{hand.toArray()};
        ranges.emplace_back(combos);
    }

    bool success = calculator.start(
        ranges,
        ompeval::CardRange::getCardMask(flop_str), 
        0, true
    );
    if (!success) { cout << "start failed"; return 1; }
    calculator.wait();
    ompeval::EquityCalculator::Results results = \
        calculator.getResults();

    for (size_t i = 0; i < ev.size(); i++) {
        Hand hand = round.view().getPlayerHand(i);
        cout << "(" << Card(hand[0]) << ", " << Card(hand[1]) << ") ";
        cout << "Player " << i << " EV: " <<  results.equity[i];
        cout << "(Wins: " << results.wins[i] << ", Ties: " << results.ties[i] << ")" << endl;
    }

              

    return 0;
}