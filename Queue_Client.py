from multiprocessing.managers import BaseManager


class QueueManager(BaseManager):
    pass


QueueManager.register("get_task_queue")
QueueManager.register("get_result_queue")


class QueueClient:
    def __init__(self):
        m = QueueManager(address=("localhost", 50000), authkey=b"abracadabra")
        m.connect()
        self.task_queue = m.get_task_queue()
        self.result_queue = m.get_result_queue()
