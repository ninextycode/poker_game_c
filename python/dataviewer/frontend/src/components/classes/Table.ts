import { Card } from './Card';
import { Player } from './Player';

// Betting stages enum
export enum Stage {
    Preflop = 0,
    Flop,
    Turn,
    River,
    Showdown
}

// Pot class similar to Python model
export class Pot {
    constructor(
        public amount: number,
        public players: string[]    // player IDs who can win this pot
    ) {}
}

// Action class to track player actions
export class Action {
    constructor(
        public playerName: string,
        public playerPosition: number,
        // use string for now because I am using custom extended action list
        public actionType: string,
        public amount: number
    ) {}
}

// Game state class
export class Table {
    public playersByPositions: Player[];

    constructor(
        public players: Player[],
        public communityCards: Card[],
        public stage: Stage,
        public pots: Pot[],
        public readonly dealerPosition: number,
        public readonly numberOfSeats: number,
        public lastAction: Action | null
    ) {
        if (numberOfSeats > 10) {
            throw new Error("Number of seats cannot be more than 10");
        }
        
        this.playersByPositions = Array(numberOfSeats).fill(null);
        for (const player of players) {
            this.playersByPositions[player.position] = player;
        }
    }

    public getPlayerPosition(name: string): number {
        for (const player of this.players) {
            if (player.name === name) {
                return player.position;
            }
        }
        return -1;
    }

    public getLastActionPlayerPosition(): number {
        if (this.lastAction) {
            return this.lastAction.playerPosition;
        } else {
            return -1;
        }
    }

    
}