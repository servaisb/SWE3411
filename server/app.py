
import os
from datetime import datetime, timezone

import mysql.connector
from dotenv import load_dotenv
from flask import Flask, request, jsonify
from mysql.connector import IntegrityError, Error

load_dotenv()

app = Flask(__name__)

DB_CONFIG = {
    "host": os.getenv("DB_HOST", "127.0.0.1"),
    "port": int(os.getenv("DB_PORT", "3306")),
    "user": os.getenv("DB_USER", "quicknotes_api"),
    "password": os.getenv("DB_PASSWORD", ""),
    "database": os.getenv("DB_NAME", "quicknotes_server"),
}


def get_db():
    connection = mysql.connector.connect(**DB_CONFIG)
    cursor = connection.cursor()
    cursor.execute("SET time_zone = '+00:00'")
    cursor.close()
    return connection


def parse_timestamp(value):
    if not isinstance(value, str):
        raise ValueError("Timestamp must be a string")

    parsed = datetime.fromisoformat(value.replace("Z", "+00:00"))

    if parsed.tzinfo is None:
        raise ValueError("Timestamp must include a timezone")

    return parsed.astimezone(timezone.utc).replace(tzinfo=None)


@app.get("/api/health")
def health():
    try:
        connection = get_db()
        connection.close()
        return jsonify({
            "success": True,
            "status": "online",
            "database": "connected"
        }), 200
    except Error:
        return jsonify({
            "success": False,
            "status": "unavailable",
            "database": "disconnected"
        }), 503


@app.post("/api/notes/sync")
def sync_note():
    data = request.get_json(silent=True)

    if not isinstance(data, dict):
        return jsonify({"error": "A JSON object is required"}), 400

    required = [
        "change_id",
        "note_id",
        "content",
        "created_at",
        "updated_at"
    ]

    if any(field not in data for field in required):
        return jsonify({"error": "Missing required fields"}), 400

    change_id = data["change_id"]
    note_id = data["note_id"]
    content = data["content"]

    if not all(isinstance(v, str) and v.strip()
               for v in [change_id, note_id, content]):
        return jsonify({"error": "IDs and content must be nonempty strings"}), 400

    if len(change_id) > 64 or len(note_id) > 255:
        return jsonify({"error": "ID exceeds maximum length"}), 400

    if len(content.encode("utf-8")) > 60000:
        return jsonify({"error": "Note content is too large"}), 413

    try:
        created_at = parse_timestamp(data["created_at"])
        updated_at = parse_timestamp(data["updated_at"])

        if updated_at < created_at:
            return jsonify({
                "error": "updated_at cannot precede created_at"
            }), 400

    except (ValueError, TypeError):
        return jsonify({"error": "Invalid timestamp format"}), 400

    connection = None

    try:
        connection = get_db()
        cursor = connection.cursor(dictionary=True)

        # Make repeated requests safe using change_id as an idempotency key.
        cursor.execute(
            """
            SELECT change_id, note_id, content,
                   client_created_at, client_updated_at,
                   server_received_at
            FROM synced_notes
            WHERE change_id = %s
            """,
            (change_id,)
        )

        existing = cursor.fetchone()

        if existing:
            same_payload = (
                existing["note_id"] == note_id
                and existing["content"] == content
                and existing["client_created_at"] == created_at
                and existing["client_updated_at"] == updated_at
            )

            if not same_payload:
                connection.rollback()
                return jsonify({
                    "success": False,
                    "error": "change_id already exists with different data"
                }), 409

            receipt = existing["server_received_at"]

            connection.rollback()
            return jsonify({
                "success": True,
                "status": "ALREADY_SYNCED",
                "change_id": change_id,
                "server_received_at": receipt.isoformat(timespec="milliseconds")
                    + "Z"
            }), 200

        cursor.execute(
            """
            INSERT INTO synced_notes (
                change_id,
                note_id,
                content,
                client_created_at,
                client_updated_at
            )
            VALUES (%s, %s, %s, %s, %s)
            """,
            (change_id, note_id, content, created_at, updated_at)
        )

        cursor.execute(
            """
            SELECT server_received_at
            FROM synced_notes
            WHERE change_id = %s
            """,
            (change_id,)
        )

        receipt = cursor.fetchone()["server_received_at"]

        connection.commit()

        return jsonify({
            "success": True,
            "status": "SYNCED",
            "change_id": change_id,
            "server_received_at": receipt.isoformat(timespec="milliseconds")
                + "Z"
        }), 201

    except Error:
        if connection:
            connection.rollback()

        app.logger.exception("Database operation failed")

        return jsonify({
            "success": False,
            "error": "Database operation failed"
        }), 500

    finally:
        if connection:
            connection.close()


if __name__ == "__main__":
    app.run(host="127.0.0.1", port=5000, debug=False)
