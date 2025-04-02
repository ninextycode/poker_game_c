import os


sqlalchemy_url = os.getenv("SQLALCHEMY_URL", None)

if sqlalchemy_url is None:
    secrets_dir = os.getenv("SECRETS_DIR", "./secrets")
    username = open(os.path.join(secrets_dir, "postgres/user.txt")).read()
    password = open(os.path.join(secrets_dir, "postgres/password.txt")).read()
    database = open(os.path.join(secrets_dir, "postgres/database.txt")).read()

    postgres_host = os.getenv("POSTGRES_HOST", "0.0.0.0")

    driver = "postgresql+psycopg"
    sqlalchemy_url = f"{driver}://{username}:{password}@{postgres_host}/{database}"