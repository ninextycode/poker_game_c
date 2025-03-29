from ai_chat_player import AIChatPlayer
from openai_poker_chat import create_deepseek_client, create_openai_client
import game_model_py as gm


openai_client = create_openai_client()
deepseek_client = create_deepseek_client()

openai_player_1 = AIChatPlayer("OpenAI Player 1", openai_client)
openai_player_2 = AIChatPlayer("OpenAI Player 2", openai_client)

observer = gm.SimpleObserver()
observers = [observer]
    
stacks = [200, 200]
players = [openai_player_1, openai_player_2]

game = gm.SimplePokerGame(stacks, players, 5, 10, observers)

launch_signal = game.getLaunchGameSignal()
next_hand_signal = game.getNextHandSignal()

launch_signal()
next_hand_signal()

print(openai_player_1.recorder.hand_event_blocks)
print(openai_player_2.recorder.hand_event_blocks)