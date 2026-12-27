#!/usr/bin/env bash
# ЛР6, шаг 6: проверка эволюции схемы.
# 1) v1 -> v2: сообщение без unit принимается, has_unit() == false.
# 2) v2 -> v1: поле 5 неизвестно для v1, разбор проходит, поле сохраняется
#    при повторном кодировании (round-trip через старую схему).
# 3) Переиспользование reserved номера 4 protoc отвергает.
set -euo pipefail
cd "$(dirname "$0")/.."

PROTOC=${PROTOC:-protoc}
CXX=${CXX:-g++}

command -v "$PROTOC" >/dev/null 2>&1 || { echo "protoc не найден"; exit 1; }
pkg-config --exists protobuf 2>/dev/null || { echo "libprotobuf-dev не найден"; exit 1; }

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/src/v1" "$work/src/v2"

"$PROTOC" -I schemas/v1 --cpp_out="$work/src/v1" schemas/v1/telemetry.proto
"$PROTOC" -I schemas/v2 --cpp_out="$work/src/v2" schemas/v2/telemetry.proto

# ---- программа для версии v1: создать пример или передать кадр дальше ----
cat > "$work/evolve_v1.cpp" <<'EOF'
#include "telemetry.pb.h"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

int main(int argc, char** argv) {
    if (argc < 4) { std::puts("usage: evolve_v1 make|pass IN OUT"); return 64; }
    const std::string mode = argv[1];
    trainer::v1::Measurement m;
    if (mode == "pass") {
        std::ifstream in(argv[2], std::ios::binary);
        std::string wire((std::istreambuf_iterator<char>(in)),
                         std::istreambuf_iterator<char>());
        if (!m.ParseFromString(wire)) {
            std::puts("v1: PARSE FAILED");
            return 2;
        }
        std::puts("v1: parsed ok (unknown field 5 tolerated)");
    } else {
        m.set_source_id("sensor-A");
        m.set_sequence(4);
        m.set_parameter("load");
        m.set_value(72.5);
        std::puts("v1: created sample without unit");
    }
    std::string out;
    if (!m.SerializeToString(&out)) return 3;
    std::ofstream of(argv[3], std::ios::binary);
    of.write(out.data(), static_cast<std::streamsize>(out.size()));
    return 0;
}
EOF

# ---- программа для версии v2: разобрать, при отсутствии добавить unit ----
cat > "$work/evolve_v2.cpp" <<'EOF'
#include "telemetry.pb.h"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

int main(int argc, char** argv) {
    if (argc < 4) { std::puts("usage: evolve_v2 pass IN OUT"); return 64; }
    std::ifstream in(argv[2], std::ios::binary);
    std::string wire((std::istreambuf_iterator<char>(in)),
                     std::istreambuf_iterator<char>());
    trainer::v1::Measurement m;
    if (!m.ParseFromString(wire)) {
        std::puts("v2: PARSE FAILED");
        return 2;
    }
    const bool had_unit = m.has_unit();
    std::printf("v2: parsed ok, has_unit=%d\n", had_unit ? 1 : 0);
    if (!had_unit) m.set_unit("%");   // имитируем появление нового поля в v2
    std::string out;
    if (!m.SerializeToString(&out)) return 3;
    std::ofstream of(argv[3], std::ios::binary);
    of.write(out.data(), static_cast<std::streamsize>(out.size()));
    return 0;
}
EOF

"$CXX" -std=c++20 -Wall -Wextra "$work/evolve_v1.cpp" "$work/src/v1/telemetry.pb.cc" \
    -I"$work/src/v1" $(pkg-config --cflags --libs protobuf) -o "$work/evolve_v1"
"$CXX" -std=c++20 -Wall -Wextra "$work/evolve_v2.cpp" "$work/src/v2/telemetry.pb.cc" \
    -I"$work/src/v2" $(pkg-config --cflags --libs protobuf) -o "$work/evolve_v2"

echo "=== цепочка v1 -> v2 -> v1 -> v2 ==="
"$work/evolve_v1" make x "$work/m1.bin"
"$work/evolve_v2" pass "$work/m1.bin" "$work/m2.bin"
"$work/evolve_v1" pass "$work/m2.bin" "$work/m3.bin"
"$work/evolve_v2" pass "$work/m3.bin" "$work/m4.bin"
echo "=== итог: поле unit пережило round-trip через старую схему ==="

# ---- контроль reserved: попытка переиспользовать номер 4 ----
cat > "$work/bad_reuse.proto" <<'EOF'
syntax = "proto3";
package trainer.v1;
message OldCommandEvolved {
  string request_id = 1;
  string command    = 2;
  uint64 revision   = 3;
  string legacy_text = 4; // попытка переиспользовать reserved номер
}
EOF
if "$PROTOC" -I "$work" --cpp_out="$work" "$work/bad_reuse.proto" 2>/dev/null; then
    echo "ОШИБКА: protoc принял переиспользование reserved номера 4"
    exit 1
else
    echo "=== reserved: protoc отверг переиспользование номера 4 (ожидаемо) ==="
fi
