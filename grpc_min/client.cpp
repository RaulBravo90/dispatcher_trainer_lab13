#include "trainer_service.grpc.pb.h"
#include <grpcpp/grpcpp.h>
#include <chrono>
#include <iostream>

namespace rpc = trainer::rpc::v1;

int main() {
  auto channel = grpc::CreateChannel("127.0.0.1:19094",
                                     grpc::InsecureChannelCredentials());
  auto stub = rpc::TrainerService::NewStub(channel);

  rpc::GetStatusRequest get;
  get.set_request_id("read-1");
  rpc::GetStatusReply read_reply;
  grpc::ClientContext ctx;
  ctx.set_deadline(std::chrono::system_clock::now() +
                   std::chrono::seconds(3));
  auto s = stub->GetStatus(&ctx, get, &read_reply);
  if (!s.ok()) { std::cerr << s.error_message() << '\n'; return 1; }
  std::cout << "GET " << read_reply.state() << '\n';

  rpc::ApplyCommandRequest cmd;
  cmd.set_request_id("set-1");
  cmd.set_command("SET_PARAM"); cmd.set_parameter("line_speed");
  cmd.set_value(82.0);
  rpc::ApplyCommandReply reply;
  grpc::ClientContext ctx2;
  ctx2.set_deadline(std::chrono::system_clock::now() +
                    std::chrono::seconds(3));
  s = stub->ApplyCommand(&ctx2, cmd, &reply);
  if (!s.ok()) { std::cerr << s.error_message() << '\n'; return 2; }
  std::cout << "SET " << reply.result_code()
            << " revision=" << reply.revision() << '\n';
  return 0;
}
