#include <chrono>
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <thread>

class Event {
public:
    explicit Event(int id) : id(id) { }
    int id;
};

class Monitor {
public:
    bool provide(Event* event)
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (ready) return false;
        data = event;
        ready = true;
        std::cout << "Поставщик: отправлено событие " << event->id << std::endl;
        condition.notify_one();
        return true;
    }

    Event* consume()
    {
        std::unique_lock<std::mutex> lock(mutex);
        while (!ready) condition.wait(lock);
        Event* event = data;
        data = nullptr;
        ready = false;
        std::cout << "Потребитель: получено событие " << event->id << std::endl;
        return event;
    }

private:
    std::mutex mutex;
    std::condition_variable condition;
    bool ready = false;
    Event* data = nullptr;
};

void producer(Monitor& monitor)
{
    for (int i = 1;; ++i) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        Event* event = new Event(i);
        while (!monitor.provide(event))
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

void consumer(Monitor& monitor)
{
    while (true) {
        Event* event = monitor.consume();
        delete event;
    }
}

int main()
{
    Monitor monitor;
    std::thread p(producer, std::ref(monitor));
    std::thread c(consumer, std::ref(monitor));
    p.join();
    c.join();
}