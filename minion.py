from Queue_Client import QueueClient


class Minion(QueueClient):
    def run(self) -> None:
        while True:
            task = self.task_queue.get()
            print(f"Résolution de la tâche {task.identifier} (taille {task.size})...")
            task.work()
            print(f"Tâche {task.identifier} résolue en {task.time:.4f}s")
            self.result_queue.put(task)


if __name__ == "__main__":
    minion = Minion()
    minion.run()
