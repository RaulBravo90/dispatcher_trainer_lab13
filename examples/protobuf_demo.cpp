#include "telemetry.pb.h"
#include <iostream>
#include <string>

int main() {
    trainer::v1::Measurement src;
    src.set_source_id("sensor-A");
    src.set_sequence(4);
    src.set_parameter("load");
    src.set_value(72.5);
    src.set_unit("%");

    std::string wire;
    if (!src.SerializeToString(&wire)) return 1;

    trainer::v1::Measurement dst;
    if (!dst.ParseFromString(wire) || dst.source_id().empty()) return 2;

    std::cout << dst.source_id() << " "
              << dst.sequence() << " "
              << dst.parameter() << " "
              << dst.value() << " "
              << (dst.has_unit() ? dst.unit() : "-") << '\n';
    return 0;
}
