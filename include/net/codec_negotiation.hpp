#pragma once
// --- Модуль 4, ЛР6: выбор кодека сессии (JSON или Protobuf) ---
// Используется сервером и клиентом для разбора аргумента
// командной строки --codec=json|protobuf.

#include <optional>
#include <string>

namespace net {

enum class Codec {
    Json,
    Protobuf
};

// Разбирает аргумент вида "--codec=json" / "--codec=protobuf".
// При неверном значении возвращает nullopt — вызывающая сторона
// печатает usage и завершает работу с кодом 1.
inline std::optional<Codec> parseCodecArg(const std::string& arg) {
    if (arg == "--codec=json")     return Codec::Json;
    if (arg == "--codec=protobuf") return Codec::Protobuf;
    return std::nullopt;
}

// Человекочитаемое имя кодека — для баннера сервера и лога клиента.
inline const char* codecName(Codec c) {
    return c == Codec::Json ? "json" : "protobuf";
}

} // namespace net
