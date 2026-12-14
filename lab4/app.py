import json
import os
import sqlite3
import uuid

import pika
from flask import Flask, jsonify, request

app = Flask(__name__)

RABBITMQ_HOST = os.getenv("RABBITMQ_HOST", "localhost")
QUEUE_NAME = os.getenv("QUEUE_NAME", "text_tasks")
DB_PATH = os.getenv("DB_PATH", "data/tasks.db")


def get_db_connection():
    os.makedirs(os.path.dirname(DB_PATH) or ".", exist_ok=True)
    connection = sqlite3.connect(DB_PATH, timeout=30)
    connection.row_factory = sqlite3.Row
    return connection


def initialize_database():
    connection = get_db_connection()
    try:
        connection.execute("PRAGMA journal_mode=WAL")
        connection.execute(
            "CREATE TABLE IF NOT EXISTS tasks ("
            "task_id TEXT PRIMARY KEY, "
            "status TEXT NOT NULL, "
            "result TEXT, "
            "error TEXT)"
        )
        connection.commit()
    finally:
        connection.close()


def save_task(task_id):
    connection = get_db_connection()
    try:
        connection.execute(
            "INSERT INTO tasks (task_id, status) VALUES (?, ?)",
            (task_id, "pending"),
        )
        connection.commit()
    finally:
        connection.close()


def update_task(task_id, status, result=None, error=None):
    connection = get_db_connection()
    try:
        connection.execute(
            "UPDATE tasks SET status = ?, result = ?, error = ? WHERE task_id = ?",
            (status, result, error, task_id),
        )
        connection.commit()
    finally:
        connection.close()


def find_task(task_id):
    connection = get_db_connection()
    try:
        row = connection.execute(
            "SELECT task_id, status, result, error FROM tasks WHERE task_id = ?",
            (task_id,),
        ).fetchone()
        return dict(row) if row else None
    finally:
        connection.close()


def publish_task(task_id, text):
    connection = pika.BlockingConnection(
        pika.ConnectionParameters(host=RABBITMQ_HOST, heartbeat=600)
    )
    try:
        channel = connection.channel()
        channel.queue_declare(queue=QUEUE_NAME, durable=True)
        channel.confirm_delivery()
        channel.basic_publish(
            exchange="",
            routing_key=QUEUE_NAME,
            body=json.dumps({"task_id": task_id, "text": text}),
            properties=pika.BasicProperties(
                delivery_mode=2,
                content_type="application/json",
            ),
        )
    finally:
        connection.close()


@app.get("/health")
def health():
    return jsonify({"status": "ok"})


@app.post("/process")
def process_text():
    payload = request.get_json(silent=True) or {}
    text = payload.get("text")

    if not isinstance(text, str) or not text.strip():
        return jsonify({"error": "Поле 'text' должно содержать непустую строку"}), 400

    task_id = str(uuid.uuid4())
    save_task(task_id)

    try:
        publish_task(task_id, text)
    except Exception as error:
        update_task(task_id, "failed", error=str(error))
        return jsonify({"task_id": task_id, "status": "failed", "error": "Не удалось отправить задачу в очередь"}), 503

    return jsonify({"task_id": task_id, "status": "pending"}), 202


@app.get("/result/<task_id>")
def get_result(task_id):
    task = find_task(task_id)
    if task is None:
        return jsonify({"error": "Задача не найдена"}), 404
    return jsonify(task)


if __name__ == "__main__":
    initialize_database()
    app.run(host="0.0.0.0", port=5000)
