#pragma once

#include "net/codec_negotiation.hpp"
// --- Модуль 4, ЛР6: кодек сессии, общий для сервера ---
// Сервер однопоточный (event loop работает из одного потока), поэтому
// кодек сессии хранится в одном глобальном месте: tcp_server задаёт его
// после разбора аргументов, event loop читает при обработке каждого кадра.
// Если когда-нибудь появятся потоки — заменить на поле EventLoop.

#include "net/codec_negotiation.hpp"

namespace trainer::net {

inline ::net::Codec& sessionCodec() {
    static ::net::Codec codec = ::net::Codec::Json;
    return codec;
}

}  // namespace trainer::net
