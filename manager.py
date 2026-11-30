from multiprocessing.managers import BaseManager
from queue import Queue


class QueueManager(BaseManager):
    pass


class QueueClient:
    def __init__(self):
        QueueManager.register("get_task_queue")
        QueueManager.register("get_result_queue")
        m = QueueManager(address=("localhost", 50000), authkey=b"abracadabra")
        m.connect()
        self.task_queue = m.get_task_queue()
        self.result_queue = m.get_result_queue()


if __name__ == "__main__":
    task_queue = Queue()
    result_queue = Queue()
    QueueManager.register("get_task_queue", callable=lambda: task_queue)
    QueueManager.register("get_result_queue", callable=lambda: result_queue)

    m = QueueManager(address=("", 50000), authkey=b"abracadabra")
    s = m.get_server()
    s.serve_forever()
