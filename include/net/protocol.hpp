#pragma once
#include <cstddef>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <string_view>

namespace net::protocol {

// Итоги предметных мутаций; протокол переводит их в коды ответов.
enum class ParamOutcome { Ok, UnknownParameter, OutOfRange };
enum class AlertOutcome { Ok, NotFound, AlreadyAcked };

// Исход повторного запроса с тем же request_id: кэш-промах, повтор
// (возврат кэшированного ответа) или конфликт (тот же id, другое тело).
enum class CacheLookup { Miss, Replay, Conflict };

// Кэш идемпотентности в рамках одного соединения: повтор того же request_id
// с тем же телом возвращает кэшированный ответ, с другим телом — CONFLICT.
class IdempotencyCache {
public:
    CacheLookup lookup(const std::string& id, std::string_view body) const {
        const auto it = entries_.find(id);
        if (it == entries_.end()) return CacheLookup::Miss;
        return it->second.body == body ? CacheLookup::Replay : CacheLookup::Conflict;
    }
    const std::string& cachedResponse(const std::string& id) const {
        return entries_.find(id)->second.response;
    }
    void store(const std::string& id, std::string_view body, std::string_view response) {
        auto it = entries_.find(id);
        if (it == entries_.end()) {
            // Ограничение из матрицы отказов: кэш конечен, вытеснение FIFO.
            if (entries_.size() >= kMaxEntries) {
                entries_.erase(order_.front());
                order_.pop_front();
            }
            order_.push_back(id);
        }
        entries_.insert_or_assign(id, Entry{std::string(body), std::string(response)});
    }
    static constexpr std::size_t kMaxEntries = 256;
private:
    struct Entry { std::string body; std::string response; };
    std::map<std::string, Entry> entries_;
    std::deque<std::string> order_;  // порядок вставки для FIFO-вытеснения
};

// Адаптер к доменной модели модуля 1 (DomainService). Заполняется в сервере;
// тесты подменяют заглушками. Пустые std::function допустимы: старые тесты
// ЛР2 заполняют только getStatus/setUnitStatus.
struct DomainAdapter {
    std::function<std::string()> getStatus;                  // текст состояния
    std::function<int()> getRevision;   // текущая ревизия состояния
    std::function<bool(int, const std::string&)> setUnitStatus;  // unitId, статус
    std::function<ParamOutcome(const std::string&, double)> setParam;
    std::function<AlertOutcome(int)> ackAlert;
};

// Обрабатывает payload кадра и возвращает payload ответа.
// cache != nullptr включает идемпотентность request_id в рамках соединения.
std::string handleRequest(std::string_view payload, const DomainAdapter& domain,
                          IdempotencyCache* cache = nullptr);

}  // namespace net::protocol

