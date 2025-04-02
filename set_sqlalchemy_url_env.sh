#! /bin/bash

DRIVER="postgresql+psycopg"
DBUSER=$(cat secrets/postgres/user.txt | head -n1)
PASSWORD=$(cat secrets/postgres/password.txt | head -n1)
DBNAME=$(cat secrets/postgres/database.txt | head -n1)
export SQLALCHEMY_URL="${DRIVER}://${DBUSER}:${PASSWORD}@0.0.0.0/${DBNAME}"
echo "export SQLALCHEMY_URL=${SQLALCHEMY_URL}"


