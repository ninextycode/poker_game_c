#pragma once
#include <array>
#include <vector>


using namespace std;

class KuhnRoundData {
public:
    KuhnRoundData();
    ~KuhnRoundData() = default;

    KuhnRoundData(const KuhnRoundData& other) = default;

    int getCurrentPlayer() const;
    int getCurrentBetToMatch() const;
    void postBlinds();
    // Player makes a bet (1 = bet, 0 = check/call, -1 = fold)
    void makeBet(int action);
    void dealPlayerCard(int player_idx, int card);

    bool roundFinished() const;
    const array<int, 2>& getFinalStacks() const;

    const vector<int>& getBettingHistory() const;

    bool allCardsDealt() const;
    bool isCardDealt(int player_idx) const;
    int getPlayerCard(int player_idx) const;
    int getCurrentPlayerCard() const;
private:
    void showdownAllocateWinnings();

    int pot_;
    int curent_player_;

    array<int, 2> player_stacks_;
    array<int, 2> player_cards_;
    int common_card_;

    int bet_to_match_;

    // Track betting history: 0 = check/call, 1 = bet, -1 = fold
    vector<int> betting_history_;

    // Track if showdown took place
    bool showdown_;

    // Track if round is finished
    bool finished_;
};
