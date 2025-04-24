import React from 'react';
import { Stage } from '../classes/Table';
import { HandInfo, HandState } from '../../client'
import { Card, CardSpan } from '../Card/Card';
import Player from '../Player/Player';
import { Card as CardModel } from '../classes/Card';
import { PotWinning } from 'src/client'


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
        <div className="flex gap-[5px] justify-center my-2.5">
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
        <div className="text-center text-white my-2.5 font-bold">
            <div className="bg-black/80 rounded text-base mb-[5px] py-[5px] px-[10px] w-fit mx-auto">Total Pot: ${totalPot.toFixed(2)}</div>
            {pots.length > 1 && (
                <div className="flex flex-col gap-1 items-center text-[0.9rem]">
                    {pots.map((pot, index) => (
                        <div key={index} className="bg-black/30 py-[2px] px-2 rounded-[10px] w-fit">
                            {index === 0 ? 'Main Pot' : `Side Pot ${index}`}: {parseFloat(pot.amount).toFixed(2)}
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
        <div className="bg-black/80 rounded text-white py-[5px] px-[10px] mt-2.5 text-base w-fit mx-auto">
            <span className="mr-[5px]">{playerName}</span> 
            <span className="font-bold text-[#ffc107] mr-[5px]">{actionType}</span>
            {action.amount > 0 && <span className="font-bold text-white">${action.amount}</span>}
        </div>
    );
}


// Component for displaying the game stage
function StageInfo({ stage }: { stage: Stage }): React.ReactElement {
    const stageNames = ['Preflop', 'Flop', 'Turn', 'River', 'Showdown'];
    
    return (
        <div className="bg-black/70 text-white py-[5px] px-[15px] rounded-[20px] mb-2.5 font-bold text-sm w-fit mx-auto">
            {stageNames[stage]}
        </div>
    );
}



interface FinalInfoProps {
    handInfo: HandInfo;
}
function FinalInfo({ handInfo } : FinalInfoProps) : React.ReactElement {
    // Render player combinations
    const renderCombinations = () => {
        return handInfo.hand_combinations.map((combination, index) => {
            if (combination === null) return null;
            const combination_cards = (
                combination.sorted_cards.map((card_int) => {
                    const card = CardModel.fromInt(card_int);
                    return card && <CardSpan card={card}/>;
                })
            );
            return (
                <div key={`combo-${index}`} className="bg-black/70 text-white py-[3px] px-[10px] rounded text-sm w-fit mx-auto">
                    <span className="font-bold">{handInfo.player_names[index]}</span>
                    {' finished with '}
                    <span className="font-bold">{combination.combination_type.replace("_", " ")}</span>
                    {' : '}
                    {combination_cards}
                </div>
            );
        }).filter(x => !!x);
    };

    // Render pot winnings
    const renderPotWinnings = () => {
        return handInfo.winning_pots.map((pot: PotWinning, index) => (
            <div key={`pot-${index}`} className="bg-black/70 text-white py-[3px] px-[10px] rounded text-sm w-fit mx-auto">
                <span className="font-bold">{handInfo.player_names[pot.player_idx]}</span>
                {' won '}<span className="font-bold text-[rgba(255,193,7,1)]">{pot.amount}</span>
                {' from '}{pot.pot_idx === 0 ? 'Main Pot' : `Side Pot ${pot.pot_idx}`}
            </div>
        ));
    };

    return (
        <div className="text-center">
            <div className="flex flex-col items-center gap-1">
                {renderCombinations()}
                {renderPotWinnings()}
            </div>
        </div>
    );
}


interface TableProps {
    handInfo: HandInfo;
    handState: HandState;
    finalState?: boolean;
}

// Main Table component
function Table({ handInfo, handState, finalState = false }: TableProps): React.ReactElement {
    // Create player objects from handInfo and handState
    const players = handInfo.player_names.map((name, index) => {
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
        
        let win = 0;
        if (finalState) {
            // Calculate winnings for each player in final state
            handInfo.winning_pots.forEach(pot => {
                if (pot.player_idx === index) {
                    win += parseFloat(pot.amount);
                }
            });
        }

        return {
            name,
            position: index,
            stack,
            id: index.toString(),
            hasFolded,
            hand,
            total_stage_bet: stageBet,
            win: win
        };
    });
    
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
        <div className="relative min-w-[1200px] min-h-[600px] mb-5">
            <div className="mx-auto p-5">
                <div 
                    className="relative w-[1000px] mx-auto bg-[rgba(30,126,52,1)] 
                    rounded-[150px] border-8 border-[rgba(107,62,46,1)] 
                    flex flex-col justify-between p-5 shadow-md overflow-visible"
                >{/* Top row players */}
                    <div className="flex justify-around w-full h-[120px] mb-2.5">
                        {topPositions.map(({ player, position, isEmpty }, idx) => (
                            <div key={`top-${idx}`} className="w-[140px] h-[120px] flex justify-center items-center">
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
                    <div className="flex-1 grid grid-cols-[450px_300px] m-[30px] mx-auto">
                        <div>
                            <CommunityCards cards={handInfo.community_cards} stage={handState.stage} />
                            <StageInfo stage={handState.stage} />
                        </div>
                        
                        {/* Action and pot info block */}
                        <div>
                            <ActionInfo handState={handState} handInfo={handInfo} />
                            {!finalState && <PotInfo handState={handState} handInfo={handInfo} />}
                        </div>

                        {/* Final table state information - winnings and combinations */}
                        {finalState && (
                        <div className="col-span-2 flex justify-around w-full mb-2.5"> 
                            <FinalInfo handInfo={handInfo} />
                        </div>
                        )}
                    </div>
                    

                    {/* Bottom row players */}
                    <div className="flex justify-around w-full h-[120px] mt-2.5 relative bottom-0">
                        {bottomPositions.map(({ player, position, isEmpty }, idx) => (
                            <div key={`bottom-${idx}`} className="w-[140px] h-[120px] flex justify-center items-center">
                                {!isEmpty && (
                                    <Player 
                                        player={player}
                                        isDealer={position === dealerPosition}
                                        justActed={position === lastActionPosition}
                                        bottomRow={true}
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