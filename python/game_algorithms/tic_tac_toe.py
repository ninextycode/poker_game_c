import numpy as np
import numpy.typing as npt


class TicTacToeState:
    def __init__(self, board=None, current_player=0):
        # Board is represented as a list of 9 elements (0-8 positions)
        # None: empty, 0: first player (cross), 1: second player (circle)
        self.board = board if board is not None else [None] * 9
        self.current_player = current_player
        
        # Calculate terminal state and utility in constructor
        self._utility = self._calculate_utility()
        self._is_terminal = self._utility is not None

    def _calculate_utility(self) -> tuple[int, int]:
        # Check for win
        win_patterns = [
            # Rows
            (0, 1, 2), (3, 4, 5), (6, 7, 8),
            # Columns
            (0, 3, 6), (1, 4, 7), (2, 5, 8),
            # Diagonals
            (0, 4, 8), (2, 4, 6)
        ]
        
        for pattern in win_patterns:
            values = [self.board[i] for i in pattern]
            if values[0] is not None and values[0] == values[1] == values[2]:
                # Return (1, -1) if player 0 wins, (-1, 1) if player 1 wins
                return (1, -1) if values[0] == 0 else (-1, 1)
        
        # Draw check: if no empty cells, it's a draw
        if None not in self.board:
            return (0, 0)
        
        # Game is not terminal
        return None

    def get_available_actions(self) -> list[int]:
        """Return list of available positions (0-8) that are empty"""
        return [i for i, cell in enumerate(self.board) if cell is None]

    def get_state_sting_repr(self) -> str:
        """Return string representation of the board"""
        rows = []
        for i in range(0, 9, 3):
            row = []
            for j in range(3):
                cell = self.board[i+j]
                if cell is None:
                    row.append('.')
                elif cell == 0:
                    row.append('x')
                else:
                    row.append('o')
            rows.append(' '.join(row))
        return '\n'.join(rows)
    
    def get_state_numpy_repr(self) -> npt.NDArray[np.int64]:
        """Return 3x3 numpy array with values 0 for player 0, 1 for player 1, -1 for empty"""
        board_array = np.zeros((3, 3), dtype=np.int64)
        for i in range(9):
            row, col = i // 3, i % 3
            if self.board[i] is None:
                board_array[row, col] = -1
            else:
                board_array[row, col] = self.board[i]
        return board_array

    def get_current_player(self) -> int:
        """Return the current player (0 or 1)"""
        return self.current_player

    def take_action_no_check(self, action_id: int) -> "TicTacToeState":
        """Create a new state by placing mark at specified position"""       
        # Create new board with the action applied
        new_board = self.board.copy()
        new_board[action_id] = self.current_player
        
        # Return new state with updated board and next player
        return TicTacToeState(new_board, 1 - self.current_player)

    def is_terminal(self):
        """Check if the game has ended (win or draw)"""
        return self._is_terminal

    def get_utility_for_terminal_no_check(self) -> tuple[int, int]:
        """Return the cached utility value"""
        return self._utility