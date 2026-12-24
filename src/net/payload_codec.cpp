#include "net/payload_codec.hpp"

#include "commands.pb.h"
#include <nlohmann/json.hpp>

#include <cctype>
#include <vector>

namespace trainer::net {
namespace {

using nlohmann::json;

bool validIdentifier(const std::string& s) {
    if (s.empty() || s.size() > 64) return false;
    for (unsigned char c : s)
        if (!std::isalnum(c) && c != '_' && c != '.' && c != '-') return false;
    return true;
}

bool validCommand(const std::string& c) {
    return c == "PING" || c == "GET_STATUS" || c == "SET_UNIT_STATUS" ||
           c == "SET_PARAM" || c == "ACK_ALERT";
}

const char* commandNameFromEnum(trainer::v1::CommandType t) {
    switch (t) {
        case trainer::v1::PING:            return "PING";
        case trainer::v1::GET_STATUS:      return "GET_STATUS";
        case trainer::v1::SET_UNIT_STATUS: return "SET_UNIT_STATUS";
        case trainer::v1::SET_PARAM:       return "SET_PARAM";
        case trainer::v1::ACK_ALERT:       return "ACK_ALERT";
        default:                           return nullptr;
    }
}

std::vector<std::string> splitCanonical(const std::string& line) {
    std::vector<std::string> parts;
    std::string cur;
    for (char ch : line) {
        if (ch == '|') { parts.push_back(cur); cur.clear(); }
        else cur.push_back(ch);
    }
    parts.push_back(cur);
    return parts;
}

std::string canonicalErr(const std::string& requestId,
                         const std::string& code,
                         const std::string& what) {
    return "v1|" + requestId + "|ERR|" + code + "|" + what;
}

} // namespace

std::optional<std::string> decodeRequestPayload(const std::string& payload,
                                                Codec codec,
                                                std::string* errOut) {
    const auto fail = [&](const std::string& what) {
        if (errOut) *errOut = canonicalErr("unknown", "BAD_REQUEST", what);
        return std::nullopt;
    };

    if (codec == Codec::Protobuf) {
        trainer::v1::CommandRequest req;
        if (!req.ParseFromString(payload))
            return fail("payload: protobuf parse error");
        if (!validIdentifier(req.request_id()))
            return fail("request_id: must be 1..64 chars of [A-Za-z0-9._-]");
        const char* name = commandNameFromEnum(req.command());
        if (!name) return fail("command: unknown");

        std::string canonical = "v1|" + req.request_id() + "|" + name;
        for (const auto& a : req.args()) canonical += "|" + a;
        return canonical;
    }

    // JSON, strict: незнакомые поля отвергаются (schema_contract.md, п.3.1)
    json j;
    try { j = json::parse(payload); }
    catch (const json::parse_error&) { return fail("payload: not valid JSON"); }
    if (!j.is_object()) return fail("payload: expected object");

    for (auto it = j.begin(); it != j.end(); ++it)
        if (it.key() != "request_id" && it.key() != "command" && it.key() != "args")
            return fail(it.key() + ": unknown field (strict mode)");

    if (!j.contains("request_id") || !j.contains("command"))
        return fail("request_id and command required");

    if (!j["request_id"].is_string() ||
        !validIdentifier(j["request_id"].get<std::string>()))
        return fail("request_id: must be 1..64 chars of [A-Za-z0-9._-]");

    if (!j["command"].is_string() || !validCommand(j["command"].get<std::string>()))
        return fail("command: unknown");

    std::string canonical = "v1|" + j["request_id"].get<std::string>() + "|" +
                            j["command"].get<std::string>();
    if (j.contains("args")) {
        if (!j["args"].is_array()) return fail("args: must be array of strings");
        for (const auto& a : j["args"]) {
            if (!a.is_string()) return fail("args: must be array of strings");
            canonical += "|" + a.get<std::string>();
        }
    }
    return canonical;
}

std::optional<std::string> encodeResponsePayload(const std::string& canonicalResponse,
                                                 Codec codec,
                                                 std::string* errOut) {
    const auto fail = [&](const std::string& what) {
        if (errOut) *errOut = what;
        return std::nullopt;
    };

    const auto parts = splitCanonical(canonicalResponse);
    if (parts.size() < 3 || parts[0] != "v1")
        return fail("canonical response: malformed");
    const std::string& requestId = parts[1];

    if (parts[2] == "OK") {
        if (codec == Codec::Protobuf) {
            trainer::v1::CommandResponse resp;
            resp.set_request_id(requestId);
            resp.set_ok(true);
            for (std::size_t i = 3; i < parts.size(); ++i) {
                const auto eq = parts[i].find('=');
                if (eq == std::string::npos)
                    return fail("canonical response: malformed data pair");
                (*resp.mutable_data())[parts[i].substr(0, eq)] =
                    parts[i].substr(eq + 1);
            }
            return resp.SerializeAsString();
        }
        json data = json::object();
        for (std::size_t i = 3; i < parts.size(); ++i) {
            const auto eq = parts[i].find('=');
            if (eq == std::string::npos)
                return fail("canonical response: malformed data pair");
            data[parts[i].substr(0, eq)] = parts[i].substr(eq + 1);
        }
        json out;
        out["request_id"] = requestId;
        out["status"] = "ok";
        out["data"] = data;
        return out.dump();
    }

    if (parts[2] == "ERR") {
        if (parts.size() < 5)
            return fail("canonical response: ERR needs code and message");
        const std::string code = parts[3];
        std::string message = parts[4];
        for (std::size_t i = 5; i < parts.size(); ++i)
            message += "|" + parts[i];

        if (codec == Codec::Protobuf) {
            trainer::v1::CommandResponse resp;
            resp.set_request_id(requestId);
            resp.set_ok(false);
            resp.set_code(code);
            resp.set_message(message);
            return resp.SerializeAsString();
        }
        json out;
        out["request_id"] = requestId;
        out["status"] = "error";
        out["code"] = code;
        out["message"] = message;
        return out.dump();
    }

    return fail("canonical response: unknown status " + parts[2]);
}

} // namespace trainer::net
