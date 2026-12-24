#include "net/proto_codec.hpp"
#include "telemetry.pb.h"
#include "commands.pb.h"
#include <cassert>
#include <iostream>

using trainer::net::Measurement;
using trainer::net::parseMeasurementProto;
namespace pb = trainer::v1;

int main() {
    // 1. round-trip валидного сообщения
    Measurement in{"sensor-A", 4, "battery_level", 72.5, std::string("%")};
    const auto wire = trainer::net::encodeMeasurementProto(in);
    auto back = parseMeasurementProto(wire);
    assert(back && back->source_id == "sensor-A" && back->value == 72.5 && back->unit);

    // 2. не protobuf
    assert(!parseMeasurementProto("not proto bytes"));

    // 3. вне диапазона — валидация не зависит от кодировки
    pb::Measurement bad;
    bad.set_source_id("a");
    bad.set_sequence(1);
    bad.set_parameter("battery_level");
    bad.set_value(120.0);
    std::string bw;
    bad.SerializeToString(&bw);
    trainer::net::ProtoError err;
    assert(!parseMeasurementProto(bw, &err) && err.field == "value");

    // 4. sequence = 0
    bad.set_value(1.0);
    bad.set_sequence(0);
    bad.SerializeToString(&bw);
    assert(!parseMeasurementProto(bw, &err) && err.field == "sequence");

    // 5. пустой source_id
    bad.set_sequence(1);
    bad.set_source_id("");
    bad.SerializeToString(&bw);
    assert(!parseMeasurementProto(bw, &err) && err.field == "source_id");

    // 6. неверная единица
    bad.set_source_id("a");
    bad.set_unit("kg");
    bad.SerializeToString(&bw);
    assert(!parseMeasurementProto(bw, &err) && err.field == "unit");

    // 7. optional unit отсутствует — валидно
    bad.clear_unit();
    bad.SerializeToString(&bw);
    assert(parseMeasurementProto(bw).has_value());

    // 8. request round-trip
    const auto req = trainer::net::encodeRequestProto("req-1", "SET_PARAM",
                                                      {"line_speed", "500"});
    auto echo = trainer::net::parseRequestEchoProto(req, &err);
    assert(echo && *echo == "req-1|SET_PARAM");

    // 9. неизвестная команда
    pb::CommandRequest cr;
    cr.set_request_id("req-2");
    cr.set_command(pb::COMMAND_UNKNOWN);
    std::string cw;
    cr.SerializeToString(&cw);
    assert(!trainer::net::parseRequestEchoProto(cw, &err) && err.field == "command");

    // 10. ответ с кодом ошибки
    const auto resp = trainer::net::encodeResponseProto("req-1", false,
                                                        "OUT_OF_RANGE", "");
    pb::CommandResponse respMsg;
    assert(respMsg.ParseFromString(resp) && respMsg.code() == "OUT_OF_RANGE");

    std::cout << "ok: proto_codec_tests\n";
    return 0;
}
