#include "dispatcher/TrainerService.hpp"

#include <atomic>
#include <cstdlib>
#include <iostream>
#include <string>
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
    using dispatcher::TrainerService;
    constexpr int kThreads = 4;
    constexpr int kIters = 50;

    // 1. Параллельные мутации: ревизия равна числу успешных.
    //    Отказ (вне диапазона 0..100) ревизию не сдвигает —
    //    значит, итоговая ревизия должна совпасть со счётчиком успехов.
    {
        TrainerService service;
        std::atomic<int> successes{0};

        std::vector<std::jthread> workers;
        for (int t = 0; t < kThreads; ++t) {
            workers.emplace_back([&, t] {
                for (int i = 0; i < kIters; ++i) {
                    const double value = 0.5 + (t * kIters + i) % 100;
                    if (service.setParam("line_speed", value) ==
                        TrainerService::ParamResult::Ok) {
                        ++successes;
                    }
                    // Отказ: ревизия не меняется.
                    (void)service.setParam("line_speed", 150.0);
                }
            });
        }
        for (auto& w : workers) w.join();

        check(successes == kThreads * kIters,
              "successes counted exactly");
        check(service.revision() == successes.load(),
              "revision == number of successful mutations");
        check(service.lineSpeed() >= 0.0 && service.lineSpeed() <= 100.0,
              "line_speed stays in range");
    }

    // 2. Чтение во время мутаций: ревизия монотонна, никогда не убывает.
    {
        TrainerService service;
        std::atomic<bool> stop{false};

        std::jthread reader([&] {
            int prev = -1;
            while (!stop.load(std::memory_order_relaxed)) {
                const int rev = service.revision();
                if (rev < prev) check(false, "revision went backwards");
                prev = rev;
            }
        });

        std::vector<std::jthread> writers;
        for (int t = 0; t < kThreads; ++t) {
            writers.emplace_back([&stop, &service, t] {
                for (int i = 0; i < kIters && !stop.load(); ++i) {
                    (void)service.setParam(
                        "line_speed", 1.0 + (t * kIters + i) % 100);
                }
            });
        }
        for (auto& w : writers) w.join();
        stop.store(true);
    }

    // 3. Согласованность снимка: statusText() вычисляется под одним
    //    мьютексом, поэтому ревизия и line_speed в снимке — из одного
    //    состояния, без «разъезда» полей.
    {
        TrainerService service;
        std::atomic<bool> stop{false};

        std::vector<std::jthread> writers;
        for (int t = 0; t < kThreads; ++t) {
            writers.emplace_back([&stop, &service, t] {
                for (int i = 0; i < kIters && !stop.load(); ++i) {
                    (void)service.setParam(
                        "line_speed", 1.0 + (t * kIters + i) % 100);
                }
            });
        }

        while (!stop.load()) {
            const std::string text = service.statusText();
            const std::size_t revPos = text.find("revision=");
            const std::size_t speedPos = text.find("line_speed=");
            check(revPos != std::string::npos,
                  "snapshot contains revision=");
            check(speedPos != std::string::npos,
                  "snapshot contains line_speed=");
            const int rev = std::atoi(text.c_str() + revPos + 9);
            const double speed =
                std::strtod(text.c_str() + speedPos + 11, nullptr);
            check(speed >= 0.0 && speed <= 100.0,
                  "snapshot speed within 0..100");
            check(rev >= 0 && rev <= kThreads * kIters,
                  "snapshot revision bounded by mutations");
            if (rev == kThreads * kIters) stop.store(true);
        }
        for (auto& w : writers) w.join();
    }

    // 4. Конкурентный ackAlert: ровно один поток получает Ok,
    //    все остальные — AlreadyAcked; ревизия растёт ровно на 1.
    {
        TrainerService service;
        std::atomic<int> okCount{0};

        std::vector<std::jthread> workers;
        for (int t = 0; t < kThreads; ++t) {
            workers.emplace_back([&service, &okCount] {
                for (int i = 0; i < kIters; ++i) {
                    if (service.ackAlert(1) ==
                        TrainerService::AlertResult::Ok) {
                        ++okCount;
                    }
                }
            });
        }
        for (auto& w : workers) w.join();

        check(okCount == 1, "exactly one concurrent ack succeeded");
        check(service.revision() == 1,
              "ack revision incremented exactly once");
    }

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "concurrency_tests: all checks passed\n";
    return 0;
}
