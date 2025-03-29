from typing import Optional
from pydantic import BaseModel, Field


class PokerAIResponse(BaseModel):
    """Represents a response from the AI for a poker decision."""
    
    bet_amount: int
    reasoning: str
    success: bool 
    error_message: Optional[str]


    
PokerAIResponse.json_schema = PokerAIResponse.model_json_schema()