import { Hand } from "./Card.ts"


export class Player {
    constructor(
        public readonly name: string,
        // public position: number,
        public stack: number,
        // public readonly id: string = "",
        // total amount of chips placed on this betting stage
        public total_stage_bet: number = 0,
        // latest amount added, the "raise-by" amount
        // public last_stage_bet: number = 0,
        public hand: Hand,
        public hasFolded: boolean = false,
        public win: number = 0
    ) {}
}
