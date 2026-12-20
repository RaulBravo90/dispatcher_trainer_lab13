#include "net/udp_telemetry.hpp"

#include <cmath>
#include <iostream>
#include <string>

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
    using net::Measurement;
    using net::TelemetryStatus;

    Measurement m;

    // 1. Корректная датаграмма.
    check(net::parseMeasurement("v1|sensor-A|42|line_speed|81.5", m) ==
              TelemetryStatus::Ok, "ok minimal");
    check(m.sourceId == "sensor-A", "ok source");
    check(m.sequence == 42, "ok sequence");
    check(m.parameter == "line_speed", "ok parameter");
    check(std::abs(m.value - 81.5) < 1e-9, "ok value");

    // 2. Границы диапазона значения: 0.0 и 100.0 допустимы.
    check(net::parseMeasurement("v1|s|1|line_speed|0", m) ==
              TelemetryStatus::Ok, "range lower bound");
    check(net::parseMeasurement("v1|s|1|line_speed|100.0", m) ==
              TelemetryStatus::Ok, "range upper bound");

    // 3. Вне диапазона — предметная ошибка OUT_OF_RANGE.
    check(net::parseMeasurement("v1|s|1|line_speed|-0.5", m) ==
              TelemetryStatus::OutOfRange, "below range");
    check(net::parseMeasurement("v1|s|1|line_speed|100.5", m) ==
              TelemetryStatus::OutOfRange, "above range");

    // 4. Синтаксис: версия, число полей, пустые и лишние части.
    check(net::parseMeasurement("v2|s|1|line_speed|1", m) ==
              TelemetryStatus::BadSyntax, "wrong version");
    check(net::parseMeasurement("v1|s|1|line_speed", m) ==
              TelemetryStatus::BadSyntax, "too few parts");
    check(net::parseMeasurement("v1|s|1|line_speed|1|extra", m) ==
              TelemetryStatus::BadSyntax, "too many parts");
    check(net::parseMeasurement("v1||1|line_speed|1", m) ==
              TelemetryStatus::BadSyntax, "empty source");
    check(net::parseMeasurement("", m) ==
              TelemetryStatus::BadSyntax, "empty payload");

    // 5. Источник: недопустимые символы и длина.
    check(net::parseMeasurement("v1|sen sor|1|line_speed|1", m) ==
              TelemetryStatus::BadSyntax, "source space");
    check(net::parseMeasurement(std::string("v1|") + std::string(33, 'a') +
                                "|1|line_speed|1", m) ==
              TelemetryStatus::BadSyntax, "source too long");

    // 6. sequence: нецелые и отрицательные запрещены.
    check(net::parseMeasurement("v1|s|x1|line_speed|1", m) ==
              TelemetryStatus::BadSyntax, "sequence letters");
    check(net::parseMeasurement("v1|s|-1|line_speed|1", m) ==
              TelemetryStatus::BadSyntax, "sequence negative");

    // 7. Значение: нечисловое, нечисловые константы, переполнение.
    check(net::parseMeasurement("v1|s|1|line_speed|abc", m) ==
              TelemetryStatus::BadSyntax, "value not a number");
    check(net::parseMeasurement("v1|s|1|line_speed|nan", m) ==
              TelemetryStatus::BadSyntax, "value nan");
    check(net::parseMeasurement("v1|s|1|line_speed|1e400", m) ==
              TelemetryStatus::BadSyntax, "value overflow inf");
    check(net::parseMeasurement("v1|s|1|line_speed|1.5x", m) ==
              TelemetryStatus::BadSyntax, "value trailing garbage");

    // 8. Неизвестный параметр — синтаксическая ошибка.
    check(net::parseMeasurement("v1|s|1|temperature|36.6", m) ==
              TelemetryStatus::BadSyntax, "unknown parameter");

    // 9. Непечатаемый байт внутри полезной нагрузки.
    check(net::parseMeasurement(std::string("v1|s|1|line_speed|1\x01"), m) ==
              TelemetryStatus::BadSyntax, "control byte");

    // 10. Превышение лимита 1200 байт — до любого разбора.
    check(net::parseMeasurement(std::string(1201, 'x'), m) ==
              TelemetryStatus::TooLarge, "payload too large");

    // 11. Ровно 1200 байт не отвергается по размеру (ошибка уже другая).
    check(net::parseMeasurement(std::string(1200, 'x'), m) !=
              TelemetryStatus::TooLarge, "payload 1200 not size error");

    // 12. Тексты статусов.
    check(net::telemetryStatusToText(TelemetryStatus::Ok) == "OK", "text ok");
    check(net::telemetryStatusToText(TelemetryStatus::BadSyntax) == "BAD_SYNTAX",
          "text bad syntax");
    check(net::telemetryStatusToText(TelemetryStatus::OutOfRange) ==
              "OUT_OF_RANGE", "text out of range");
    check(net::telemetryStatusToText(TelemetryStatus::TooLarge) == "TOO_LARGE",
          "text too large");

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "udp_telemetry_tests: all checks passed\n";
    return 0;
}
