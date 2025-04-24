import sqlalchemy as sa
from poker_database import config


_engine: sa.engine.Engine = None

def get_sqlalchemy_engine():
    global _engine
    if _engine is None:
        _engine = sa.create_engine(
            config.sqlalchemy_url,
            pool_timeout=None,
            isolation_level="READ COMMITTED"
        )
    return _engine


SessionLocal = sa.orm.sessionmaker(
    bind=get_sqlalchemy_engine()
)


def get_session_dependency():
    db = SessionLocal()
    try:
        yield db
    finally:
        db.close()


def get_session():
    global _engine
    if _engine is None:
        init_sqlalchemy_engine()
    return sa.orm.Session(_engine, expire_on_commit=False)