#include "net/json_codec.hpp"
#include <cassert>
#include <cmath>
#include <iostream>

using trainer::net::Measurement;
using trainer::net::parseMeasurementJson;

int main() {
    // 1. round-trip валидного сообщения
    Measurement in{"sensor-A", 4, "battery_level", 72.5, std::string("%")};
    const auto wire = trainer::net::encodeMeasurementJson(in);
    auto back = parseMeasurementJson(wire);
    assert(back && back->source_id == "sensor-A" && back->value == 72.5 && back->unit);

    // 2. не JSON
    assert(!parseMeasurementJson("not json"));
    // 3. не объект
    assert(!parseMeasurementJson("[]"));
    // 4. незнакомое поле — strict
    assert(!parseMeasurementJson(R"({"source_id":"a","sequence":1,)"
                                 R"("parameter":"battery_level","value":1.0,"extra":1})"));
    // 5. NaN/Inf через JSON-строку отвергается
    assert(!parseMeasurementJson(R"({"source_id":"a","sequence":1,)"
                                 R"("parameter":"line_speed","value":"NaN"})"));
    // 6. вне диапазона
    assert(!parseMeasurementJson(R"({"source_id":"a","sequence":1,)"
                                 R"("parameter":"battery_level","value":120.0})"));
    // 7. sequence = 0
    assert(!parseMeasurementJson(R"({"source_id":"a","sequence":0,)"
                                 R"("parameter":"battery_level","value":1.0})"));
    // 8. пустой source_id
    assert(!parseMeasurementJson(R"({"source_id":"","sequence":1,)"
                                 R"("parameter":"battery_level","value":1.0})"));
    // 9. неверная единица
    assert(!parseMeasurementJson(R"({"source_id":"a","sequence":1,)"
                                 R"("parameter":"battery_level","value":1.0,"unit":"kg"})"));
    // 10. без обязательного поля
    assert(!parseMeasurementJson(R"({"source_id":"a","sequence":1})"));

    // 11. код ответа
    const std::string err = trainer::net::encodeResponseJson("req-1", false,
                                                             "OUT_OF_RANGE", "");
    assert(err.find("OUT_OF_RANGE") != std::string::npos);

    std::cout << "ok: json_codec_tests\n";
    return 0;
}
