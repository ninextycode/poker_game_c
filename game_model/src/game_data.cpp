#include "game_data.h"
#include <stdexcept>
#include <iostream>


GameData::GameData(
    const vector<int>& player_initial_stacks,
    int small_blind, int big_blind,
    const vector<string>& player_names,
    shared_ptr<IDealer> dealer
) :
    small_blind(small_blind),
    big_blind(big_blind),
    dealer(dealer),
    round_data(nullptr)
{
    if (player_names.size() == 0) {
        for (size_t i = 0; i < player_initial_stacks.size(); i++) {
            active_player_names.push_back("Player " + to_string(i));
        }
    } else {
        for (const string& name : player_names) {
            active_player_names.push_back(name);
        }
    }

    size_t player_idx = 0;
    for (const string& name : active_player_names) {
        player_stack_map[name] = player_initial_stacks[player_idx++];
    }

    updatePlayerIndices();
}

void GameData::initRoundData() {
    dealer->reset();
    vector<int> player_stacks = getActivePlayerStacks();
    round_data = make_unique<Round>(
        player_stacks, small_blind, big_blind
    );
}

const vector<string>& GameData::getActivePlayerNames() {
    return active_player_names;
}

vector<int> GameData::getActivePlayerStacks() {
    vector<int> player_stacks;
    for (const string& name : active_player_names) {
        player_stacks.push_back(player_stack_map.at(name));
    }
    return player_stacks;
}

bool GameData::hasPlayerFolded(const string& player_name) const {
    int player_idx = player_idx_map.at(player_name);
    return round_data->view().hasPlayerFolded(player_idx);
}
    
void GameData::updatePlayerIndices() {
    int player_idx = 0;
    for (const string& name : active_player_names) {
        player_idx_map[name] = (player_idx++);
    }
}


void GameData::preparePlayersForNextRound() {
    const string& last_front_player = active_player_names.front();

    vector<string> new_active_player_names;
    // new_active_player_names.reserve(active_player_names.size());
    for (const string& name : active_player_names) {
        if (player_stack_map.at(name) > 0) {
            new_active_player_names.push_back(name);
        }
    }   

    active_player_names = std::move(new_active_player_names);

    if (active_player_names.front() != last_front_player) {
        active_player_names.insert(
            active_player_names.begin(), active_player_names.back()
        );
        active_player_names.pop_back();
    }

    updatePlayerIndices();
}


bool GameData::stageFinished() {
    return round_data->view().stageFinished();
}

const string& GameData::getCurrentPlayer() {    
    int current_idx = round_data->view().getCurrentPlayerIdx();
    return active_player_names.at(current_idx);
}

BetResult GameData::collectBet(int amount) {
    const string& current_player = getCurrentPlayer();
    BetResult bet_result = round_data->view().collectBet(amount);
    player_stack_map.at(current_player) = bet_result.new_stack;
    return bet_result;
}

int GameData::getValueToCall() {
    return round_data->view().getValueToCall();
}

int GameData::getMinRaiseTo() {
    return round_data->view().getMinRaiseTo();
}

void GameData::postBlinds() {    
    round_data->view().postBlinds();
}

BetResult GameData::postSmallBlind() {
    const string& current_player = getCurrentPlayer();
    BetResult bet_result = round_data->view().postSmallBlind();
    player_stack_map.at(current_player) = bet_result.new_stack;
    return bet_result;
}

BetResult GameData::postBigBlind() {
    const string& current_player = getCurrentPlayer();
    BetResult bet_result = round_data->view().postBigBlind();
    player_stack_map.at(current_player) = bet_result.new_stack;
    return bet_result;
}

int GameData::getSmallBlind() const {
    return small_blind; 
}

int GameData::getBigBlind() const {
    return big_blind; 
}

void GameData::dealPlayerHands() {
    // Deal cards to each player
    for (const string& name : active_player_names) {
        Hand player_hand = dealer->dealHand(name);
        int idx = player_idx_map.at(name);
        round_data->view().dealPlayerHand(idx, player_hand);
    }
}


bool GameData::roundFinished() {
    return round_data->view().roundFinished();
}

bool GameData::gameFinished() {
    return getNActivePlayers() <= 1;
}


int GameData::getNActivePlayers() {
    return active_player_names.size();
}

Stage GameData::getStage() {
    return round_data->view().getCurrentStage();
}

Stage GameData::advanceToFlop() {
    array<int, 3> flop = dealer->dealFlop();
    round_data->view().advanceToFlop(flop[0], flop[1], flop[2]);
    return Stage::FLOP;
}

Stage GameData::advanceToTurn() {
    round_data->view().advanceToTurn(dealer->dealTurn());
    return Stage::TURN;
}

Stage GameData::advanceToRiver() {
    round_data->view().advanceToRiver(dealer->dealRiver());
    return Stage::RIVER;
}

Stage GameData::advanceToShowdown() {
    round_data->view().advanceToShowdown();
    return Stage::SHOWDOWN;
}

Stage GameData::advanceToNextStage() {
    Stage current_stage = getStage();
    
    switch (current_stage) {
        case Stage::PREFLOP:
            return advanceToFlop();
        case Stage::FLOP:
            return advanceToTurn();
        case Stage::TURN:
            return advanceToRiver();
        case Stage::RIVER:
            return advanceToShowdown();
        case Stage::SHOWDOWN:
            throw logic_error("Cannot advance beyond river");
        default:
            throw runtime_error("Invalid stage " + to_string((int) current_stage));
    }
}

Hand GameData::getPlayerHand(const string& player_name) {
    int player_idx = player_idx_map.at(player_name);
    return round_data->view().getPlayerHand(player_idx);
}

int GameData::getPlayerStack(const string& player_name) {
    return player_stack_map.at(player_name);
}

int GameData::getPlayerCurrentStageBet(const string& player_name) {
    int player_idx = player_idx_map.at(player_name);
    return round_data->view().getPlayerBetChipsCurrentStage(player_idx);
}

SPot GameData::convertPot(const Pot<>& pot) {
    SPot spot;
    for (int player_idx : pot.players) {
        spot.players.push_back(active_player_names[player_idx]);
    }
    spot.amount = pot.amount;
    return spot;
}

vector<SPot> GameData::getTotalPots() {
    vector<Pot<>> hand_pots = round_data->view().getPotsChips();
    vector<SPot> game_pots;
    
    for (const auto& pot : hand_pots) {
        game_pots.push_back(convertPot(pot));
    }
    return game_pots;
}

vector<SPot> GameData::getPotsBeforeCurrentStage() {
    vector<Pot<>> hand_pots = round_data->view().getPotsChipsBeforeCurrentStage();
    vector<SPot> game_pots;
    
    for (const auto& pot : hand_pots) {
        game_pots.push_back(convertPot(pot));
    }
    return game_pots;
}

array<uint8_t, 3> GameData::getFlop() {
    return round_data->view().getFlop();
}

uint8_t GameData::getTurn() {
    return round_data->view().getTurn();
}

uint8_t GameData::getRiver() {
    return round_data->view().getRiver();
}

const vector<uint8_t>& GameData::getCommunityCards() {
    return round_data->view().getCommunityCards();
}

vector<SPot> GameData::finalizeCurrentRoundStacks() {
    round_data->view().distributeWinnings();

    vector<Pot<>> hand_pots = round_data->view().getWinningsPotsChips();
    vector<SPot> game_pots;
    
    for (const auto& pot : hand_pots) {
        game_pots.push_back(convertPot(pot));
    }

    vector<int> final_stacks = round_data->view().getPlayerStacks();

    for (size_t i = 0; i < active_player_names.size(); i++) {
        player_stack_map.at(active_player_names[i]) = final_stacks[i];
    }

    return game_pots;
}

vector<int> GameData::getHandRanks() {
    return round_data->view().getHandRanks();
}

const vector<uint8_t>& GameData::getCommunityCards() const {
    return round_data->view().getCommunityCards();
}

const vector<Hand>& GameData::getHands() const {
    return round_data->view().getHands();
}
