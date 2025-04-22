import React, { useState, useEffect } from 'react';
import Table from '../Table/Table';
import styles from './InteractiveTable.module.css';
import { HandState, HandInfo } from '../../client';

interface InteractiveTableProps {
    handInfo: HandInfo;
    handStates: HandState[]; // Array of table states
    onNextHand?: () => void;
    onPrevHand?: () => void;
}
function InteractiveTable({ 
    handInfo, handStates, onNextHand, onPrevHand
}: InteractiveTableProps): React.ReactElement {
    // State for tracking current hand and action
    const [currentStateIndex, setCurrentStateIndex] = useState(0);
    
    // Reset currentStateIndex when handInfo or handStates change
    useEffect(() => {
        setCurrentStateIndex(0);
    }, [handInfo.hand_id]);

    // Get current table state
    const currentTableState = handStates.length > 0 ? handStates[currentStateIndex] : null;

    function goToPreviousAction() {
        if (currentStateIndex > 0) {
            setCurrentStateIndex(currentStateIndex - 1);
        }
    }

    function goToNextAction() {
        if (currentStateIndex < handStates.length - 1) {
            setCurrentStateIndex(currentStateIndex + 1);
        }
    }
    
    function goToFirstAction() {
        setCurrentStateIndex(0);
    }
    
    function goToLastAction() {
        setCurrentStateIndex(handStates.length - 1);
    }

    return (
        <div className={styles.interactiveTableContainer}>
            <div>
                <h2 className="text-lg font-semibold text-center py-2">
                    Hand Visualization ID: {handInfo.hand_id}
                </h2>
            </div>

            {currentTableState ? (
                <Table handInfo={handInfo} handState={currentTableState} />
            ) : (
                <div className={styles.noDataMessage}>No hand data available</div>
            )}
            
            <div className={styles.navigationContainer}>
                <div className={styles.status}>
                    Hand {currentStateIndex + 1} / {handStates.length}
                </div>
                
                <div className={styles.controls}>
                    <button 
                        onClick={onPrevHand} 
                        disabled={!onPrevHand}
                        className={styles.controlButton}
                        title="Previous Hand"
                    >
                        ⏮️
                    </button>
                    <button 
                        onClick={goToFirstAction} 
                        disabled={currentStateIndex === 0}
                        className={styles.controlButton}
                        title="First Action"
                    >
                        ⏪
                    </button>
                    <button 
                        onClick={goToPreviousAction} 
                        disabled={currentStateIndex === 0}
                        className={styles.controlButton}
                        title="Previous Action"
                    >
                        ◀️
                    </button>
                    <button 
                        onClick={goToNextAction}
                        disabled={currentStateIndex === handStates.length - 1}
                        className={styles.controlButton}
                        title="Next Action"
                    >
                        ▶️
                    </button>
                    <button 
                        onClick={goToLastAction}
                        disabled={currentStateIndex === handStates.length - 1}
                        className={styles.controlButton}
                        title="Last Action"
                    >
                        ⏩
                    </button>
                    <button 
                        onClick={onNextHand}
                        disabled={!onNextHand}
                        className={styles.controlButton}
                        title="Next Hand"
                    >
                        ⏭️
                    </button>
                </div>
            </div>
        </div>
    );
}

export default InteractiveTable;