import { useState } from 'react';
import styles from './HandViewer.module.css';
import { getHandHistory } from 'src/client/sdk.gen';
import InteractiveTable from 'src/components/InteractiveTable/InteractiveTable';
import HandGroupPicker from 'src/components/HandGroupPicker/HandGroupPicker'
import { HandGroup, HandHistoryResponse } from 'src/client/index'
import { Hand } from 'src/components/classes/Card';



function fetchHandDataFromServer(
    handId: number,
    onDataFetched: (data: any) => void,
    onError: (error: string) => void
) {
    if (!handId) {
        onError('Please enter a hand ID');
        return;
    }
    
    getHandHistory({ 
        path: { hand_id: handId}
    })
        .then(function(response) {
            if (response.error) {
                throw new Error('Error fetching hand history');
            }
            onDataFetched(response.data);
        })
        .catch(function(error) {
            onError('Error fetching data: ' + (error.message || 'Unknown error'));
        });
}



// Updated interface with optional onLoadingStateChange callback
interface HandIdInputFormProps {
    onHandRequested: (id: number) => void
}

function HandIdInputForm({ onHandRequested }: HandIdInputFormProps) {
    const [handId, setHandId] = useState<number>(476);
    
    function handleHandIdChange(e: React.ChangeEvent<HTMLInputElement>) {
        setHandId(parseInt(e.target.value, 10));
    }

    return (
        <div className="p-4 bg-gray-100 rounded-lg shadow-sm">
            <div>
                <div className="flex flex-col mb-2">
                    <label htmlFor="handId" className="mb-1 text-gray-700 font-medium">Hand ID:</label>
                    <input
                        id="handId"
                        type="text"
                        className="border rounded p-2 w-full"
                        value={handId}
                        onChange={handleHandIdChange}
                        placeholder="Enter hand ID"
                    />
                </div>
                <button 
                    onClick={() => onHandRequested(handId)} 
                    className="bg-blue-600 text-white px-4 py-2 rounded hover:bg-blue-700 transition-colors w-full"
                >
                    Fetch Data
                </button>
            </div>
        </div>
    );
}



function HandViewer() {
    const [handHistoryData, setHandHistoryData] = useState<HandHistoryResponse | null>(null);
    const [textareaContent, setTextareaContent] = useState<string>("");
    const [handGroup, setHandGroup] = useState<HandGroup | null>(null);
    const [handGroupIndex, setHandGroupIndex] = useState<number>(0);

    function onError(message: string) {
        setTextareaContent(message)
    }

    function onHandHistoryLoaded(response: HandHistoryResponse) {
        setHandHistoryData(response);
        const jsonString = JSON.stringify(response, null, 4);
        setTextareaContent(jsonString);
    }

    function onHandHistoryRequested(handId: number, handGroup?: HandGroup) {
        fetchHandDataFromServer(
            handId,
            onHandHistoryLoaded,
            onError 
        )
        
        if (handGroup) {
            setHandGroup(handGroup);
            const index = handGroup.hand_ids.indexOf(handId);
            setHandGroupIndex(index);
        } else {
            setHandGroup(null);
            setHandGroupIndex(-1);
        }
    }

    const onNextHand = handGroup && 0<= handGroupIndex && handGroupIndex < handGroup.hand_ids.length - 1 
        ? () => {
            setHandGroupIndex(handGroupIndex + 1);
            onHandHistoryRequested(handGroup.hand_ids[handGroupIndex + 1], handGroup);
        }
        : undefined;

    const onPrevHand = handGroup && handGroupIndex > 0
        ? () => {
            setHandGroupIndex(handGroupIndex - 1);
            onHandHistoryRequested(handGroup.hand_ids[handGroupIndex - 1], handGroup);
        } 
        : undefined;

    return (
        <div className="container mx-auto p-4">
            <h1 className="text-2xl font-bold mb-6 text-center">Data Viewer</h1>
            
            <div className="flex flex-col md:flex-row gap-6">
                {/* Left Panel - Smaller width */}
                <div className="md:w-1/4 flex flex-col gap-4">
                    {/* Hand ID Input Form at top */}
                    <HandIdInputForm 
                        onHandRequested={onHandHistoryRequested}
                    />
                    
                    {/* Hand Group Picker below */}
                    <div className="bg-gray-100 p-4 rounded-lg shadow-sm">
                        <h2 className="text-lg font-semibold mb-3">Hand Groups</h2>
                        <HandGroupPicker
                            onHandRequested={onHandHistoryRequested}
                            onError={onError}
                        />
                    </div>
                </div>
                
                {/* Right Panel - Larger width */}
                <div className="md:w-3/4 flex flex-col">
                    {/* Interactive Table (if data exists) */}
                    {handHistoryData && (
                        <div className="bg-white p-4 rounded-lg shadow-sm">
                            <div className="border rounded">
                                <InteractiveTable
                                    handInfo={handHistoryData.info}
                                    handStates={handHistoryData.states}
                                    onNextHand={onNextHand}
                                    onPrevHand={onPrevHand}
                                />
                            </div>
                        </div>
                    )}
                    
                    {/* Raw Response Textarea */}
                    <div className="bg-white p-4 rounded-lg shadow-sm">
                        <h2 className="text-lg font-semibold mb-3">Raw Response:</h2>
                        <textarea
                            className="w-full border rounded p-2 font-mono text-sm"
                            value={textareaContent}
                            readOnly
                            rows={20}
                            placeholder="JSON response will appear here..."
                        />
                    </div>
                </div>
            </div>
        </div>
    );
}

export default HandViewer;