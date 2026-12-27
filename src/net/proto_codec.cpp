#include "net/proto_codec.hpp"
#include "codec_validation.hpp"
#include "telemetry.pb.h"
#include "commands.pb.h"

#include <cmath>
#include <nlohmann/json.hpp>
#include <utility>

namespace trainer::net {
namespace pb = trainer::v1;

namespace {

const char* commandName(pb::CommandType c) {
    switch (c) {
        case pb::PING:            return "PING";
        case pb::GET_STATUS:      return "GET_STATUS";
        case pb::SET_UNIT_STATUS: return "SET_UNIT_STATUS";
        case pb::SET_PARAM:       return "SET_PARAM";
        case pb::ACK_ALERT:       return "ACK_ALERT";
        default:                  return nullptr;
    }
}

bool commandValue(const std::string& name, pb::CommandType* out) {
    if (name == "PING")            { *out = pb::PING;            return true; }
    if (name == "GET_STATUS")      { *out = pb::GET_STATUS;      return true; }
    if (name == "SET_UNIT_STATUS") { *out = pb::SET_UNIT_STATUS; return true; }
    if (name == "SET_PARAM")       { *out = pb::SET_PARAM;       return true; }
    if (name == "ACK_ALERT")       { *out = pb::ACK_ALERT;       return true; }
    return false;
}

} // namespace

std::string encodeMeasurementProto(const Measurement& m) {
    pb::Measurement msg;
    msg.set_source_id(m.source_id);
    msg.set_sequence(m.sequence);
    msg.set_parameter(m.parameter);
    msg.set_value(m.value);
    if (m.unit) msg.set_unit(*m.unit);
    std::string wire;
    if (!msg.SerializeToString(&wire)) return {};
    return wire;
}

std::optional<Measurement> parseMeasurementProto(const std::string& wire,
                                                 ProtoError* out) {
    const auto fail = [&out](std::string f, std::string r) {
        if (out) *out = {std::move(f), std::move(r)};
        return std::nullopt;
    };

    pb::Measurement msg;
    if (!msg.ParseFromString(wire))
        return fail("payload", "not valid protobuf");

    if (!detail::validIdentifier(msg.source_id()))
        return fail("source_id", "must be 1..64 chars of [A-Za-z0-9._-]");
    if (msg.sequence() == 0)
        return fail("sequence", "must be >= 1");

    const std::string parameter = msg.parameter();
    if (!detail::validParameter(parameter))
        return fail("parameter", "unknown parameter");

    const double value = msg.value();
    if (!std::isfinite(value))
        return fail("value", "must be finite");
    if (!detail::validRange(parameter, value))
        return fail("value", "out of domain range for " + parameter);

    if (msg.has_unit() && !detail::validUnit(parameter, msg.unit()))
        return fail("unit", "unit does not match parameter");

    Measurement m;
    m.source_id = msg.source_id();
    m.sequence  = msg.sequence();
    m.parameter = parameter;
    m.value     = value;
    if (msg.has_unit()) m.unit = msg.unit();
    if (out) out->field.clear();
    return m;
}

std::string encodeRequestProto(const std::string& requestId,
                               const std::string& command,
                               const std::vector<std::string>& args) {
    pb::CommandType cmd;
    if (!commandValue(command, &cmd)) return {};

    pb::CommandRequest msg;
    msg.set_request_id(requestId);
    msg.set_command(cmd);
    for (const auto& a : args) msg.add_args(a);
    std::string wire;
    if (!msg.SerializeToString(&wire)) return {};
    return wire;
}

std::optional<std::string> parseRequestEchoProto(const std::string& wire,
                                                 ProtoError* out) {
    const auto fail = [&out](std::string f, std::string r) {
        if (out) *out = {std::move(f), std::move(r)};
        return std::nullopt;
    };

    pb::CommandRequest msg;
    if (!msg.ParseFromString(wire))
        return fail("payload", "not valid protobuf");

    if (!detail::validIdentifier(msg.request_id()))
        return fail("request_id", "must be 1..64 chars of [A-Za-z0-9._-]");

    const char* name = commandName(msg.command());
    if (!name)
        return fail("command", "unknown command");

    return msg.request_id() + "|" + std::string(name);
}

std::string encodeResponseProto(const std::string& requestId,
                                bool ok,
                                const std::string& code,
                                const std::string& dataJson) {
    pb::CommandResponse msg;
    msg.set_request_id(requestId);
    msg.set_ok(ok);

    if (!ok) {
        // Ошибочный ответ: код и сообщение.
        msg.set_code(code);
        if (!dataJson.empty()) msg.set_message(dataJson);
    } else if (!dataJson.empty()) {
        // Успешный ответ: dataJson — плоский JSON-объект, значения
        // переносятся в map data как строки (числа/булевы — в виде текста).
        nlohmann::json data;
        bool parsed = false;
        try {
            data = nlohmann::json::parse(dataJson);
            parsed = data.is_object();
        } catch (const nlohmann::json::parse_error&) {
            parsed = false;
        }
        if (parsed) {
            for (auto it = data.begin(); it != data.end(); ++it) {
                (*msg.mutable_data())[it.key()] =
                    it.value().is_string() ? it.value().get<std::string>()
                                           : it.value().dump();
            }
        } else {
            // Не получилось разобрать как объект данных — уйдёт в message.
            msg.set_message(dataJson);
        }
    }

    std::string wire;
    if (!msg.SerializeToString(&wire)) return {};
    return wire;
}

} // namespace trainer::net
