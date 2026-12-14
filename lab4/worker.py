import json
import os
import sqlite3
import time

import pika

RABBITMQ_HOST = os.getenv("RABBITMQ_HOST", "localhost")
QUEUE_NAME = os.getenv("QUEUE_NAME", "text_tasks")
DB_PATH = os.getenv("DB_PATH", "data/tasks.db")


def get_db_connection():
    os.makedirs(os.path.dirname(DB_PATH) or ".", exist_ok=True)
    connection = sqlite3.connect(DB_PATH, timeout=30)
    return connection


def save_result(task_id, result):
    connection = get_db_connection()
    try:
        connection.execute(
            "UPDATE tasks SET status = ?, result = ?, error = NULL WHERE task_id = ?",
            ("completed", result, task_id),
        )
        connection.commit()
    finally:
        connection.close()


def process_message(channel, method, properties, body):
    try:
        message = json.loads(body)
        task_id = message["task_id"]
        text = message["text"]
        result = text.upper()
        save_result(task_id, result)
        print(f"Задача {task_id} обработана: {result}", flush=True)
        channel.basic_ack(delivery_tag=method.delivery_tag)
    except Exception as error:
        print(f"Ошибка обработки задачи: {error}", flush=True)
        channel.basic_nack(delivery_tag=method.delivery_tag, requeue=False)


def run_worker():
    while True:
        connection = None
        try:
            connection = pika.BlockingConnection(
                pika.ConnectionParameters(host=RABBITMQ_HOST, heartbeat=600)
            )
            channel = connection.channel()
            channel.queue_declare(queue=QUEUE_NAME, durable=True)
            channel.basic_qos(prefetch_count=1)
            channel.basic_consume(
                queue=QUEUE_NAME,
                on_message_callback=process_message,
                auto_ack=False,
            )
            print("Worker ожидает задачи", flush=True)
            channel.start_consuming()
        except KeyboardInterrupt:
            break
        except pika.exceptions.AMQPConnectionError as error:
            print(f"Нет соединения с RabbitMQ: {error}", flush=True)
            time.sleep(5)
        finally:
            if connection is not None and connection.is_open:
                connection.close()


if __name__ == "__main__":
    run_worker()
