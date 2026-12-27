#include "trainer_service.grpc.pb.h"
#include <grpcpp/grpcpp.h>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <mutex>

namespace rpc = trainer::rpc::v1;

class DemoService final : public rpc::TrainerService::Service {
  std::mutex mutex_;
  double load_ = 50.0;
  std::uint64_t revision_ = 0;

public:
  grpc::Status GetStatus(grpc::ServerContext*,
                         const rpc::GetStatusRequest* q,
                         rpc::GetStatusReply* r) override {
    if (q->request_id().empty())
      return {grpc::StatusCode::INVALID_ARGUMENT, "request_id"};
    std::lock_guard lock(mutex_);
    r->set_request_id(q->request_id());
    r->set_revision(revision_);
    r->set_state(load_ >= 75.0 ? "Warning" : "Normal");
    return grpc::Status::OK;
  }

  grpc::Status ApplyCommand(grpc::ServerContext*,
                            const rpc::ApplyCommandRequest* q,
                            rpc::ApplyCommandReply* r) override {
    if (q->request_id().empty() || q->command() != "SET_PARAM" || !q->has_value() || q->parameter() != "line_speed")
      return {grpc::StatusCode::INVALID_ARGUMENT, "request"};
    if (!std::isfinite(q->value()) || q->value() < 0 || q->value() > 100)
      return {grpc::StatusCode::OUT_OF_RANGE, "value"};
    std::lock_guard lock(mutex_);
    load_ = q->value();
    ++revision_;
    r->set_request_id(q->request_id());
    r->set_applied(true);
    r->set_revision(revision_);
    r->set_result_code("OK");
    return grpc::Status::OK;
  }
};

int main() {
  DemoService demo;
  grpc::ServerBuilder builder;
  builder.AddListeningPort("127.0.0.1:19094",
                           grpc::InsecureServerCredentials());
  builder.RegisterService(&demo);
  auto server = builder.BuildAndStart();
  if (!server) return 1;
  std::cout << "LISTEN 127.0.0.1:19094\n" << std::flush;
  server->Wait();
}
