#include "net/FdQueue.hpp"

#include <atomic>
#include <iostream>
#include <thread>
#include <vector>

namespace {

int failures = 0;

void check(bool condition, const std::string& what) {
    if (!condition) {
        std::cerr << "FAIL: " << what << '\n';
        ++failures;
    }
}

}  // namespace

int main() {
    using net::FdQueue;

    // 1. FIFO: порядок элементов сохраняется.
    {
        FdQueue q(4);
        check(q.tryPush(1), "push 1");
        check(q.tryPush(2), "push 2");
        check(q.pop() == std::optional<int>(1), "FIFO order: first");
        check(q.pop() == std::optional<int>(2), "FIFO order: second");
    }

    // 2. Переполнение: tryPush отклоняет при заполненной очереди.
    {
        FdQueue q(2);
        check(q.tryPush(10), "capacity: push 1");
        check(q.tryPush(11), "capacity: push 2");
        check(!q.tryPush(12), "overflow rejected");
        check(q.pop().has_value(), "pop after overflow");
        check(q.tryPush(12), "push succeeds after pop");
    }

    // 3. Ожидающий воркер просыпается от push.
    {
        FdQueue q(1);
        std::optional<int> received;
        std::jthread consumer([&] { received = q.pop(); });
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        check(!received.has_value(), "pop blocks on empty queue");
        check(q.tryPush(7), "push to blocked consumer");
        // jthread при разрушении дожидается потока: consumer получит 7.
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        check(received == std::optional<int>(7), "blocked pop woke by push");
    }

    // 4. close будит ожидающего: pop возвращает nullopt.
    {
        FdQueue q(1);
        std::optional<int> received = std::optional<int>(0);
        std::jthread consumer([&] { received = q.pop(); });
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        q.close();
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        check(!received.has_value(), "close wakes blocked pop with nullopt");
        check(!q.tryPush(5), "push rejected after close");
    }

    // 5. Внутренние элементы выгружаются даже после close.
    {
        FdQueue q(4);
        q.tryPush(21);
        q.tryPush(22);
        q.close();
        check(q.pop() == std::optional<int>(21), "drain after close: first");
        check(q.pop() == std::optional<int>(22), "drain after close: second");
        check(!q.pop().has_value(), "drain after close: exhausted");
    }

    // 6. Много потребителей: ни один элемент не теряется и не дублируется.
    {
        constexpr int kItems = 200;
        constexpr int kConsumers = 4;
        FdQueue q(kItems);
        std::atomic<int> total{0};
        std::atomic<int> count{0};
        std::vector<std::jthread> consumers;
        for (int i = 0; i < kConsumers; ++i) {
            consumers.emplace_back([&] {
                while (auto fd = q.pop()) {
                    total += *fd;
                    ++count;
                }
            });
        }
        for (int i = 1; i <= kItems; ++i) check(q.tryPush(i), "bulk push");
        q.close();
        // Дожидаемся всех: jthread в деструкторе join'ит.
        consumers.clear();
        // Сумма 1..200 = 20100; count = 200 — без потерь и дублей.
        check(count == kItems, "all items consumed exactly once");
        check(total == 20100, "aggregate sum intact");
    }

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "queue_tests: all checks passed\n";
    return 0;
}

