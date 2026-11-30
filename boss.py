from Queue_Client import QueueClient
from task import Task


class Boss(QueueClient):
    def run(self, n_tasks: int = 10, size: int | None = None) -> None:
        for i in range(n_tasks):
            task = Task(identifier=i, size=size)
            self.task_queue.put(task)
            print(f"Tâche {task.identifier} (taille {task.size}) envoyée")

        for _ in range(n_tasks):
            result = self.result_queue.get()
            print(f"Tâche {result.identifier} terminée en {result.time:.4f}s")


if __name__ == "__main__":
    boss = Boss()
    boss.run(n_tasks=10)
