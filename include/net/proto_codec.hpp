#pragma once
#include <optional>
#include <string>
#include <vector>

#include "net/json_codec.hpp"  // Measurement — общая доменная структура

namespace trainer::net {

struct ProtoError {
    std::string field;
    std::string reason;
};

// Телеметрия: бинарная кодировка trainer.v1.Measurement.
// Валидация та же, что в JSON-кодеке: диапазоны, enum, unit, sequence >= 1.
std::string encodeMeasurementProto(const Measurement& m);
std::optional<Measurement> parseMeasurementProto(const std::string& wire,
                                                 ProtoError* out = nullptr);

// Команды: trainer.v1.CommandRequest / CommandResponse.
// encodeRequestProto при неизвестной команде возвращает пустую строку.
std::string encodeRequestProto(const std::string& requestId,
                               const std::string& command,
                               const std::vector<std::string>& args);
std::optional<std::string> parseRequestEchoProto(const std::string& wire,
                                                 ProtoError* out = nullptr);
std::string encodeResponseProto(const std::string& requestId,
                                bool ok,
                                const std::string& code,
                                const std::string& dataJson);

} // namespace trainer::net
