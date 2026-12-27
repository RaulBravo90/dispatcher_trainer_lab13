#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>

namespace net {

// Разобранная датаграмма телеметрии v1.
struct Measurement {
    std::string sourceId;       // 1..32 символа [A-Za-z0-9_-]
    std::uint64_t sequence = 0; // беззнаковый порядковый номер отправителя
    std::string parameter;      // имя предметного параметра
    double value = 0.0;         // конечное числовое значение
};

enum class TelemetryStatus {
    Ok,          // датаграмма корректна и в диапазоне предметной модели
    BadSyntax,   // нарушение формата: версия, число полей, символы, число
    BadSource,   // зарезервировано для будущих правил аутентификации источника
    OutOfRange,  // значение вне диапазона предметной модели
    TooLarge,    // полезная нагрузка превышает 1200 байт
};

// payload: v1|<source_id>|<sequence>|<parameter>|<value>
// Только транспортный разбор и проверки диапазона; доменный код не вызывается.
TelemetryStatus parseMeasurement(const std::string& payload, Measurement& out);

// Известный параметр и допустимый диапазон значения (линия: 0.0..100.0).
bool isParameterInRange(const std::string& parameter, double value);

std::string telemetryStatusToText(TelemetryStatus status);

enum class ObservationKind {
    New,        // первое или более новое измерение источника
    Duplicate,  // sequence <= последнего принятого: повтор или перестановка
};

struct Observation {
    ObservationKind kind = ObservationKind::New;
    std::uint64_t prevSequence = 0; // последний принятый sequence источника
    bool gapBefore = false;         // seq > prev+1: наблюдаемый пропуск, не факт потери
};

// Журнал последних sequence по каждому источнику. Обновляется только для
// ПРИНЯТЫХ измерений: некорректные датаграммы состояние журнала не меняют.
class ObservationJournal {
public:
    Observation classify(const std::string& sourceId, std::uint64_t sequence);
    bool hasSource(const std::string& sourceId) const;

private:
    std::unordered_map<std::string, std::uint64_t> lastSequence_;
};

}  // namespace net
