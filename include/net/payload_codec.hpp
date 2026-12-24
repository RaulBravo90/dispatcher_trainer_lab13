#pragma once
#include <optional>
#include <string>

#include "net/codec_negotiation.hpp"  // Codec

namespace trainer::net {

using ::net::Codec; // Codec из codec_negotiation.hpp (живёт в ::net)

// Перевод payload кадра "провод <-> канонический текст" v1|request_id|CMD|args...
// Канонический текст — внутренняя модель протокола: IdempotencyCache и домен
// работают только с ним, JSON и Protobuf — взаимозаменяемые кодировки провода.
//
// decodeRequestPayload:
//   - JSON, strict: незнакомые поля отвергаются (schema_contract.md, п.3.1);
//   - Protobuf: разбор trainer.v1.CommandRequest в канонический текст.
//   Ошибка декодирования -> std::nullopt + готовый канонический ERR-ответ в errOut.
//
// encodeResponsePayload:
//   - канонический OK/ERR-ответ -> JSON-объект или trainer.v1.CommandResponse.
//   Ошибка формы канона -> std::nullopt + причина в errOut.
std::optional<std::string> decodeRequestPayload(const std::string& payload,
                                                Codec codec,
                                                std::string* errOut = nullptr);
std::optional<std::string> encodeResponsePayload(const std::string& canonicalResponse,
                                                 Codec codec,
                                                 std::string* errOut = nullptr);

} // namespace trainer::net
