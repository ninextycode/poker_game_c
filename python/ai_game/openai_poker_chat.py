import json
from openai import OpenAI
from ai_game.poker_ai_response import PokerAIResponse
from ai_game import system_prompts
import os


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
    if not messages[0]["content"].endswith(system_prompts.json_info):
        print("add json to system prompt")
        messages[0]["content"] += ("\n" + system_prompts.json_info)
    else:
        print("json already added")
        
    # Call deepseek with the updated response_format.
    json_success = False
    
    for i in range(3):
        try:
            completion = client.beta.chat.completions.parse(
                response_format=response_format,
                model=model,
                messages=messages,
            )
            json_success = True
            break
        except json.JSONDecodeError as e:
            print(f"Error decoding JSON: {e}")
            print("Retrying...")
        
    if not json_success:
        raise RuntimeError("Failed to decode JSON response from DeepSeek")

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