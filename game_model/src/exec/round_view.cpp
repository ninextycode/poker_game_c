#include "round_view/round.h"
#include <cassert>

int main(int argc, char** argv) {
    Round round({10, 10}, 1, 2);
    RoundView& view = round.view();

    assert(view.getNumberOfPlayers() == 2);
    assert(view.getCurrentStage() == PREFLOP);
    assert(view.needSmallBlind());
    assert(view.needBigBlind());
    assert(view.getValueToCall() == 2);
    assert(view.getCurrentPlayerIdx() == 1);

    BetResult sb = view.postSmallBlind();
    assert(sb.bet_type == SMALL_BLIND);
    assert(view.getPlayerStackChips(1) == 9);

    BetResult bb = view.postBigBlind();
    assert(bb.bet_type == BIG_BLIND);
    assert(view.getPlayerStackChips(0) == 8);

    int current_player = view.getCurrentPlayerIdx();
    BetResult fold = view.collectBet(-1);
    assert(fold.bet_type == FOLD);
    assert(view.hasPlayerFolded(current_player));
    assert(view.roundFinished());

    view.distributeWinnings();
    assert(view.getPlayerStackChips(0) == 11);
    assert(view.getPlayerStackChips(1) == 9);

    return 0;
}
