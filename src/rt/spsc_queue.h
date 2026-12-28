#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <type_traits>
#include <utility>

namespace deep303 {

// Lock-free single-producer / single-consumer ring buffer with a fixed
// compile-time capacity. Push and pop are wait-free: each performs a bounded
// number of operations and never blocks, allocates, or throws.
//
// Threading contract: exactly one thread may call tryPush() and exactly one
// (other) thread may call tryPop(). Storage is embedded in the object, so no
// heap allocation occurs at any time. Head and tail indices live on separate
// cache lines to avoid false sharing between producer and consumer.
//
// One slot is kept empty to distinguish the full and empty states, so the
// usable capacity is exactly Capacity elements.
template <typename T, std::size_t Capacity>
class SpscQueue {
    static_assert(Capacity > 0);
    static_assert(std::is_default_constructible_v<T>);
    static_assert(std::is_move_constructible_v<T>);
    static_assert(std::is_move_assignable_v<T>);

public:
    using value_type = T;

    static constexpr std::size_t kCapacity = Capacity;
    static constexpr std::size_t kSlotCount = Capacity + 1;

    SpscQueue() = default;
    SpscQueue(const SpscQueue&) = delete;
    SpscQueue& operator=(const SpscQueue&) = delete;
    SpscQueue(SpscQueue&&) = delete;
    SpscQueue& operator=(SpscQueue&&) = delete;
    ~SpscQueue() = default;

    // Producer side. Returns false when the queue is full (value not stored).
    bool tryPush(const T& value) {
        const std::size_t head = head_.load(std::memory_order_relaxed);
        const std::size_t next = advance(head);
        if (next == tail_.load(std::memory_order_acquire)) {
            return false;
        }
        buffer_[head] = value;
        head_.store(next, std::memory_order_release);
        return true;
    }

    // Producer side. Returns false when the queue is full (value not stored).
    bool tryPush(T&& value) {
        const std::size_t head = head_.load(std::memory_order_relaxed);
        const std::size_t next = advance(head);
        if (next == tail_.load(std::memory_order_acquire)) {
            return false;
        }
        buffer_[head] = std::move(value);
        head_.store(next, std::memory_order_release);
        return true;
    }

    // Consumer side. Returns false when the queue is empty (out untouched).
    bool tryPop(T& out) {
        const std::size_t tail = tail_.load(std::memory_order_relaxed);
        if (tail == head_.load(std::memory_order_acquire)) {
            return false;
        }
        out = std::move(buffer_[tail]);
        tail_.store(advance(tail), std::memory_order_release);
        return true;
    }

    // Snapshot of the number of queued elements. Exact when observed from the
    // consumer thread for emptiness purposes; otherwise a momentary estimate.
    std::size_t sizeApprox() const noexcept {
        const std::size_t head = head_.load(std::memory_order_acquire);
        const std::size_t tail = tail_.load(std::memory_order_acquire);
        return (head >= tail) ? (head - tail) : (kSlotCount - tail + head);
    }

    bool empty() const noexcept {
        return sizeApprox() == 0;
    }

    bool full() const noexcept {
        return sizeApprox() == Capacity;
    }

    static constexpr std::size_t capacity() noexcept {
        return Capacity;
    }

private:
    static constexpr std::size_t advance(std::size_t index) noexcept {
        const std::size_t n = index + 1;
        return (n == kSlotCount) ? 0 : n;
    }

    alignas(64) std::atomic<std::size_t> head_{0};
    alignas(64) std::atomic<std::size_t> tail_{0};
    std::array<T, kSlotCount> buffer_{};
};

}  // namespace deep303
