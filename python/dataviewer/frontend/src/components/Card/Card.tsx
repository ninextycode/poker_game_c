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

export function Card(props: CardProps) {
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


interface CardSpanProps {
    card: CardModel;
}

export function CardSpan({ card }: CardSpanProps) {
    // Define color based on suit
    const suitColorClasses = {
        h: 'text-red-500',
        d: 'text-blue-600',
        c: 'text-green-600',
        s: 'text-black'
    };
    
    // Define suit symbols
    const suitSymbols = {
        h: '\u2665\uFE0E', // Heart (U+2665)
        d: '\u2666\uFE0E', // Diamond (U+2666)
        c: '\u2663\uFE0E', // Club (U+2663)
        s: '\u2660\uFE0E'  // Spade (U+2660)
    };
    // \uFE0E postfix make it color-able
    
    return (
        <span 
            className={
                `bg-white rounded px-1 py-0.5 inline-flex items-center font-bold shadow-sm
                ${suitColorClasses[card.suit]}`
            }
        >
            {card.rank}{suitSymbols[card.suit]}
        </span>
    );
}

export default Card;