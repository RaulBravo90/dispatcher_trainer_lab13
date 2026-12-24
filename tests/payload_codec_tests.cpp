#include "net/payload_codec.hpp"
#include "commands.pb.h"

#include <cassert>
#include <iostream>
#include <string>

using trainer::net::Codec;
using trainer::net::decodeRequestPayload;
using trainer::net::encodeResponsePayload;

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

    std::cout << "ok: payload_codec_tests\n";
    return 0;
}
