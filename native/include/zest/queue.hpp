// Fila sem travas para um produtor e um consumidor (interface <-> thread de áudio).
#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <memory>

namespace zest {

template <class T, std::size_t N>
class SpscQueue {
    static_assert((N & (N - 1)) == 0, "N precisa ser potência de 2");
public:
    bool push(const T& item) {
        const auto head = head_.load(std::memory_order_relaxed);
        if (head - tail_.load(std::memory_order_acquire) == N) return false;
        (*items_)[head & (N - 1)] = item;
        head_.store(head + 1, std::memory_order_release);
        return true;
    }
    bool pop(T& item) {
        const auto tail = tail_.load(std::memory_order_relaxed);
        if (tail == head_.load(std::memory_order_acquire)) return false;
        item = (*items_)[tail & (N - 1)];
        tail_.store(tail + 1, std::memory_order_release);
        return true;
    }
    bool empty() const { return head_.load(std::memory_order_acquire) == tail_.load(std::memory_order_acquire); }
    bool full() const {
        return head_.load(std::memory_order_relaxed) - tail_.load(std::memory_order_acquire) == N;
    }
    /** Menos de duas vagas. */
    bool nearlyFull() const {
        return head_.load(std::memory_order_relaxed) - tail_.load(std::memory_order_acquire) >= N - 1;
    }
private:
    std::unique_ptr<std::array<T, N>> items_ = std::make_unique<std::array<T, N>>(); // fora da pilha: é grande
    std::atomic<std::size_t> head_{0}, tail_{0};
};

} // namespace zest
