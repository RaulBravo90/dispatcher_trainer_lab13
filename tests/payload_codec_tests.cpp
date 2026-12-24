#include "net/payload_codec.hpp"
#include "commands.pb.h"

#include <cassert>
#include <iostream>
#include <string>

using trainer::net::Codec;
using trainer::net::decodeRequestPayload;
using trainer::net::encodeResponsePayload;
using trainer::net::encodeRequestPayload;
using trainer::net::decodeResponsePayload;

int main() {
    std::string err;

    // 1. JSON round-trip: запрос -> канон
    const std::string reqJson =
        R"({"request_id":"r1","command":"SET_PARAM","args":["line_speed","420"]})";
    auto canonical = decodeRequestPayload(reqJson, Codec::Json);
    assert(canonical && *canonical == "v1|r1|SET_PARAM|line_speed|420");

    // 2. strict: незнакомое поле -> канонический ERR
    err.clear();
    assert(!decodeRequestPayload(
        R"({"request_id":"r1","command":"PING","extra":1})", Codec::Json, &err));
    assert(err.find("BAD_REQUEST") != std::string::npos);

    // 3. Protobuf round-trip: запрос -> канон
    trainer::v1::CommandRequest req;
    req.set_request_id("r2");
    req.set_command(trainer::v1::PING);
    req.add_args("now");
    auto canonical2 = decodeRequestPayload(req.SerializeAsString(), Codec::Protobuf);
    assert(canonical2 && *canonical2 == "v1|r2|PING|now");

    // 4. Protobuf: мусорный payload
    assert(!decodeRequestPayload(std::string("\x01\x02\x03", 3), Codec::Protobuf, &err));

    // 5. Ответ OK -> JSON
    auto okJson = encodeResponsePayload("v1|r1|OK|status=available", Codec::Json);
    assert(okJson && okJson->find("\"status\":\"ok\"") != std::string::npos);

    // 6. Ответ OK -> Protobuf, разбор обратно
    auto okWire = encodeResponsePayload("v1|r2|OK|status=available", Codec::Protobuf);
    assert(okWire);
    trainer::v1::CommandResponse resp;
    assert(resp.ParseFromString(*okWire) && resp.ok() &&
           resp.request_id() == "r2" && resp.data().at("status") == "available");

    // 7. ERR-ответ -> JSON: код и сообщение на месте
    auto errJson = encodeResponsePayload(
        "v1|r1|ERR|OUT_OF_RANGE|value out of range", Codec::Json);
    assert(errJson && errJson->find("OUT_OF_RANGE") != std::string::npos);

    // 8. ERR-ответ -> Protobuf
    auto errWire = encodeResponsePayload("v1|r2|ERR|CONFLICT|replay", Codec::Protobuf);
    assert(errWire);
    trainer::v1::CommandResponse resp2;
    assert(resp2.ParseFromString(*errWire) && !resp2.ok() &&
           resp2.code() == "CONFLICT" && resp2.message() == "replay");

    // 9. Канонический ответ неизвестного вида
    assert(!encodeResponsePayload("v1|r1|WEIRD", Codec::Json, &err));

    // 10. Некорректный request_id при декодировании
    err.clear();
    assert(!decodeRequestPayload(
        R"({"request_id":"","command":"PING"})", Codec::Json, &err));
    assert(err.find("BAD_REQUEST") != std::string::npos);

    // 11. Клиент: канонический запрос -> protobuf-конверт
    auto pbReq = encodeRequestPayload("v1|r5|PING|now", Codec::Protobuf);
    assert(pbReq);
    trainer::v1::CommandRequest req5;
    assert(req5.ParseFromString(*pbReq) && req5.request_id() == "r5" &&
           req5.command() == trainer::v1::PING && req5.args_size() == 1 &&
           req5.args(0) == "now");

    // 12. Клиент: канонический запрос -> JSON
    auto jsReq = encodeRequestPayload("v1|r5|SET_PARAM|line_speed|420", Codec::Json);
    assert(jsReq && jsReq->find("\"args\":[\"line_speed\",\"420\"]") != std::string::npos);

    // 13. Ответ OK без пар (PONG): round-trip в protobuf без искажений
    auto pongPb = encodeResponsePayload("v1|r3|OK|PONG", Codec::Protobuf);
    assert(pongPb);
    trainer::v1::CommandResponse pong;
    assert(pong.ParseFromString(*pongPb) && pong.ok() && pong.message() == "PONG");
    err.clear();
    auto pongBack = decodeResponsePayload(*pongPb, Codec::Protobuf, &err);
    assert(pongBack && *pongBack == "v1|r3|OK|PONG");

    // 14. Ответ OK без пар (PONG): round-trip в JSON
    auto pongJs = encodeResponsePayload("v1|r3|OK|PONG", Codec::Json);
    assert(pongJs && pongJs->find("\"message\":\"PONG\"") != std::string::npos);
    auto pongBack2 = decodeResponsePayload(*pongJs, Codec::Json, &err);
    assert(pongBack2 && *pongBack2 == "v1|r3|OK|PONG");

    // 15. GET_STATUS: составной ';'-ответ проходит символ в символ (protobuf)
    const std::string gs =
        "v1|r4|OK|revision=0;unit 1 RobotLine-1 zone=zone-A status=Available;"
        "unit 2 RobotLine-2 zone=zone-B status=Available;line_speed=50.0";
    auto gsPb = encodeResponsePayload(gs, Codec::Protobuf);
    assert(gsPb);
    auto gsBack = decodeResponsePayload(*gsPb, Codec::Protobuf, &err);
    assert(gsBack && *gsBack == gs);

    // 16. Клиент: ошибочный ответ -> канонический ERR
    auto errWire2 = encodeResponsePayload(
        "v1|r6|ERR|OUT_OF_RANGE|value out of range", Codec::Json);
    assert(errWire2);
    auto errBack = decodeResponsePayload(*errWire2, Codec::Json, &err);
    assert(errBack && *errBack == "v1|r6|ERR|OUT_OF_RANGE|value out of range");

    std::cout << "ok: payload_codec_tests\n";
    return 0;
}
