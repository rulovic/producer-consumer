// Practice: bounded buffer with multiple producers and consumers.
//
// Goals:
// - Fixed-capacity queue (producer blocks when full)
// - Multiple producer threads, multiple consumer threads
// - Thread-safe via mutex + condition_variable(s)
// - Graceful shutdown (0.5s grace period) + processed/discarded item tracking

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <iostream>
#include <mutex>
#include <optional>
#include <queue>
#include <string>
#include <thread>
#include <vector>

// Showing bounded buffer implementation with condition variable
// WITHOUT CONDITION VARIABLE
// 1. Busy-Waiting (Wasted CPU Cycles)
// PRODUCER                           TIME
//  put(item)
//  acquire lock (FULL)    ─┐        0ms
//  release lock           │
//  sleep 10ms             ├────────── 10ms
//  acquire lock (FULL)    │
//  release lock           ├────────── 20ms
//  sleep 10ms             │
//  acquire lock (FULL)    │
//  release lock           ├────────── 30ms
//  sleep 10ms             │
//  acquire lock (OK!)     ├────────── 35ms
//  push + return          ─┘

const size_t BUFFER_CAPACITY = 10;
const auto GRACE_PERIOD = std::chrono::milliseconds(500);
const int PRODUCER_ITEMS = 20;

std::mutex log_mutex;
std::atomic<bool> shutdown_requested{false};
std::atomic<size_t> produced_count{0};
std::atomic<size_t> processed_count{0};
std::atomic<int> active_producers{0};

void signal_handler(int /*signal*/)
{
    shutdown_requested.store(true, std::memory_order_relaxed);
}

void log(const std::string& message)
{
    std::lock_guard<std::mutex> lock(log_mutex);
    std::cout << message << std::endl;
}

template<typename T>
class BoundedBuffer {
    public:
     BoundedBuffer(size_t capacity) : capacity(capacity) {}

     bool push(const T& item) {
       std::unique_lock<std::mutex> lock(mutex);
       notFull.wait(lock, [this]() { return queue.size() < capacity || closed; });
       if (closed) {
           return false;
       }
       queue.push(item);
       // Notify waiting consumers (we know that buffer already contains something)
       notEmpty.notify_one();
       return true;
    }

    std::optional<T> take_until(std::chrono::steady_clock::time_point deadline) {
        std::unique_lock<std::mutex> lock(mutex);

        if (closed) {
            if (std::chrono::steady_clock::now() >= deadline) {
                return std::nullopt;
            }
            bool ready = notEmpty.wait_until(lock, deadline, [this]() {
                return !queue.empty();
            });
            if (!ready || std::chrono::steady_clock::now() >= deadline) {
                return std::nullopt;
            }
        } else {
            notEmpty.wait(lock, [this]() { return !queue.empty() || closed; });
            if (queue.empty()) {
                return std::nullopt;
            }
        }

        T item = std::move(queue.front());
        queue.pop();
        // Notify waiting producers (we know that buffer has space)
        notFull.notify_one();
        return item;
    }

    void shutdown() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            closed = true;
        }
        notFull.notify_all();
        notEmpty.notify_all();
    }

    size_t size() const {
        std::lock_guard<std::mutex> lock(mutex);
        return queue.size();
    }

    private:
        std::queue<T> queue;
        size_t capacity;
        bool closed = false;
        mutable std::mutex mutex;
        std::condition_variable notFull;
        std::condition_variable notEmpty;
};

void producer(BoundedBuffer<int>& buffer, int id, int items) {
    log("Producer " + std::to_string(id) + " started");
    for (int i = 0; i < items; i++) {
        if (shutdown_requested.load(std::memory_order_relaxed)) {
            break;
        }
        if (!buffer.push(i)) {
            break;
        }
        produced_count.fetch_add(1, std::memory_order_relaxed);
        log("Producer " + std::to_string(id) + " pushed " + std::to_string(i));
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    log("Producer " + std::to_string(id) + " stopped");
    active_producers.fetch_sub(1, std::memory_order_release);
}

void consumer(BoundedBuffer<int>& buffer, int id,
              std::atomic<std::chrono::steady_clock::time_point>& deadline) {
    log("Consumer " + std::to_string(id) + " started");
    while (true) {
        auto item = buffer.take_until(deadline.load(std::memory_order_acquire));
        if (!item.has_value()) {
            break;
        }
        log("Consumer " + std::to_string(id) + " took " + std::to_string(*item));
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        processed_count.fetch_add(1, std::memory_order_relaxed);
    }
    log("Consumer " + std::to_string(id) + " stopped");
}

int main()
{
    std::signal(SIGINT, signal_handler);
    std::signal(SIGTERM, signal_handler);

    std::vector<std::thread> producers;
    std::vector<std::thread> consumers;

    // Declare buffer with capacity of 10
    BoundedBuffer<int> buffer(BUFFER_CAPACITY);

    // Deadline stays at max until shutdown is triggered
    std::atomic<std::chrono::steady_clock::time_point> deadline{
        std::chrono::steady_clock::time_point::max()
    };

    active_producers.store(2, std::memory_order_release);
    // Adding producer and consumer threads
    producers.push_back(std::thread(producer, std::ref(buffer), 1, PRODUCER_ITEMS));
    consumers.push_back(std::thread(consumer, std::ref(buffer), 1, std::ref(deadline)));
    producers.push_back(std::thread(producer, std::ref(buffer), 2, PRODUCER_ITEMS));
    consumers.push_back(std::thread(consumer, std::ref(buffer), 2, std::ref(deadline)));

    // Wait until either all producers finish naturally OR Ctrl+C is pressed
    while (active_producers.load(std::memory_order_acquire) > 0 &&
           !shutdown_requested.load(std::memory_order_relaxed)) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    if (shutdown_requested.load(std::memory_order_relaxed)) {
        log("Shutdown signal received! Starting 0.5s grace period...");
    } else {
        log("Producers finished. Draining buffer (0.5s grace period)...");
    }

    deadline.store(std::chrono::steady_clock::now() + GRACE_PERIOD,
                   std::memory_order_release);
    buffer.shutdown();

    for (auto& p : producers) {
        p.join();
    }
    for (auto& c : consumers) {
        c.join();
    }

    size_t discarded_count = buffer.size();

    log("Done!");
    log("Summary -> Produced: " + std::to_string(produced_count.load()) +
        " | Processed: " + std::to_string(processed_count.load()) +
        " | Discarded: " + std::to_string(discarded_count));

    return 0;
}