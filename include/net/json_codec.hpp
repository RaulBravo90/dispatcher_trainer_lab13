#pragma once
#include <optional>
#include <string>

namespace trainer::net {

struct Measurement {
    std::string source_id;
    unsigned long long sequence = 0;
    std::string parameter;
    double value = 0.0;
    std::optional<std::string> unit;
};

struct JsonError {
    std::string field;
    std::string reason;
};

// Кодирование
std::string encodeMeasurementJson(const Measurement& m);
std::string encodeResponseJson(const std::string& requestId,
                               bool ok,
                               const std::string& code,
                               const std::string& bodyJson);

// Разбор + валидация по schema_contract.md. При ошибке возвращает nullopt
// и заполняет out с указанием поля и причины.
std::optional<Measurement> parseMeasurementJson(const std::string& wire,
                                                JsonError* out = nullptr);
std::optional<std::string> parseRequestEchoJson(const std::string& wire,
                                                JsonError* out = nullptr);

} // namespace trainer::net
