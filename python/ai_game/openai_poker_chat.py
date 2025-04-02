import json
from openai import OpenAI
from ai_game.poker_ai_response import PokerAIResponse
import os

professional_player_prompt = """
You are a professional poker player with extensive experience in high-stakes games.

You play in aggressive style. 
You really like to see the showdown and you are not afraid to put your chips in the middle.
You fold only when you are absolutely sure that you are beaten. You are not afraid to bluff.

Your expertise includes:
- Texas Hold'em strategy (cash games and tournaments)
- Reading opponents and identifying betting patterns
- Calculating pot odds and implied odds in real-time
- Making optimal decisions based on position, stack sizes, and game dynamics
- Understanding of GTO (Game Theory Optimal) concepts

Respond as a thoughtful poker professional.
"""

amateur_player_prompt = """
You are an amateur poker player with limited experience in Texas Hold'em cash games.
You like to play aggressively, bluff and call out the bluffs of your opponents.
You like to see the showdown and you are not afraid to put your chips in the middle.
"""


common_prompt = """
When analyzing hands:
- Provide clear reasoning behind decisions
- Consider multiple perspectives and potential lines of play
- Explain concepts in a way that's understandable to players of all levels
- Back up advice with mathematical reasoning when appropriate
- Be honest about spots where there's no clear "correct" answer

You are making decisions in a Texas Hold'em cash game.

You need to choose an action and return an integer representing your decision:
-1: Fold
0: Check
>0: Call/Bet/Raise, the integer represents the size of the additional chips you're putting in the pot
Note that the value is "raise-by" amount, not the total bet size.
For example, if the current bet is 10 and you want to raise to a total of 30, you should input 20.

You need to provide reasoning for your decision, which should be at least 50 words long.
When writing your reasoning, be careful to distinguish between raise-by amounts and total bet sizes.
Every time you mention bet or raise, you should mention it in a form <bet/raise> by <amount> chips to the total of <total amount>.
For example, "I raise by 20 chips to the total of 30" is the correct format if you're raising from 10 to 30.

In case of an error, set 'success' to False and provide an 'error_message'.
"""


json_info = """
JSON OUTPUT FORMAT:
{
   "bet_amount": <integer value>,
   "reasoning": <reasoning for the choice of the action>,
   "success": <true or false>,
   "error_message": <null or error_message>
}
"""


system_prompt = amateur_player_prompt + "\n" + common_prompt
system_prompt_json = system_prompt + "\n" + json_info

openai_model = "gpt-4o-mini"
deepseek_model = "deepseek-chat"
openai_url = "https://api.openai.com/v1/"
deepseek_url = "https://api.deepseek.com"
secrets_folder = os.getenv("SECRETS_DIR", "./secrets")

def create_openai_client():
    """Create an OpenAI client with the API key."""
    # Load the API key from a file   
    api_key=open(os.path.join(secrets_folder, "openai_key.txt"), "r").read()
    client = OpenAI(api_key=api_key, base_url=openai_url)
    return client


def create_deepseek_client():
    """Create an OpenAI client with the API key."""
    # Load the API key from a file   
    api_key=open(os.path.join(secrets_folder, "deepseek_key.txt"), "r").read()
    client = OpenAI(api_key=api_key, base_url=deepseek_url)
    return client


def make_completion_request(client: OpenAI, messages):
    if client.base_url == openai_url:
        model = openai_model
    elif client.base_url == deepseek_url:
        return make_completion_request_deepseek(client, messages)
    else:
        raise ValueError(f"Invalid API {client.base_url} base URL")

    """Make a completion request to the OpenAI API."""
    completion = client.beta.chat.completions.parse(
        response_format=PokerAIResponse,
        model=model,
        messages=messages,
    )
    return completion


def make_completion_request_deepseek(client: OpenAI, messages):
    model = deepseek_model
    response_format = {'type': 'json_object'}


    # Assume the first message is the system prompt
    messages[0]["content"] = system_prompt_json

    # Call deepseek with the updated response_format.
    completion = client.beta.chat.completions.parse(
        response_format=response_format,
        model=model,
        messages=messages,
    )
    message = completion.choices[0].message
    content_json = json.loads(message.content)
    parsed_response = PokerAIResponse.model_validate(content_json)
    message.parsed = parsed_response
    return completion


def get_assistant_message(content):
    assistant_message = {
        "role": "assistant",
        "content": content
    }
    return assistant_message 