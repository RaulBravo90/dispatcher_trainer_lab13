// Модуль 4, ЛР7: gRPC-сервер тренажёра диспетчера.
// Переиспользует DomainAdapter и handleRequest() TCP-протокола:
// валидация, диапазоны и коды ошибок не дублируются, RPC-слой
// только перекладывает результат в protobuf-ответы и статусы gRPC.

#include "net/protocol.hpp"
#include "dispatcher/TrainerService.hpp"
#include "trainer_service.grpc.pb.h"

#include <grpcpp/grpcpp.h>

#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {

std::vector<std::string> splitPipe(std::string_view s) {
    std::vector<std::string> parts;
    std::size_t pos = 0;
    while (true) {
        const auto sep = s.find('|', pos);
        if (sep == std::string_view::npos) {
            parts.emplace_back(s.substr(pos));
            break;
        }
        parts.emplace_back(s.substr(pos, sep - pos));
        pos = sep + 1;
    }
    return parts;
}

std::string joinTail(const std::vector<std::string>& parts, std::size_t from) {
    std::string out;
    for (std::size_t i = from; i < parts.size(); ++i) {
        if (i > from) out += '|';
        out += parts[i];
    }
    return out;
}

std::string formatDouble(double v) {
    std::ostringstream oss;
    oss << std::setprecision(17) << v;
    return oss.str();
}

grpc::StatusCode mapCode(const std::string& code) {
    if (code == "BAD_REQUEST" || code == "UNSUPPORTED_VERSION")
        return grpc::StatusCode::INVALID_ARGUMENT;
    if (code == "OUT_OF_RANGE") return grpc::StatusCode::OUT_OF_RANGE;
    if (code == "NOT_FOUND")    return grpc::StatusCode::NOT_FOUND;
    return grpc::StatusCode::INTERNAL;
}

class TrainerRpc final : public trainer::rpc::v1::TrainerService::Service {
public:
    explicit TrainerRpc(net::protocol::DomainAdapter adapter)
        : adapter_(std::move(adapter)) {}

    grpc::Status GetStatus(grpc::ServerContext*,
                           const trainer::rpc::v1::GetStatusRequest* request,
                           trainer::rpc::v1::GetStatusReply* reply) override {
        if (!adapter_.getStatus || !adapter_.getRevision)
            return {grpc::StatusCode::INTERNAL, "domain adapter is not configured"};
        reply->set_request_id(request->request_id());
        reply->set_revision(static_cast<std::uint64_t>(adapter_.getRevision()));
        reply->set_state(adapter_.getStatus());
        return grpc::Status::OK;
    }

    grpc::Status ApplyCommand(
        grpc::ServerContext*,
        const trainer::rpc::v1::ApplyCommandRequest* request,
        trainer::rpc::v1::ApplyCommandReply* reply) override {
        using trainer::rpc::v1::ApplyCommandRequest;
        reply->set_request_id(request->request_id());

        const std::string& cmd = request->command();
        std::string payload = "v1|" + request->request_id() + "|" + cmd;

        if (cmd == "PING") {
            // аргументов нет
        } else if (cmd == "SET_PARAM") {
            if (!request->has_parameter() || !request->has_value())
                return {grpc::StatusCode::INVALID_ARGUMENT,
                        "SET_PARAM needs parameter and value"};
            payload += "|" + request->parameter() + "|" + formatDouble(request->value());
        } else if (cmd == "SET_UNIT_STATUS") {
            if (!request->has_unit_id() || !request->has_status())
                return {grpc::StatusCode::INVALID_ARGUMENT,
                        "SET_UNIT_STATUS needs unit_id and status"};
            payload += "|" + std::to_string(request->unit_id()) + "|" + request->status();
        } else if (cmd == "ACK_ALERT") {
            if (!request->has_alert_id())
                return {grpc::StatusCode::INVALID_ARGUMENT, "ACK_ALERT needs alert_id"};
            payload += "|" + std::to_string(request->alert_id());
        } else {
            // неизвестная команда уйдёт в протокол и вернётся как BAD_REQUEST
        }

        // Тот же протокол, что у TCP-сервера: валидация и доменная мутация внутри.
        const std::string response =
            net::protocol::handleRequest(payload, adapter_);
        const auto parts = splitPipe(response);
        // формат ответа: v1|<id>|<code>|<message...>
        std::string code;
        std::string message;
        if (parts.size() >= 3 && parts[2] == "ERR") {
            // формат ошибки: v1|<id>|ERR|<code>|<message...>
            code = parts.size() >= 4 ? parts[3] : "INTERNAL_ERROR";
            message = parts.size() > 4 ? joinTail(parts, 4) : std::string();
        } else {
            code = parts.size() >= 3 ? parts[2] : "INTERNAL_ERROR";
            message = parts.size() > 3 ? joinTail(parts, 3) : std::string();
        }

        if (code == "OK") {
            reply->set_applied(true);
            reply->set_result_code("OK");
            reply->set_message(message);
            if (adapter_.getRevision)
                reply->set_revision(static_cast<std::uint64_t>(adapter_.getRevision()));
            return grpc::Status::OK;
        }

        reply->set_applied(false);
        reply->set_result_code(code);
        reply->set_message(message);
        if (adapter_.getRevision)
            reply->set_revision(static_cast<std::uint64_t>(adapter_.getRevision()));
        return {mapCode(code), message.empty() ? code : message};
    }

private:
    net::protocol::DomainAdapter adapter_;
};

grpc::Server* g_server = nullptr;

// Остановка по SIGINT/SIGTERM: Shutdown() будит Wait(), Wait() возвращает.
void handleSignal(int) {
    if (g_server != nullptr) g_server->Shutdown();
}

}  // namespace

int main(int argc, char** argv) {
    int port = 19094;
    if (argc > 1) port = std::atoi(argv[1]);

    // Потокобезопасный сервис (как в TCP-сервере): gRPC вызывает обработчики
    // из пула потоков, мьютекс TrainerService защищает состояние.
    dispatcher::TrainerService service;

    net::protocol::DomainAdapter adapter;
    adapter.getStatus = [&service]() { return service.statusText(); };
    adapter.getRevision = [&service]() { return service.revision(); };
    adapter.setUnitStatus =
        [&service](int unitId, const std::string& status) {
            return service.setUnitStatus(unitId, status);
        };
    adapter.setParam = [&service](const std::string& name, double value)
        -> net::protocol::ParamOutcome {
        using Result = dispatcher::DomainService::ParamResult;
        switch (service.setParam(name, value)) {
            case Result::Ok:               return net::protocol::ParamOutcome::Ok;
            case Result::UnknownParameter: return net::protocol::ParamOutcome::UnknownParameter;
            case Result::OutOfRange:       return net::protocol::ParamOutcome::OutOfRange;
        }
        return net::protocol::ParamOutcome::Ok;  // недостижимо, страховка -Wreturn
    };
    adapter.ackAlert = [&service](int alertId) -> net::protocol::AlertOutcome {
        using Result = dispatcher::DomainService::AlertResult;
        switch (service.ackAlert(alertId)) {
            case Result::Ok:           return net::protocol::AlertOutcome::Ok;
            case Result::NotFound:     return net::protocol::AlertOutcome::NotFound;
            case Result::AlreadyAcked: return net::protocol::AlertOutcome::AlreadyAcked;
        }
        return net::protocol::AlertOutcome::Ok;  // недостижимо, страховка -Wreturn
    };

    TrainerRpc rpcService(std::move(adapter));

    grpc::ServerBuilder builder;
    builder.AddListeningPort("127.0.0.1:" + std::to_string(port),
                             grpc::InsecureServerCredentials());
    builder.RegisterService(&rpcService);

    auto server = builder.BuildAndStart();
    if (!server) {
        std::cerr << "rpc server: cannot listen on port " << port << '\n';
        return 1;
    }
    g_server = server.get();

    std::signal(SIGINT, handleSignal);
    std::signal(SIGTERM, handleSignal);

    std::cout << "RPC LISTEN 127.0.0.1:" << port << '\n' << std::flush;
    server->Wait();
    std::cerr << "rpc server: done\n";
    return 0;
}
