// tools/codec_bench.cpp — шаг 8: сравнение размеров payload JSON vs Protobuf
#include "net/payload_codec.hpp"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace trainer::net;

namespace {

struct Row {
    const char* name;
    std::string canonical;
};

std::vector<Row> makeRows() {
    return {
        {"ping",            "v1|1|OK|PONG"},
        {"get_status_full", "v1|2|OK|revision=0;unit 1 RobotLine-1 zone=zone-A status=Available;unit 2 RobotLine-2 zone=zone-B status=Available;line_speed=50.0"},
        {"set_param_ack",   "v1|3|OK|line_speed=50.0"},
        {"error_unknown",   "v1|4|ERR|unknown_command|cmd=START2"},
        {"telemetry_long",  "v1|5|OK|source_id=robot-line-1.zone-A.temp-01;value=78.4;ts=1766600000"},
        {"telemetry_short", "v1|6|OK|source_id=01;value=78.4"},
        {"shutdown_ack",    "v1|7|OK|shutting_down"},
        {"error_bad_req",   "v1|8|ERR|bad_request|missing line_speed"},
        {"ping_long_id",    "v1|req-42-alpha|OK|PONG"},
        {"status_minimal",  "v1|9|OK|revision=7"},
        {"note_160",        "v1|10|OK|" + std::string(160, 'x')},
        {"ok_no_data",      "v1|11|OK"},
    };
}

void stats(const std::vector<size_t>& v, double& mean, double& sd) {
    mean = 0.0;
    for (size_t x : v) mean += static_cast<double>(x);
    mean /= static_cast<double>(v.size());
    sd = 0.0;
    for (size_t x : v) { double d = static_cast<double>(x) - mean; sd += d * d; }
    sd = std::sqrt(sd / static_cast<double>(v.size()));
}

}  // namespace

int main() {
    const std::vector<Row> rows = makeRows();
    std::vector<size_t> jsonSizes, protoSizes;

    std::printf("%-18s %7s %7s %7s\n", "message", "canon", "json", "proto");
    for (const Row& row : rows) {
        auto js = encodeResponsePayload(row.canonical, Codec::Json);
        auto pb = encodeResponsePayload(row.canonical, Codec::Protobuf);
        if (!js || !pb) {
            std::printf("%-18s ENCODE FAILED\n", row.name);
            return 1;
        }
        jsonSizes.push_back(js->size());
        protoSizes.push_back(pb->size());
        std::printf("%-18s %7zu %7zu %7zu\n",
                    row.name, row.canonical.size(), js->size(), pb->size());
    }

    double jm = 0, jsd = 0, pm = 0, psd = 0;
    stats(jsonSizes, jm, jsd);
    stats(protoSizes, pm, psd);
    std::printf("%-18s %7s %7.1f %7.1f\n", "avg", "-", jm, pm);
    std::printf("%-18s %7s %7.1f %7.1f\n", "stdev", "-", jsd, psd);
    std::printf("mean ratio json/proto: %.3f\n", jm / pm);
    return 0;
}
