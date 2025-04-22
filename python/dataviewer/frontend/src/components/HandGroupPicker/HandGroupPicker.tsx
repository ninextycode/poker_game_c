import React, { useEffect, useState } from "react";
import styles from "./HandGroupPicker.module.css";
import { HandGroupsData, HandGroup, getHandGroups } from 'src/client/index'


const allIdsName = "All IDs";



function fetchHandGroupsFromServer(
    onDataFetched: (data: any) => void,
    onError?: (error: string) => void
) {    
    getHandGroups()
        .then(function(response) {
            if (response.error) {
                throw new Error('Error fetching hand groups');
            }
            onDataFetched(response.data);
        })
        .catch(function(error) {
            onError?.('Error fetching hand groups: ' + (error.message || 'Unknown error'));
        });
}


interface HandGroupViewerProps {
    groupData: HandGroupsData
    onHandSelected: (id: number) => void
    onGroupSelected: (group: HandGroup | null) => void,
}

function HandGroupViewer({ groupData, onHandSelected, onGroupSelected }: HandGroupViewerProps): React.ReactElement {
    const allHandIds = groupData.all_hand_ids
    const groups = groupData.groups

    const [selectedGroup, setSelectedGroup] = useState<string>(allIdsName);
    const [selectedHandId, setSelectedHandId] = useState<number | undefined>(allHandIds[0]);
    

    // Determine which IDs to display based on selected group
    const displayedIds = (
        selectedGroup === allIdsName
        ? allHandIds 
        : groups.find(g => g.name === selectedGroup)!.hand_ids
    );

    function onHandIdClicked(id: number) {
        setSelectedHandId(id)
        onHandSelected(id)
    }

    function onGroupIdClicked(group: HandGroup) {
        setSelectedGroup(group.name)
        onGroupSelected(group)
    }
    
    return (
        <div className={styles.container}>
            {/* Groups column */}
            <div className={styles.column}>
                {groups.map((group) => (
                    <div
                        key={group.name}
                        className={`${styles.groupItem} ${selectedGroup === group.name ? styles.selected : ""}`}
                        onClick={() => onGroupIdClicked(group)}
                    >
                        {group.name}
                    </div>
                ))}
                <div
                    className={`${styles.groupItem} ${selectedGroup === allIdsName ? styles.selected : ""}`}
                    onClick={() => {setSelectedGroup(allIdsName); onGroupSelected(null)} }
                >
                    { allIdsName }
                </div>
            </div>

            {/* IDs column */}
            <div 
                className={styles.column}
            >
                {displayedIds.map((id) => (
                    <div
                        key={id}
                        className={`${styles.idItem} ${selectedHandId === id ? styles.selected : ""}`}
                        onClick={() => onHandIdClicked(id)}
                    >
                        {id}
                    </div>
                ))}
                {displayedIds.length === 0 && (
                    <div style={{ padding: "10px", color: "#999" }}>No IDs to display</div>
                )}
            </div>
        </div>
    );
}


interface HandGroupPickerProps {
    onHandRequested: (hand_id: number, group?: HandGroup) => void
    onError?: (message: string) => void
}

function HandGroupPicker({ onHandRequested, onError }: HandGroupPickerProps): React.ReactElement {
    const [handGroupData, setHandGroupData] = useState<HandGroupsData>({all_hand_ids: [], groups: []});
    const [group, setGroupData] = useState<HandGroup | null>(null);
    const [handId, setHandId] = useState<number | null>(null);
    const [reloadKey, setReloadKey] = useState(0);

    function handleError(errorMessage: string) {
        console.log(errorMessage);
        onError?.(errorMessage)
    }

    function handleReload() {
        setReloadKey(k => k + 1);
    };
      
    useEffect(
        () => {
            fetchHandGroupsFromServer(
                setHandGroupData, handleError
            )
        }, [reloadKey]
    )

    return (
        <div className="flex flex-col gap-4 p-4">
            <HandGroupViewer
                groupData={handGroupData}
                onHandSelected={setHandId}
                onGroupSelected={setGroupData}
            />
            <div className="flex justify-between mt-4">
            <button
                onClick={handleReload}
                className="bg-blue-500 hover:bg-blue-600 text-white px-4 py-2 rounded-md transition-colors"
            >
                Reload Groups
            </button>
            <button
                onClick={() => handId && onHandRequested(handId, (group ? group : undefined))}
                disabled={handId === null}
                className={`px-4 py-2 rounded-md transition-colors ${
                handId === null 
                ? "bg-gray-300 text-gray-500 cursor-not-allowed" 
                : "bg-green-500 hover:bg-green-600 text-white"
                }`}
            >
                Load Hand
            </button>
            </div>
        </div>
    );
}

export default HandGroupPicker;
