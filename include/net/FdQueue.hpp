#pragma once

#include <condition_variable>
#include <cstddef>
#include <deque>
#include <mutex>
#include <optional>

namespace net {

// Ограниченная очередь файловых дескрипторов соединений.
// Потокобезопасна. Политика перегрузки — немедленный отказ:
// tryPush возвращает false, если очередь заполнена или закрыта.
class FdQueue {
public:
    explicit FdQueue(std::size_t capacity) : capacity_(capacity) {}

    // Помещает дескриптор; false — если очередь полна или закрыта.
    bool tryPush(int fd) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (closed_ || items_.size() >= capacity_) return false;
            items_.push_back(fd);
        }
        hasItems_.notify_one();
        return true;
    }

    // Забирает дескриптор; блокируется до элемента или закрытия.
    // nullopt — очередь закрыта и опустошена: воркер завершается.
    std::optional<int> pop() {
        std::unique_lock<std::mutex> lock(mutex_);
        hasItems_.wait(lock, [this] { return closed_ || !items_.empty(); });
        if (items_.empty()) return std::nullopt;  // закрыта и пуста
        int fd = items_.front();
        items_.pop_front();
        return fd;
    }

    // Закрывает очередь и будит всех ожидающих воркеров.
    void close() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            closed_ = true;
        }
        hasItems_.notify_all();
    }

    bool closed() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return closed_;
    }

private:
    std::size_t capacity_;
    bool closed_ = false;
    std::deque<int> items_;
    mutable std::mutex mutex_;
    std::condition_variable hasItems_;
};

}  // namespace net
