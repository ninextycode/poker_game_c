import { Player as PlayerModel } from '../classes/Player';
import Card from '../Card/Card';
import style from './Player.module.css'

interface PlayerProps {
    player: PlayerModel;
    isDealer: boolean;
    justActed: boolean;
    bottomRow?: boolean;
}

function Player({ player, isDealer = false, justActed = false, bottomRow = false }: PlayerProps) {
    const { name, stack, hand, hasFolded, total_stage_bet, win } = player;
    const chips_near_player = win > 0 ? `+${win}` : (total_stage_bet > 0 ? total_stage_bet : null);

    // Determine player state classes
    // Determine player state classes
    const playerStateClasses = hasFolded
        ? 'opacity-40 bg-gray-700'
        : justActed 
            ? `border-2 border-blue-500 shadow-lg shadow-blue-400/50 ${style.pulse}`
            : 'border-2 border-green-400'; // Removed shadow-lg shadow-green-400/50
    
    return (
        <div className={`items-center p-2.5 rounded-lg bg-black/20 text-white relative transition-all duration-300 ease-in-out ${playerStateClasses}`}>
            {/* Dealer button */}
            {isDealer && (
                <div className="absolute -top-2.5 -left-2.5 w-6 h-6 rounded-full bg-white text-black flex items-center justify-center font-bold border-2 border-blue-500">
                    D
                </div>
            )}
            
            {/* Player info */}
            <div className="</div>text-center mb-1.5">
                <div className="text-sm">{name}</div>
                <div className="font-bold text-sm text-yellow-400">${stack}</div>
                
                {/* Show bet amount if any when player is in a bottom row */}
                {bottomRow && chips_near_player && (
                    <div className="absolute bottom-37 left-20 bg-amber-500 px-2 py-0.5 rounded-xl border border-black text-base font-bold [text-shadow:_-1px_0_black,_0_1px_black,_1px_0_black,_0_-1px_black]">
                        {chips_near_player}
                    </div>
                )}

                {/* Show bet amount if any if player is in a top row*/}
                {!bottomRow && chips_near_player && (
                    <div className="absolute -bottom-6 bg-amber-500 px-2 py-0.5 rounded-xl border border-black text-base font-bold [text-shadow:_-1px_0_black,_0_1px_black,_1px_0_black,_0_-1px_black]">
                        {chips_near_player}
                    </div>
                )}
            </div>
            
            {/* Player cards */}
            <div className="flex gap-1">
                {hand ? (
                    <>
                        <Card card={hand[0]} />
                        <Card card={hand[1]} />
                    </>
                ) : (
                    <>
                        <Card faceDown={!hasFolded}/>
                        <Card faceDown={!hasFolded}/>
                    </>
                )}
            </div>
        </div>
    );
}

export default Player;