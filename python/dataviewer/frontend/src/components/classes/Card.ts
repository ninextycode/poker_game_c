export const SUITS = ['h', 'd', 'c', 's'] as const;
export const RANKS = ['2', '3', '4', '5', '6', '7', '8', '9', 'T', 'J', 'Q', 'K', 'A'] as const;

export type Suit = typeof SUITS[number];
export type Rank = typeof RANKS[number];

export class Card {
    constructor(
        public readonly suit: Suit,
        public readonly rank: Rank,
        public readonly code: number
    ) {}

    static fromString(str: string): Card {
        const rankStr = str.slice(0, -1);
        const suitChar = str.slice(-1).toLowerCase();
        
        if (!SUITS.includes(suitChar as any) || !RANKS.includes(rankStr as any)) {
            throw new Error(`Invalid card string: ${str}`);
        }
        
        const rank = rankStr as Rank;
        const suit = suitChar as Suit;
        const rankIndex = RANKS.indexOf(rank as any);
        const suitIndex = SUITS.indexOf(suit);
        const code = rankIndex * 4 + suitIndex;
        
        return new Card(suit, rank, code);
    }

    static fromInt(code: number): Card | undefined {
        // TODO find better encoding for missing and face down cards
        // now negative card is "face down"
        if (code < 0) {
            return undefined;
        }

        if (code > 51) {
            throw new Error(`Invalid card code: ${code}`);
        }
        
        const suitIndex = code % 4;
        const rankIndex = Math.floor(code / 4);
        
        return new Card(
            SUITS[suitIndex] as Suit,
            RANKS[rankIndex] as Rank,
            code
        );
    }

    toString(): string {
        return `${this.rank}${this.suit}`;
    }
}

export type Hand = [Card, Card];

