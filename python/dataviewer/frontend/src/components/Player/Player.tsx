import styles from './Player.module.css';
import { Player as PlayerModel } from '../classes/Player';
import Card from '../Card/Card';

interface PlayerProps {
    player: PlayerModel;
    isDealer: boolean;
    justActed: boolean;
}

function Player({ player, isDealer = false, justActed = false }: PlayerProps) {
    const { name, stack, hand, hasFolded, total_stage_bet } = player;
    
    // Simplified player state class logic
    const playerStateClass = 
        hasFolded ? styles.folded :
        justActed ? styles.justActed :
        styles.active;    // Default to active if not folded or just acted
    
    return (
        <div className={`${styles.playerContainer} ${playerStateClass}`}>
            {/* Dealer button */}
            {isDealer && <div className={styles.dealerButton}>D</div>}
            
            {/* Player info */}
            <div className={styles.playerInfo}>
                <div className={styles.playerName}>{name}</div>
                <div className={styles.chipCount}>${stack}</div>
                
                {/* Show bet amount if any */}
                {total_stage_bet > 0 && (
                    <div className={styles.betAmount}>{total_stage_bet}</div>
                )}
            </div>
            
            {/* Player cards */}
            <div className={styles.playerCards}>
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