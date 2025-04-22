import React from 'react';
import styles from './Table.module.css';
import { Stage } from '../classes/Table';
import { HandInfo, HandState } from '../../client'
import Card from '../Card/Card';
import Player from '../Player/Player';
import { Card as CardModel } from '../classes/Card';


// Component for displaying community cards
function CommunityCards({ cards, stage }: { cards: number[], stage: Stage }): React.ReactElement {
    // Convert card codes to Card objects
    const cardObjects = cards.map(code => CardModel.fromInt(code));
    
    // Determine how many cards to show based on stage
    // Stage 0: Preflop - no cards
    // Stage 1: Flop - first 3 cards
    // Stage 2: Turn - first 4 cards
    // Stage 3: River - all 5 cards
    // Stage 4: Showdown - all 5 cards
    let visibleCardsCount = 0;
    if (stage === 1) visibleCardsCount = 3;     // Flop
    else if (stage === 2) visibleCardsCount = 4; // Turn
    else if (stage >= 3) visibleCardsCount = 5;  // River and Showdown
    
    // Get only the cards that should be visible at this stage
    const visibleCards = cardObjects.slice(0, visibleCardsCount);
    
    console.log("visibleCards " + cardObjects)

    return (
        <div className={styles.communityCards}>
            {/* Render visible cards */}
            {visibleCards.map((card, index) => (
                <Card key={index} card={card} width={80} height={112} faceDown={card === null} />
            ))}
            {/* Add empty cards for missing community cards */}
            {Array(5 - visibleCardsCount).fill(0).map((_, index) => (
                <Card key={`empty-${index}`} width={80} height={112} />
            ))}
        </div>
    );
}

// Component for displaying pot information
function PotInfo({ handState, handInfo }: { handState: HandState; handInfo: HandInfo }): React.ReactElement {
    // Get current stage pots or use empty array if not available
    const previousStage = (handState.stage as number) - 1;
    
    const hasPots = (
        handInfo.pots_after_stage &&
        0 <= previousStage && 
        previousStage < handInfo.pots_after_stage.length 
    )
    const pots = hasPots ? handInfo.pots_after_stage![previousStage] : [];
    
    // Calculate the total pot amount
    const totalPot = pots.reduce((sum, pot) => sum + parseFloat(pot.amount), 0);
    
    return (
        <div className={styles.potInfo}>
            <div className={styles.mainPot}>Total Pot: ${totalPot.toFixed(2)}</div>
            {pots.length > 1 && (
                <div className={styles.sidePots}>
                    {pots.map((pot, index) => (
                        <div key={index} className={styles.sidePot}>
                            {index === 0 ? 'Main' : `Side ${index}`}: ${parseFloat(pot.amount).toFixed(2)}
                        </div>
                    ))}
                </div>
            )}
        </div>
    );
}

// Component for displaying the last action
function ActionInfo({ handState, handInfo }: { handState: HandState; handInfo: HandInfo }): React.ReactElement | null {
    const action = handState.last_action;
    if (!action) return null;
    
    const playerName = handInfo.player_names[action.player_idx];
    const actionType = action.action_type;
    
    return (
        <div className={styles.actionInfo}>
            <span className={styles.playerName}>{playerName}</span> 
            <span className={styles.actionType}>{actionType}</span>
            {action.amount > 0 && <span className={styles.actionAmount}>${action.amount}</span>}
        </div>
    );
}

// Component for displaying the game stage
function StageInfo({ stage }: { stage: Stage }): React.ReactElement {
    const stageNames = ['Preflop', 'Flop', 'Turn', 'River', 'Showdown'];
    
    return (
        <div className={styles.stageInfo}>
            {stageNames[stage]}
        </div>
    );
}


interface TableProps {
    handInfo: HandInfo;
    handState: HandState;
}

// Main Table component
function Table({ handInfo, handState }: TableProps): React.ReactElement {
    // Create player objects from handInfo and handState
    function createPlayers() {
        return handInfo.player_names.map(function(name, index) {
            const stack = parseFloat(handState.player_stacks[index]);
            const hasFolded = handState.player_folded.includes(index);
            
            // Get player cards if available
            let hand = undefined;
            if (handInfo.player_cards[index]) {
                const [card1Code, card2Code] = handInfo.player_cards[index] as [number, number];
                hand = [CardModel.fromInt(card1Code), CardModel.fromInt(card2Code)];
            }
            
            // Calculate total bet for this stage
            const stageBet = parseFloat(handState.stage_bets[index]);
            
            return {
                name,
                position: index,
                stack,
                id: index.toString(),
                hasFolded,
                hand,
                total_stage_bet: stageBet,
                last_stage_bet: 0 // We don't have this information directly
            };
        });
    }
    
    const players = createPlayers();
    
    // Calculate number of seats (based on the number of players)
    const numberOfSeats = players.length;
    const dealerPosition = handInfo.dealer_position;
    
    // Create player positions array (with null for empty seats)
    function createPlayerPositions() {
        // Create player positions array
        const positions = Array(numberOfSeats).fill(null);
        players.forEach(function(player) {
            positions[player.position] = player;
        });
        
        // Map to the format needed for rendering
        return positions.map(function(player, index) {
            return {
                player,
                position: index,
                isEmpty: !player,
            };
        });
    }

    const playerPositions = createPlayerPositions();

    // Get last action player position
    const lastActionPosition = handState.last_action ? handState.last_action.player_idx : -1;

    // Calculate positions for top and bottom rows
    function calculateTablePositions() {
        const halfSeats = Math.ceil(numberOfSeats / 2);
        return {
            topPositions: playerPositions.slice(0, halfSeats),
            bottomPositions: playerPositions.slice(halfSeats).reverse() // Reverse for symmetry
        };
    }

    const { topPositions, bottomPositions } = calculateTablePositions();

    return (
        <div className={styles.tableWrapper}>
            <div className={styles.tableContainer}>
                <div className={styles.table}>
                    {/* Top row players */}
                    <div className={styles.topPlayers}>
                        {topPositions.map(({ player, position, isEmpty }, idx) => (
                            <div key={`top-${idx}`} className={styles.playerPosition}>
                                {!isEmpty && (
                                    <Player 
                                        player={player} 
                                        isDealer={position === dealerPosition} 
                                        justActed={position === lastActionPosition}
                                    />
                                )}
                            </div>
                        ))}
                    </div>
                    
                    {/* Table center with community cards */ }
                    <div className={styles.tableCenter}>
                        <div className={styles.communityCardBlock}>
                            <CommunityCards cards={handInfo.community_cards} stage={handState.stage} />
                            <StageInfo stage={handState.stage} />
                        </div>
                        
                        {/* Action and pot info block */}
                        <div className={styles.potInfoBlock}>
                            <ActionInfo handState={handState} handInfo={handInfo} />
                            <PotInfo handState={handState} handInfo={handInfo} />
                        </div>
                    </div>
                    
                    {/* Bottom row players */}
                    <div className={styles.bottomPlayers}>
                        {bottomPositions.map(({ player, position, isEmpty }, idx) => (
                            <div key={`bottom-${idx}`} className={styles.playerPosition}>
                                {!isEmpty && (
                                    <Player 
                                        player={player}
                                        isDealer={position === dealerPosition}
                                        justActed={position === lastActionPosition}
                                    />
                                )}
                            </div>
                        ))}
                    </div>
                </div>
            </div>
        </div>
    );
}

export default Table;