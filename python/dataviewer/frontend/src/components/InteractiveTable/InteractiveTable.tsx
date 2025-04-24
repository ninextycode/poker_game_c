import React, { useState, useEffect } from 'react';
import Table from '../Table/Table';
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
        <div className="flex flex-col w-full bg-gray-50 rounded-lg shadow-md">
            <div>
                <h2 className="text-lg font-semibold text-center py-2">
                    Hand Visualization ID: {handInfo.hand_id}
                </h2>
            </div>

            {currentTableState ? (
                <Table
                    handInfo={handInfo} handState={currentTableState} 
                    finalState={currentStateIndex === (handStates.length - 1)}
                />
            ) : (
                <div className="p-8 text-center text-gray-500 bg-gray-100 m-4">No hand data available</div>
            )}
            
            <div className="flex items-center gap-6 p-3 px-4 border-t border-gray-200 bg-gray-100 justify-end">
                <div className="text-gray-700 flex items-center">
                    Hand {currentStateIndex + 1} / {handStates.length}
                </div>
                
                <div className="flex gap-1">
                    <button 
                        onClick={onPrevHand} 
                        disabled={!onPrevHand}
                        className="bg-white border border-gray-300 rounded p-1.5 px-3 cursor-pointer hover:bg-gray-200 disabled:opacity-50 disabled:cursor-not-allowed"
                        title="Previous Hand"
                    >
                        ⏮️
                    </button>
                    <button 
                        onClick={goToFirstAction} 
                        disabled={currentStateIndex === 0}
                        className="bg-white border border-gray-300 rounded p-1.5 px-3 cursor-pointer hover:bg-gray-200 disabled:opacity-50 disabled:cursor-not-allowed"
                        title="First Action"
                    >
                        ⏪
                    </button>
                    <button 
                        onClick={goToPreviousAction} 
                        disabled={currentStateIndex === 0}
                        className="bg-white border border-gray-300 rounded p-1.5 px-3 cursor-pointer hover:bg-gray-200 disabled:opacity-50 disabled:cursor-not-allowed"
                        title="Previous Action"
                    >
                        ◀️
                    </button>
                    <button 
                        onClick={goToNextAction}
                        disabled={currentStateIndex === handStates.length - 1}
                        className="bg-white border border-gray-300 rounded p-1.5 px-3 cursor-pointer hover:bg-gray-200 disabled:opacity-50 disabled:cursor-not-allowed"
                        title="Next Action"
                    >
                        ▶️
                    </button>
                    <button 
                        onClick={goToLastAction}
                        disabled={currentStateIndex === handStates.length - 1}
                        className="bg-white border border-gray-300 rounded p-1.5 px-3 cursor-pointer hover:bg-gray-200 disabled:opacity-50 disabled:cursor-not-allowed"
                        title="Last Action"
                    >
                        ⏩
                    </button>
                    <button 
                        onClick={onNextHand}
                        disabled={!onNextHand}
                        className="bg-white border border-gray-300 rounded p-1.5 px-3 cursor-pointer hover:bg-gray-200 disabled:opacity-50 disabled:cursor-not-allowed"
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