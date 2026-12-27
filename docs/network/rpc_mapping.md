# Соответствие TCP-протокола и RPC (ЛР7)

Базовая точка переиспользования: разбор команд живёт в `src/net/protocol.cpp`
(`dispatch()`), домен подключён через `DomainAdapter`
(`include/net/protocol.hpp`). RPC-сервер использует тот же `DomainAdapter`,
что и TCP-сервер: предметная логика не дублируется.

| Прикладной запрос (TCP) | RPC-метод | Доменная функция (реальная) | Ответ RPC |
|---|---|---|---|
| `v1\|<id>\|PING\|` | `ApplyCommand(command="PING")` | `protocol::dispatch` — passthrough | `ApplyCommandReply{result_code="OK"}` |
| `v1\|<id>\|GET_STATUS\|` | `GetStatus` | `domain.getStatus()` + `domain.getRevision()` | `GetStatusReply{revision, state}` |
| `v1\|<id>\|SET_UNIT_STATUS\|<unit_id>\|<status>` | `ApplyCommand(command="SET_UNIT_STATUS", unit_id, status)` | `domain.setUnitStatus(unitId, status)` (валидация статуса — в протоколе, до мутации) | `ApplyCommandReply{applied, revision, result_code}` |
| `v1\|<id>\|SET_PARAM\|<name>\|<value>` | `ApplyCommand(command="SET_PARAM", parameter, value)` | `domain.setParam(name, value)` (диапазон 0..100 проверен в протоколе) + `domain.getRevision()` | `ApplyCommandReply{applied, revision, result_code}` |
| `v1\|<id>\|ACK_ALERT\|<alert_id>` | `ApplyCommand(command="ACK_ALERT", alert_id)` | `domain`-обработчик ACK (уточняется на Шаге 4) | `ApplyCommandReply{applied, revision, result_code}` |

## Сопоставление кодов ошибок

| Код TCP-протокола | gRPC-статус |
|---|---|
| `BAD_REQUEST`, `UNSUPPORTED_VERSION` | `INVALID_ARGUMENT` |
| `OUT_OF_RANGE` | `OUT_OF_RANGE` |
| `NOT_FOUND` | `NOT_FOUND` |
| `INTERNAL_ERROR` | `INTERNAL` |
| соединение недоступно | `UNAVAILABLE` |
| истёкший deadline | `DEADLINE_EXCEEDED` |

Пояснение из методички сохраняется: при `DEADLINE_EXCEEDED` нельзя утверждать,
выполнена ли мутация — ответ мог не дойти.
