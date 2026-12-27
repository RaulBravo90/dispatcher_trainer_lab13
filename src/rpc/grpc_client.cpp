// Модуль 4, ЛР7: gRPC-клиент с негативной матрицей и deadline.
// Проверяет маппинг кодов протокола на статусы gRPC и показывает
// неоднозначность DEADLINE_EXCEEDED (выполнена ли мутация — неизвестно).

#include "trainer_service.grpc.pb.h"

#include <grpcpp/grpcpp.h>

#include <chrono>
#include <iostream>
#include <memory>
#include <string>

using trainer::rpc::v1::ApplyCommandReply;
using trainer::rpc::v1::ApplyCommandRequest;
using trainer::rpc::v1::GetStatusReply;
using trainer::rpc::v1::GetStatusRequest;
using trainer::rpc::v1::TrainerService;

namespace {

std::string statusName(grpc::StatusCode code) {
    switch (code) {
        case grpc::StatusCode::OK:                return "OK";
        case grpc::StatusCode::INVALID_ARGUMENT:  return "INVALID_ARGUMENT";
        case grpc::StatusCode::OUT_OF_RANGE:      return "OUT_OF_RANGE";
        case grpc::StatusCode::NOT_FOUND:         return "NOT_FOUND";
        case grpc::StatusCode::DEADLINE_EXCEEDED: return "DEADLINE_EXCEEDED";
        case grpc::StatusCode::UNAVAILABLE:       return "UNAVAILABLE";
        default: return "OTHER(" + std::to_string(static_cast<int>(code)) + ")";
    }
}

int g_passed = 0, g_failed = 0;

void check(bool ok, const std::string& what, const std::string& detail) {
    if (ok) { ++g_passed; std::cout << "  PASS " << what << " (" << detail << ")\n"; }
    else    { ++g_failed; std::cout << "  FAIL " << what << " (" << detail << ")\n"; }
}

}  // namespace

int main(int argc, char** argv) {
    const std::string target = argc > 1 ? argv[1] : "127.0.0.1:19094";
    auto channel = grpc::CreateChannel(target, grpc::InsecureChannelCredentials());
    auto stub = TrainerService::NewStub(channel);

    std::cout << "target " << target << "\n";

    // 1. PING -> OK
    {
        ApplyCommandRequest req; req.set_request_id("c1"); req.set_command("PING");
        grpc::ClientContext ctx; ApplyCommandReply rep;
        const grpc::Status st = stub->ApplyCommand(&ctx, req, &rep);
        check(st.ok() && rep.result_code() == "OK", "PING",
              statusName(st.error_code()) + " result=" + rep.result_code());
    }

    // 2. GET_STATUS -> снимаем базовую ревизию
    std::uint64_t rev0 = 0;
    {
        GetStatusRequest req; req.set_request_id("c2");
        grpc::ClientContext ctx; GetStatusReply rep;
        const grpc::Status st = stub->GetStatus(&ctx, req, &rep);
        rev0 = rep.revision();
        check(st.ok() && !rep.state().empty(), "GET_STATUS",
              statusName(st.error_code()) + " revision=" + std::to_string(rev0));
        std::cout << "  state: " << rep.state() << "\n";
    }

    // 3. SET_PARAM line_speed=42 -> OK, ревизия растёт на 1
    {
        ApplyCommandRequest req; req.set_request_id("c3");
        req.set_command("SET_PARAM"); req.set_parameter("line_speed"); req.set_value(42.0);
        grpc::ClientContext ctx; ApplyCommandReply rep;
        const grpc::Status st = stub->ApplyCommand(&ctx, req, &rep);
        check(st.ok() && rep.applied() && rep.revision() == rev0 + 1, "SET_PARAM 42",
              statusName(st.error_code()) + " revision=" + std::to_string(rep.revision()));
    }

    // 4. SET_PARAM line_speed=150 -> OUT_OF_RANGE, ревизия не меняется
    {
        ApplyCommandRequest req; req.set_request_id("c4");
        req.set_command("SET_PARAM"); req.set_parameter("line_speed"); req.set_value(150.0);
        grpc::ClientContext ctx; ApplyCommandReply rep;
        const grpc::Status st = stub->ApplyCommand(&ctx, req, &rep);
        // При не-OK статусе тело ответа не доставляется: смысл ошибки
        // несёт сам статус, поля rep остаются пустыми.
        check(st.error_code() == grpc::StatusCode::OUT_OF_RANGE,
              "SET_PARAM 150 rejected", statusName(st.error_code()));
    }

    // 5. SET_UNIT_STATUS id=999 -> NOT_FOUND
    {
        ApplyCommandRequest req; req.set_request_id("c5");
        req.set_command("SET_UNIT_STATUS"); req.set_unit_id(999);
        req.set_status("maintenance");
        grpc::ClientContext ctx; ApplyCommandReply rep;
        const grpc::Status st = stub->ApplyCommand(&ctx, req, &rep);
        check(st.error_code() == grpc::StatusCode::NOT_FOUND, "unit 999 -> NOT_FOUND",
              statusName(st.error_code()));
    }

    // 6. пустой request_id -> INVALID_ARGUMENT
    {
        ApplyCommandRequest req; req.set_request_id(""); req.set_command("PING");
        grpc::ClientContext ctx; ApplyCommandReply rep;
        const grpc::Status st = stub->ApplyCommand(&ctx, req, &rep);
        check(st.error_code() == grpc::StatusCode::INVALID_ARGUMENT,
              "empty request_id -> INVALID_ARGUMENT", statusName(st.error_code()));
    }

    // 6b. неизвестная команда -> управляемый отказ без мутации
    {
        ApplyCommandRequest req; req.set_request_id("c9");
        req.set_command("BOOM");
        grpc::ClientContext ctx; ApplyCommandReply rep;
        const grpc::Status st = stub->ApplyCommand(&ctx, req, &rep);
        check(st.error_code() == grpc::StatusCode::INVALID_ARGUMENT,
              "unknown command -> INVALID_ARGUMENT", statusName(st.error_code()));
    }

    // 7. UNAVAILABLE: порт, где никто не слушает
    {
        auto dead = TrainerService::NewStub(grpc::CreateChannel(
            "127.0.0.1:19099", grpc::InsecureChannelCredentials()));
        ApplyCommandRequest req; req.set_request_id("c6"); req.set_command("PING");
        grpc::ClientContext ctx; ApplyCommandReply rep;
        const grpc::Status st = dead->ApplyCommand(&ctx, req, &rep);
        check(st.error_code() == grpc::StatusCode::UNAVAILABLE ||
                  st.error_code() == grpc::StatusCode::DEADLINE_EXCEEDED,
              "closed port -> UNAVAILABLE", statusName(st.error_code()));
    }

    // 8. Deadline 1 мс на валидную мутацию -> DEADLINE_EXCEEDED (или успела)
    {
        ApplyCommandRequest req; req.set_request_id("c7");
        req.set_command("SET_PARAM"); req.set_parameter("line_speed"); req.set_value(55.0);
        grpc::ClientContext ctx;
        ctx.set_deadline(std::chrono::system_clock::now() + std::chrono::milliseconds(1));
        ApplyCommandReply rep;
        const grpc::Status st = stub->ApplyCommand(&ctx, req, &rep);
        check(st.error_code() == grpc::StatusCode::DEADLINE_EXCEEDED ||
                  st.ok(),
              "1ms deadline", statusName(st.error_code()));

        // Неоднозначность: по таймауту нельзя утверждать, применился ли SET.
        GetStatusRequest gs; gs.set_request_id("c8");
        grpc::ClientContext gctx; GetStatusReply grep;
        const grpc::Status gst = stub->GetStatus(&gctx, gs, &grep);
        std::cout << "  after deadline: revision=" << grep.revision()
                  << " (проверка, применилась ли мутация)\n";
        if (gst.ok() && grep.revision() == rev0 + 2)
            std::cout << "  => мутация ДОШЛА до сервера, клиент лишь не получил ответ\n";
        else
            std::cout << "  => мутация не применилась (запрос не успел уйти)\n";
    }

    std::cout << "summary: " << g_passed << " passed, " << g_failed << " failed\n";
    return g_failed == 0 ? 0 : 1;
}
