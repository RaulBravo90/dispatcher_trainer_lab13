#pragma once
#include <optional>
#include <string>

#include "net/codec_negotiation.hpp"  // ::net::Codec

namespace trainer::net {

// Codec объявлен в глобальном ::net (codec_negotiation.hpp); тянем его
// в trainer::net, чтобы сигнатуры ниже писались просто как Codec.
using ::net::Codec;

// Перевод payload кадра "провод <-> канонический текст" v1|request_id|CMD|args...
// Канонический текст — внутренняя модель протокола: IdempotencyCache и домен
// работают только с ним, JSON и Protobuf — взаимозаменяемые кодировки провода.
//
// decodeRequestPayload (сервер):
//   - JSON, strict: незнакомые поля отвергаются (schema_contract.md, п.3.1);
//   - Protobuf: разбор trainer.v1.CommandRequest в канонический текст.
//   Ошибка декодирования -> std::nullopt + готовый канонический ERR в errOut.
//
// encodeResponsePayload (сервер):
//   - канонический OK/ERR-ответ -> JSON-объект или trainer.v1.CommandResponse;
//   - токены-данные вида "k=v" (без ';' и одного '=') идут в data парами;
//   - прочие токены (PONG, составной "revision=0;...;line_speed=50.0") идут
//     в message одной строкой без искажений — обратное декодирование даёт
//     канонический текст символ в символ.
//   Ошибка формы канона -> std::nullopt + причина в errOut.
//
// encodeRequestPayload (клиент):
//   - канонический запрос -> JSON-объект или trainer.v1.CommandRequest.
//
// decodeResponsePayload (клиент):
//   - провод -> канонический текст ответа для вывода; в protobuf/JSON-режиме
//     канонический текст, пришедший по проводу, проходит напрямую (легаси).
std::optional<std::string> decodeRequestPayload(const std::string& payload,
                                                Codec codec,
                                                std::string* errOut = nullptr);
std::optional<std::string> encodeResponsePayload(const std::string& canonicalResponse,
                                                 Codec codec,
                                                 std::string* errOut = nullptr);
std::optional<std::string> encodeRequestPayload(const std::string& canonicalRequest,
                                                Codec codec,
                                                std::string* errOut = nullptr);
std::optional<std::string> decodeResponsePayload(const std::string& payload,
                                                 Codec codec,
                                                 std::string* errOut = nullptr);

} // namespace trainer::net
