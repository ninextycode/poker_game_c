from fastapi import FastAPI, HTTPException, Depends
from fastapi.staticfiles import StaticFiles
from fastapi.middleware.cors import CORSMiddleware
from dataviewer.backend.pydantic_model import HandHistoryResponse, HandGroupsData
from dataviewer.backend.pydantic_model import HandStateBuilder, HandGroupsBuilder

import poker_database.schema as orm_schema
from poker_database.utils import get_session_dependency
import redis.asyncio
import sqlalchemy as sa
import json
import logging


logger = logging.getLogger('uvicorn.error')

redis_client = redis.asyncio.Redis(host="localhost", port=6379, db=0)

app = FastAPI()


@app.get("/")
async def read_root():
    return {"message": "Hello world"}


@app.get("/hand_groups/", response_model=HandGroupsData, operation_id="get_hand_groups")
async def return_hand_groups(session: sa.orm.Session = Depends(get_session_dependency)):
    hand_groups = session.scalars(sa.select(orm_schema.HandGroup)).unique().all()
    hand_ids = sorted(session.scalars(sa.select(orm_schema.Hand.hand_id)).all())
    logger.info("hand_groups", hand_groups)
    logger.info("hand_ids", hand_ids)
    return HandGroupsBuilder(hand_groups, hand_ids).build()


@app.get("/hands/{hand_id}/history", response_model=HandHistoryResponse, operation_id="get_hand_history")
async def return_hand_states(hand_id: int, session: sa.orm.Session = Depends(get_session_dependency)):
    # Check if states are cached in Redis
    use_caching = False
    cache_key = f"hand_states:{hand_id}"
    
    if use_caching:
        cached_history = await redis_client.get(cache_key)
    else:
        cached_history = None

    if cached_history is not None:
        history_json = json.loads(cached_history)
        history = HandHistoryResponse.model_validate(history_json)
    else:
        # If not cached, get states from DB
        history = get_hand_history_from_db(hand_id, session)
        # Convert Pydantic models to JSON-serializable dictionaries
        history_json = history.model_dump(mode="json")
        await redis_client.set(cache_key, json.dumps(history_json), ex=3600)

    return history


# Mount static frontend (React built files in dist)
# app.mount(
#     "/",
#     StaticFiles(directory="../frontend/dist", html=True),
#     name="frontend"
# )

# add CORS middleware for development environment with vite and React
app.add_middleware(
    CORSMiddleware,
    allow_origins=["http://localhost:5173"],
    allow_credentials=True,
    allow_methods=["*"],
    allow_headers=["*"],
)



def get_hand_history_from_db(hand_id: int, session: sa.orm.Session) -> HandHistoryResponse:
    hand = session.scalar(
        sa.select(orm_schema.Hand).where(orm_schema.Hand.hand_id == hand_id)
    )
    if not hand:
        raise HTTPException(status_code=404, detail="Hand not found")
    return HandStateBuilder(hand).build()

