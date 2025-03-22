#include "game_model/SimplePokerGame.h"


SimplePokerGame::SimplePokerGame(
    vector<int> player_stacks, 
    vector<shared_ptr<IPlayer>> players,
    int small_blind, int big_blind,
    vector<shared_ptr<IObserver>> observers,
    shared_ptr<IDealer> dealer
):
    game_data(nullptr),
    players(players),
    observers(observers),
    game_events(),
    launch_game_signal(
        make_shared<LaunchGameSignal>()
    ),
    stop_game_signal(
        make_shared<StopGameSignal>()
    ),
    advance_to_next_hand_signal(
        make_shared<AdvanceToNextHandSignal>()
    ),
    waiting_for_decision_(false),
    decision_cv_(),
    decision_mutex_(),
    game_stopped(false)
{
    vector<string> player_names;
    for (size_t i = 0; i < players.size(); i++) {
        player_names.push_back(players[i]->getName());
    }

    if (dealer == nullptr) {
        dealer = make_shared<SimpleDealer>();
    }
    
    game_data = make_unique<GameData>(
        player_stacks, small_blind, big_blind,
        player_names, dealer
    );

    registerGameControlHandlers();
    registerObserverEventHandlers();
    registerPlayerEventHandlers();
    registerPlayerActionGameHandlers();

}

shared_ptr<LaunchGameSignal> SimplePokerGame::getLaunchGameSignal() {
    return launch_game_signal;
}

shared_ptr<StopGameSignal> SimplePokerGame::getStopGameSignal() {
    return stop_game_signal;
}

shared_ptr<AdvanceToNextHandSignal> SimplePokerGame::getAdvanceToNextHandSignal() {
    return advance_to_next_hand_signal;
}

void SimplePokerGame::registerGameControlHandlers() {
    launch_game_signal->connect(
        bind(&SimplePokerGame::onGameLaunched, this)
    );
    stop_game_signal->connect(
        bind(&SimplePokerGame::onGameStopped, this)
    );
    advance_to_next_hand_signal->connect(
        bind(&SimplePokerGame::onAdvanceToNextHand, this)
    );
}

void SimplePokerGame::onGameLaunched() {
    game_events.on_game_start(
        game_data->getActivePlayerNames(),
        game_data->getActivePlayerStacks()
    );

    startHand();
}


void SimplePokerGame::onGameStopped() {
    game_stopped = true;
    game_events.on_game_end(
        game_data->getActivePlayerNames(),
        game_data->getActivePlayerStacks()
    );
}

void SimplePokerGame::startHand() {
    game_events.on_hand_start(
        game_data->getActivePlayerNames(),
        game_data->getActivePlayerStacks()
    );    
    doPreFlop();
}

void SimplePokerGame::waitForPlayerDecision(const string& player_name) {
    waiting_for_decision_ = true;
    game_events.player_events[player_name].on_bet_turn(player_name);
    {
        unique_lock<std::mutex> lock(decision_mutex_);
        decision_cv_.wait(lock, [this] { return !waiting_for_decision_; });
    }
}


void SimplePokerGame::handlePlayerDecision(const string& player_name, int bet_amount) {
    std::lock_guard<std::mutex> lock(decision_mutex_);

    const string& expected_player = game_data->getCurrentPlayer();
    if (player_name != expected_player) {
        game_events.player_events.at(player_name).on_illegal_bet_order(player_name, expected_player);
        return;
    }

    BetResult bet_result = game_data->collectBet(bet_amount);

    if (bet_result.bet_type == WRONG_VALUE) {
        game_events.player_events.at(player_name).on_illegal_bet_value(
            game_data->getValueToCall(),
            game_data->getMinRaise(),
            game_data->getPlayerStack(player_name)
        );
        return;
    }

    if (bet_result.bet_type == WRONG_STATE) {
        throw runtime_error("Game is in wrong state");
    }

    game_events.player_events.at(player_name).on_bet_accepted(
        player_name,
        bet_result.bet_type, bet_result.bet_amount,
        bet_result.new_stack
    );

    waiting_for_decision_ = false;
    decision_cv_.notify_all();
}


void SimplePokerGame::doPreFlop() {
    game_events.on_preflop_start();

    doSmallBlind();
    doBigBlind();
    
    doDealHands();

    collectStageBets();
    game_events.on_preflop_end();

    if (!tryProcessHandFinish()) {
        game_data->advanceToFlop();
        doFlop();
    }
}

void SimplePokerGame::doSmallBlind() {
    const string& small_blind_player = game_data->getCurrentPlayer();

    BetResult result = game_data->postSmallBlind();
    game_events.player_events[small_blind_player].on_bet_accepted(
        small_blind_player,
        result.bet_type, result.bet_amount, result.new_stack
    );
}

void SimplePokerGame::doBigBlind() {
    const string& big_blind_player = game_data->getCurrentPlayer();
    
    BetResult result = game_data->postBigBlind();
    game_events.player_events[big_blind_player].on_bet_accepted(
        big_blind_player, 
        result.bet_type, result.bet_amount, result.new_stack
    );
}

void SimplePokerGame::doDealHands() {
    game_data->dealPlayerHands();

    for (size_t i = 0; i < players.size(); i++) {
        game_events.player_events[players[i]->getName()].on_hand_dealt(
            players[i]->getName(),
            game_data->getPlayerHand(players[i]->getName())
        );
    }
}

void SimplePokerGame::doFlop() {
    game_events.on_flop_start(
        game_data->getFlop()[0],
        game_data->getFlop()[1],
        game_data->getFlop()[2]
    );

    collectStageBets();

    game_events.on_flop_end();

    if (!tryProcessHandFinish()) {
        game_data->advanceToTurn();
        doTurn();
    }
}

void SimplePokerGame::doTurn() {
    game_events.on_turn_start(game_data->getTurn());

    collectStageBets();

    game_events.on_turn_end();

    if (!tryProcessHandFinish()) {
        game_data->advanceToRiver();
        doRiver();
    }
}

void SimplePokerGame::doRiver() {
    game_events.on_river_start(game_data->getRiver());

    collectStageBets();

    game_events.on_river_end();

    if (!tryProcessHandFinish()) {
        game_data->advanceToShowdown();
        doShowdown();
    }
}

void SimplePokerGame::doShowdown() {
    game_events.on_showdown();

    processHandFinish();
}


void SimplePokerGame::collectStageBets() {
    while (!game_data->stageFinished()) {
        const string& current_player = game_data->getCurrentPlayer();
        waitForPlayerDecision(current_player);
    }
}

bool SimplePokerGame::tryProcessHandFinish() {
    if (game_data->handFinished()) {
        processHandFinish();
        return true;
    }
    return false;
}

void SimplePokerGame::processHandFinish() {
    vector<SPot> winning_pots = game_data->allocateWinningPots();

    game_events.on_hand_end(
        game_data->getActivePlayerNames(),
        game_data->getActivePlayerStacks(),
        winning_pots
    );
}


void SimplePokerGame::onAdvanceToNextHand() {
    if (game_data->gameFinished()) {
        return;
    }
    game_data->advanceToNextHand();
    onAdvanceToNextHand();
}

void SimplePokerGame::registerObserverEventHandlers() {
    for (auto observer : observers) {
        game_events.on_game_start.connect(
            bind(
                &IObserver::onGameStart, observer,
                placeholders::_1, placeholders::_2
            )
        );
        game_events.on_game_end.connect(
            bind(
                &IObserver::onGameEnd, observer,
                placeholders::_1, placeholders::_2
            )
        );
        game_events.on_hand_start.connect(
            bind(
                &IObserver::onHandStart, observer,
                placeholders::_1, placeholders::_2
            )
        );
        game_events.on_hand_end.connect(
            bind(
                &IObserver::onHandEnd, observer,
                placeholders::_1, placeholders::_2, placeholders::_3
            )
        );
        game_events.on_preflop_start.connect(
            bind(&IObserver::onPreflopStart, observer)
        );
        game_events.on_preflop_end.connect(
            bind(&IObserver::onPreflopEnd, observer)
        );
        game_events.on_flop_start.connect(
            bind(
                &IObserver::onFlopStart, observer,
                placeholders::_1, placeholders::_2, placeholders::_3
            )
        );
        game_events.on_flop_end.connect(
            bind(&IObserver::onFlopEnd, observer)
        );
        game_events.on_turn_start.connect(
            bind(&IObserver::onTurnStart, observer, placeholders::_1)
        );
        game_events.on_turn_end.connect(
            bind(&IObserver::onTurnEnd, observer)
        );
        game_events.on_river_start.connect(
            bind(&IObserver::onRiverStart, observer, placeholders::_1)
        );
        game_events.on_river_end.connect(
            bind(&IObserver::onRiverEnd, observer)
        );
        game_events.on_showdown.connect(
            bind(&IObserver::onShowdown, observer)
        );

        for (auto player : players) {
            const string& player_name = player->getName();
            game_events.player_events[player_name].on_hand_dealt.connect(
                bind(
                    &IObserver::onPlayerHandDealt, observer,
                    placeholders::_1, placeholders::_2
                )
            );
            game_events.player_events[player_name].on_bet_turn.connect(
                bind(&IObserver::onPlayerBetTurn, observer, placeholders::_1)
            );
            game_events.player_events[player_name].on_bet_accepted.connect(
                bind(
                    &IObserver::onPlayerBetAccepted, observer,
                    placeholders::_1, placeholders::_2, placeholders::_3, placeholders::_4
                )
            );
        }        
    }
}

void SimplePokerGame::registerPlayerEventHandlers() {
    // Register handlers of game events by each player
    for (size_t i = 0; i < players.size(); i++) {
        auto player = players[i];
        const string& player_name = player->getName();
        
        // Connect game events to player handlers
        PlayerEvents& player_events = game_events.player_events[player_name];
        
        player_events.on_hand_dealt.connect(
            bind(&IPlayer::onHandDealt, player, placeholders::_2)
        );

        player_events.on_bet_turn.connect(
            bind(&IPlayer::onBetTurn, player)
        );

        player_events.on_illegal_bet_value.connect(
            bind(&IPlayer::onIllegalBetValue, player, 
                placeholders::_1, placeholders::_2, placeholders::_3)
        );

        player_events.on_illegal_bet_order.connect(
            bind(&IPlayer::onIllegalBetOrder, player, placeholders::_2)
        );
        
        // register bet accepted event for each player for each other player and self
        for (size_t j = 0; j < players.size(); j++) {
            const string& other_player_name = players[j]->getName();
            PlayerEvents& other_player_events = game_events.player_events[other_player_name];
            other_player_events.on_bet_accepted.connect(
                bind(
                    &IPlayer::onBetAccepted, player,
                    placeholders::_1, placeholders::_2,
                    placeholders::_3, placeholders::_4
                )
            );
        }
    }
}

void SimplePokerGame::registerPlayerActionGameHandlers() {
    // Register handlers of player actions by the game
    for (size_t i = 0; i < players.size(); i++) {
        auto player = players[i];
        const string& player_name = player->getName();

        // Connect player bet attempt to game's handler
        player->player_bet_attempt.connect(
            bind(&SimplePokerGame::handlePlayerDecision, this, player_name, placeholders::_1)
        );
    }
}