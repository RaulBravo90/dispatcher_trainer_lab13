#include "net/payload_codec.hpp"

#include "commands.pb.h"
#include <nlohmann/json.hpp>

#include <cctype>
#include <vector>

namespace trainer::net {
namespace {

using nlohmann::ordered_json;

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

trainer::v1::CommandType commandNameToEnum(const std::string& name) {
    if (name == "PING")            return trainer::v1::PING;
    if (name == "GET_STATUS")      return trainer::v1::GET_STATUS;
    if (name == "SET_UNIT_STATUS") return trainer::v1::SET_UNIT_STATUS;
    if (name == "SET_PARAM")       return trainer::v1::SET_PARAM;
    if (name == "ACK_ALERT")       return trainer::v1::ACK_ALERT;
    return trainer::v1::COMMAND_UNKNOWN;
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

std::string joinWith(const std::vector<std::string>& v, char sep) {
    std::string out;
    for (std::size_t i = 0; i < v.size(); ++i) {
        if (i) out.push_back(sep);
        out += v[i];
    }
    return out;
}

// «Чистая пара» данных OK-ответа: ровно один '=', без ';', непустой ключ.
// Всё остальное (PONG, составной "revision=0;unit 1 ...;line_speed=50.0")
// кодируется в message одной строкой без искажений.
bool isCleanPair(const std::string& t) {
    const auto eq = t.find('=');
    return eq != std::string::npos && eq > 0 &&
           t.find('=', eq + 1) == std::string::npos &&
           t.find(';') == std::string::npos;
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
    ordered_json j;
    try { j = ordered_json::parse(payload); }
    catch (const ordered_json::parse_error&) { return fail("payload: not valid JSON"); }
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
        const std::vector<std::string> tokens(parts.begin() + 3, parts.end());
        bool allClean = true;
        for (const auto& t : tokens)
            if (!isCleanPair(t)) { allClean = false; break; }

        if (codec == Codec::Protobuf) {
            trainer::v1::CommandResponse resp;
            resp.set_request_id(requestId);
            resp.set_ok(true);
            if (allClean) {
                for (const auto& t : tokens) {
                    const auto eq = t.find('=');
                    (*resp.mutable_data())[t.substr(0, eq)] = t.substr(eq + 1);
                }
            } else {
                // PONG и составные ответы: тело без искажений в message
                resp.set_message(joinWith(tokens, '|'));
            }
            return resp.SerializeAsString();
        }

        ordered_json out;
        out["request_id"] = requestId;
        out["status"] = "ok";
        if (allClean) {
            ordered_json data = ordered_json::object();
            for (const auto& t : tokens) {
                const auto eq = t.find('=');
                data[t.substr(0, eq)] = t.substr(eq + 1);
            }
            out["data"] = std::move(data);
        } else {
            out["message"] = joinWith(tokens, '|');
        }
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
        ordered_json out;
        out["request_id"] = requestId;
        out["status"] = "error";
        out["code"] = code;
        out["message"] = message;
        return out.dump();
    }

    return fail("canonical response: unknown status " + parts[2]);
}

std::optional<std::string> encodeRequestPayload(const std::string& canonicalRequest,
                                                Codec codec,
                                                std::string* errOut) {
    const auto fail = [&](const std::string& what) {
        if (errOut) *errOut = what;
        return std::nullopt;
    };

    const auto parts = splitCanonical(canonicalRequest);
    if (parts.size() < 3 || parts[0] != "v1")
        return fail("canonical request: malformed");
    const std::string& requestId = parts[1];
    const std::string& command = parts[2];

    if (!validIdentifier(requestId))
        return fail("request_id: must be 1..64 chars of [A-Za-z0-9._-]");
    if (!validCommand(command))
        return fail("command: unknown");

    if (codec == Codec::Protobuf) {
        trainer::v1::CommandRequest req;
        req.set_request_id(requestId);
        req.set_command(commandNameToEnum(command));
        for (std::size_t i = 3; i < parts.size(); ++i) req.add_args(parts[i]);
        return req.SerializeAsString();
    }

    ordered_json out;
    out["request_id"] = requestId;
    out["command"] = command;
    if (parts.size() > 3) {
        ordered_json args = ordered_json::array();
        for (std::size_t i = 3; i < parts.size(); ++i) args.push_back(parts[i]);
        out["args"] = std::move(args);
    }
    return out.dump();
}

std::optional<std::string> decodeResponsePayload(const std::string& payload,
                                                 Codec codec,
                                                 std::string* errOut) {
    const auto fail = [&](const std::string& what) {
        if (errOut) *errOut = what;
        return std::nullopt;
    };
    // Легаси-совместимость: канонический текст, пришедший по проводу
    // (ответ сервера при сбое кодирования), проходит напрямую.
    const bool looksCanonical = payload.compare(0, 3, "v1|") == 0;

    if (codec == Codec::Protobuf) {
        trainer::v1::CommandResponse resp;
        if (resp.ParseFromString(payload)) {
            std::string canonical;
            if (resp.ok()) {
                canonical = "v1|" + resp.request_id() + "|OK";
                for (const auto& [k, v] : resp.data())
                    canonical += "|" + k + "=" + v;
                if (!resp.message().empty())
                    canonical += "|" + resp.message();
            } else {
                canonical = "v1|" + resp.request_id() + "|ERR|" +
                            resp.code() + "|" + resp.message();
            }
            return canonical;
        }
        if (looksCanonical) return payload;
        return fail("payload: protobuf parse error");
    }

    ordered_json j;
    try { j = ordered_json::parse(payload); }
    catch (const ordered_json::parse_error&) {
        if (looksCanonical) return payload;
        return fail("payload: not valid JSON");
    }
    if (!j.is_object()) {
        if (looksCanonical) return payload;
        return fail("payload: expected object");
    }

    for (auto it = j.begin(); it != j.end(); ++it) {
        const std::string& k = it.key();
        if (k != "request_id" && k != "status" && k != "code" &&
            k != "message" && k != "data")
            return fail(k + ": unknown field (strict mode)");
    }

    if (!j.contains("request_id") || !j.contains("status"))
        return fail("request_id and status required");
    if (!j["request_id"].is_string() || !j["status"].is_string())
        return fail("request_id/status: must be strings");

    const std::string status = j["status"].get<std::string>();
    // База канона без хвостового '|': каждый элемент добавляется вместе
    // со своим разделителем, иначе между id и телом возникает пустой токен.
    std::string canonical = "v1|" + j["request_id"].get<std::string>();

    if (status == "ok") {
        if (j.contains("code"))
            return fail("code: not allowed in ok response");
        canonical += "|OK";
        if (j.contains("data")) {
            if (!j["data"].is_object())
                return fail("data: must be object of strings");
            for (auto it = j["data"].begin(); it != j["data"].end(); ++it)
                if (!it.value().is_string())
                    return fail("data: must be object of strings");
            for (auto it = j["data"].begin(); it != j["data"].end(); ++it)
                canonical += "|" + it.key() + "=" + it.value().get<std::string>();
        }
        if (j.contains("message")) {
            if (!j["message"].is_string())
                return fail("message: must be string");
            canonical += "|" + j["message"].get<std::string>();
        }
        return canonical;
    }

    if (status == "error") {
        if (!j.contains("code") || !j["code"].is_string() ||
            j["code"].get<std::string>().empty())
            return fail("code: required in error response");
        std::string message;
        if (j.contains("message")) {
            if (!j["message"].is_string()) return fail("message: must be string");
            message = j["message"].get<std::string>();
        }
        return canonical + "|ERR|" + j["code"].get<std::string>() + "|" + message;
    }

    return fail("status: unknown value " + status);
}

} // namespace trainer::net
