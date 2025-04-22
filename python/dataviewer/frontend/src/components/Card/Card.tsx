import style from './Card.module.css';
import { Card as CardModel } from '../classes/Card.ts';


interface CardBaseProps {
    width?: number;
    height?: number;
}

interface VisibleCardProps extends CardBaseProps {
    card: CardModel;
}

// Component for rendering visible cards
function VisibleCard({ card, width = 50, height = 70 }: VisibleCardProps) {
    return (
        <img
            src={`src/assets/cards/${card.rank}${card.suit}.svg`}
            alt={`${card.rank}${card.suit}`}
            className={style.card}
            style={{ width: `${width}px`, height: `${height}px`}}
        />
    );
}

// Component specifically for face-down cards
function FaceDownCard({ width = 50, height = 70 }: CardBaseProps) {
    return (
        <div className={style.cardFacedown}
             style={{ width: `${width}px`, height: `${height}px`}}>
            <img 
                src="src/assets/cards/back_blue.svg" 
                alt="Card back" 
                className={style.cardBack}
            />
        </div>
    );
}

// Component specifically for empty card placeholders
function EmptyCard({ width = 50, height = 70 }: CardBaseProps) {
    return (
        <div 
            className={style.cardEmpty}
            style={{ width: `${width}px`, height: `${height}px` }}
        >
            
        </div>
    );
}

// Main Card component that decides which component to render
interface CardProps extends CardBaseProps {
    card?: CardModel;
    faceDown?: boolean; // More explicit than an enum
}

function Card(props: CardProps) {
    const { card, faceDown, ...rest } = props;
    
    // Logic for which component to render
    if (faceDown) {
        // No card but faceDown is true - render face down card
        return <FaceDownCard {...rest} />;
    } else if (card) {
        // Card data provided - render visible card
        return <VisibleCard {...rest} card={card} />;
    } else {
        // No card and not face down - render empty placeholder
        return <EmptyCard {...rest} />;
    }
}

export default Card;