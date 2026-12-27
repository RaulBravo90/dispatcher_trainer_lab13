#pragma once
#include "net/frame.hpp"
#include "net/protocol.hpp"
#include "net/unique_fd.hpp"

#include <cstdint>
#include <string>

namespace net {

void diagnose(const char* op, int err);
UniqueFd listenTcp(std::uint16_t port);
UniqueFd connectTcp(const std::string& host, std::uint16_t port);
void serveOneClient(UniqueFd&& peer, const protocol::DomainAdapter& domain);

}  // namespace net

