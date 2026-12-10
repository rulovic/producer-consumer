# C++ Threading Practice: Producer-Consumer Examples

Educational C++ examples demonstrating the **Producer-Consumer** pattern with `std::condition_variable`, `std::mutex`, and `std::thread`.

Each example is a separate executable so you can build and run them independently.

## Project layout

```
producer-consumer/
├── CMakeLists.txt
├── examples/
│   ├── condition_variable/main.cpp     # single producer, single consumer
│   ├── bounded_buffer/main.cpp         # bounded queue, multiple producers/consumers
│   └── buffer_with_shutdown/main.cpp   # bounded queue with graceful shutdown & grace period
└── tests/
    └── test_shutdown.zsh               # automated SIGINT shutdown & item accounting test
```

## Examples

### 1. `condition_variable`

A minimal producer-consumer setup:

- One **producer** pushes numbers 1–10 into a shared queue
- One **consumer** waits for data and processes it safely
- A single `std::condition_variable` avoids busy-waiting

**Key components:** `std::queue`, `std::mutex`, `std::condition_variable`, `std::unique_lock`

### 2. `bounded_buffer`

A fixed-capacity buffer with multiple threads:

- `BoundedBuffer<T>` template class with a max queue size
- Two **producers** and two **consumers**
- Producers block when the buffer is full (`notFull`)
- Consumers block when the buffer is empty (`notEmpty`)
- Items are encoded as `producer_id * 100 + index` so output is easy to trace

**Key components:** two condition variables (`notFull`, `notEmpty`), predicate-based `wait()`, synchronized logging via a dedicated `log_mutex`

### 3. `buffer_with_shutdown`

Extends `bounded_buffer` with signal handling and bounded-time draining:

- **Setup:** A `BoundedBuffer<int>` (capacity **10**) shared by **2 producers** (20 items each, `10ms` interval) and **2 consumers** (`20ms` processing time)
- **Shutdown trigger:** Catches `SIGINT` (Ctrl+C) or `SIGTERM` safely using `std::atomic<bool>`, immediately stopping producers and unblocking waiting threads
- **Grace period:** Gives consumers a **0.5-second (`500ms`) grace period** (`wait_until`) to drain remaining items in the buffer before exiting
- **Accounting:** Tracks and prints exact counts of **produced**, **processed**, and **discarded** items at exit (`Produced == Processed + Discarded`)

**Key components:** `std::atomic`, `std::optional`, `std::csignal`, `condition_variable::wait_until()`

## Build & Run

### Prerequisites

- C++17 or later
- CMake (3.13+ recommended)
- A compiler with threading support (Clang++, g++, MSVC)
- `zsh` (for running the automated shutdown test on macOS/Linux)

### Standard Build

Configure and compile all examples into the `build/` directory:

```zsh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

Run any of the executables:

```zsh
./build/condition_variable     # example 1
./build/bounded_buffer         # example 2
./build/buffer_with_shutdown   # example 3 (press Ctrl+C to test graceful shutdown)
```

### Automated Shutdown Testing (`CTest` & `zsh`)

Make the test script executable once:

```zsh
chmod +x tests/test_shutdown.zsh
```

Run the automated `SIGINT` test suite via `ctest` (verifies clean exit and `Produced == Processed + Discarded` accounting):

```zsh
ctest --test-dir build --output-on-failure --verbose
```

Or run the `zsh` test script directly against any compiled binary:

```zsh
./tests/test_shutdown.zsh ./build/buffer_with_shutdown
```

### Building with Sanitizers (Clang / GCC)

Use separate build directories (`build-tsan` and `build-asan`) with `-DCMAKE_BUILD_TYPE=Debug` so sanitizer reports include exact line numbers.

#### 1. ThreadSanitizer (`tsan`) — Detect Data Races & Deadlocks

```zsh
cmake -S . -B build-tsan -DCMAKE_BUILD_TYPE=Debug -DSANITIZER=tsan
cmake --build build-tsan -j
ctest --test-dir build-tsan --output-on-failure --verbose
```

#### 2. Address & UndefinedBehavior Sanitizer (`asan`) — Detect Memory & UB Bugs

```zsh
cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DSANITIZER=asan
cmake --build build-asan -j
ctest --test-dir build-asan --output-on-failure --verbose
```

#### 3. Run Repeated Stress Loops (Optional)

To catch rare thread interleavings, run the TSan test suite repeatedly:

```zsh
for i in {1..50}; do
    ctest --test-dir build-tsan --output-on-failure > /dev/null || { echo "Failed on run $i"; exit 1; }
done
echo "All 50 TSan runs passed!"
```

> **Note:** ThreadSanitizer and AddressSanitizer are mutually exclusive and cannot be enabled in the same build.

## Notes

### Why must the mutex be locked before `cv.wait()`?

In the `condition_variable` example, the consumer uses:

```cpp
std::unique_lock<std::mutex> lock(buffer_mutex);
cv.wait(lock, [] { return !bufferQueue.empty(); });
```

What happens during `cv.wait()`:

1. The lock is already held when you enter `wait()`
2. `cv.wait()` atomically releases the lock and puts the thread to sleep
3. When another thread calls `cv.notify_one()`, this thread wakes up
4. It re-acquires the lock before exiting `wait()`
5. It then checks the predicate (`!bufferQueue.empty()`)

This cycle prevents a race between checking the queue and going to sleep.

### Why is console output synchronized in `bounded_buffer`?

`std::cout` is not thread-safe. Without a logging mutex, lines from different threads can interleave and produce garbled output. That is a display issue, not a buffer bug — the `BoundedBuffer` synchronization remains correct either way.
