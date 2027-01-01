import hashlib
import hmac
import json
import os

import psycopg
from fastapi import FastAPI, HTTPException, Request

SECRET = os.environ["WEBHOOK_SECRET"].encode()
DB = "dbname=minici"

app = FastAPI()


def signature_ok(body, header):
    """Check that the sender knows our secret."""
    expected = "sha256=" + hmac.new(SECRET, body, hashlib.sha256).hexdigest()
    return hmac.compare_digest(expected.encode(), header.encode())


@app.post("/webhook")
async def webhook(request: Request):
    body = await request.body()
    if not signature_ok(body, request.headers.get("X-Hub-Signature-256", "")):
        raise HTTPException(status_code=401, detail="bad signature")

    event = json.loads(body)
    if request.headers.get("X-GitHub-Event") != "push" or event["deleted"]:
        return {"status": "ignored"}

    with psycopg.connect(DB) as db:
        row = db.execute(
            "INSERT INTO jobs (repo, commit_sha) VALUES (%s, %s) RETURNING id",
            (event["repository"]["clone_url"], event["after"]),
        ).fetchone()
    return {"status": "queued", "job": row[0]}


@app.get("/jobs")
def list_jobs():
    with psycopg.connect(DB) as db:
        rows = db.execute(
            "SELECT id, commit_sha, status FROM jobs ORDER BY id DESC LIMIT 20"
        ).fetchall()
    return [{"id": r[0], "commit": r[1][:7], "status": r[2]} for r in rows]