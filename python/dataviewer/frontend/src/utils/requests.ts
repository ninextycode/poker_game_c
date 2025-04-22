import { Card } from '../components/classes/Card';
import { Table, Pot, Action, Stage } from '../components/classes/Table';
import { Player } from '../components/classes/Player';

// TypeScript interfaces to match backend Pydantic models
interface PotModel {
  amount: number;
  players_idx: number[];
}

interface PotWinningModel {
  amount: number;
  player_idx: number;
  pot_idx: number;
}

interface ActionModel {
  player_idx: number;
  stage: number;
  action_no: number;
  action_type: string;
  amount: number;
}

interface HandStateModel {
  stage: number;
  player_stacks: number[];
  player_folded: number[];
  stage_bets: number[];
  last_action: ActionModel | null;
}

interface HandInfoModel {
  player_names: string[];
  dealer_position: number;
  player_cards: ([number, number] | null)[];
  community_cards: number[];
  pots_after_stage: PotModel[][] | null;
  winning_pots: PotWinningModel[];
}

interface HandHistoryResponse {
  info: HandInfoModel;
  states: HandStateModel[];
}

/**
 * Fetches hand history data from the backend API
 * 
 * @param handId - The ID of the hand to fetch history for
 * @returns Promise with the hand history data or throws an error
 */
export async function fetchHandHistory(handId: number): Promise<HandHistoryResponse> {
  try {
    const response = await fetch(`http://localhost:8000/hands/${handId}/history`);
    
    if (!response.ok) {
      // Handle HTTP errors
      if (response.status === 404) {
        throw new Error(`Hand with ID ${handId} not found`);
      }
      throw new Error(`API error: ${response.status} ${response.statusText}`);
    }
    
    const data: HandHistoryResponse = await response.json();
    return data;
  } catch (error) {
    console.error('Error fetching hand history:', error);
    throw error;
  }
}

/**
 * Converts HandHistoryResponse to an array of Table models for the interactive table
 * 
 * @param handHistory - The hand history response from the API
 * @returns Array of Table model instances representing each state of the hand
 */
export function convertHandHistoryToTableModels(handHistory: HandHistoryResponse): Table[] {
  const { info, states } = handHistory;
  
  return states.map(state => {
    // Create player instances for each player
    const players = info.player_names.map((name, idx) => {
      const hand = info.player_cards[idx] ? [
        Card.fromInt(info.player_cards[idx]![0]),
        Card.fromInt(info.player_cards[idx]![1])
      ] : undefined;
      
      return new Player(
        name,
        idx,
        state.player_stacks[idx],
        idx.toString(),
        state.stage_bets[idx] || 0,
        0, // last_stage_bet not directly available
        hand,
        state.player_folded.includes(idx)
      );
    });

    // Convert community cards
    const communityCardsVisible = info.community_cards.slice(0, 
      state.stage === Stage.Preflop ? 0 : 
      state.stage === Stage.Flop ? 3 :
      state.stage === Stage.Turn ? 4 : 5
    );
    const communityCards = communityCardsVisible.map(cardInt => Card.fromInt(cardInt));

    // Convert pots
    const pots = state.stage > 0 && info.pots_after_stage 
      ? info.pots_after_stage[state.stage - 1].map(pot => 
          new Pot(pot.amount, pot.players_idx.map(idx => idx.toString()))
        )
      : [];

    // Convert last action if present
    let lastAction = null;
    if (state.last_action) {
      const playerName = info.player_names[state.last_action.player_idx];
      lastAction = new Action(
        playerName,
        state.last_action.player_idx,
        state.last_action.action_type,
        state.last_action.amount
      );
    }

    // Create and return the Table model
    return new Table(
      players,
      communityCards,
      state.stage,
      pots,
      info.dealer_position,
      info.player_names.length,
      lastAction
    );
  });
}