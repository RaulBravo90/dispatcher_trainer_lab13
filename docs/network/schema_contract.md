# Схема сообщений (вариант D) — контракт сериализации

Формат канала: кадр (4 байта длины big-endian) + payload в JSON или Protobuf.
Обе кодировки описывают одну и ту же доменную модель; валидация — общая.

## 1. Сообщения

### Measurement (телеметрия)
| Поле | Тип | Требования |
|---|---|---|
| source_id | string | 1..64 символа, [A-Za-z0-9._-] |
| sequence | uint64 | >= 1 (0 зарезервирован) |
| parameter | enum | line_speed \| battery_level \| robot_count \| task_queue |
| value | double | конечное, диапазон по таблице ниже |
| unit | string, опционально | "mm/s" \| "%" \| "pcs" (должен соответствовать parameter) |
| timestamp_ms | uint64, опционально | монотонность не проверяется кодеком |

### Request (команда)
| Поле | Тип | Требования |
|---|---|---|
| request_id | string | 1..64 символа, непустой |
| command | enum | PING \| GET_STATUS \| SET_UNIT_STATUS \| SET_PARAM \| ACK_ALERT |
| args | array of string | по команде (см. protocol_v1.md) |

### Response (ответ)
| Поле | Тип | Требования |
|---|---|---|
| request_id | string | повторяет запрос |
| status | enum | ok \| error |
| code | string, при error | BAD_REQUEST \| OUT_OF_RANGE \| NOT_FOUND \| CONFLICT \| INTERNAL_ERROR |
| data | object, опционально | тело ответа (status, revision, ...) |

## 2. Диапазоны домена (вариант D)
| parameter | Мин. | Макс. | unit |
|---|---|---|---|
| line_speed | 0.0 | 1000.0 | mm/s |
| battery_level | 0.0 | 100.0 | % |
| robot_count | 0 | 64 | pcs |
| task_queue | 0 | 10000 | pcs |

unit_status: available \| maintenance \| offline (из protocol v1).

## 3. Правила валидации (единые для обеих кодировок)
1. Кадр обязан разобраться целиком; незнакомые поля JSON отвергаются (strict).
2. Числа: только конечные значения; NaN/Inf — отклонение.
3. Нарушение диапазона/enum/длины строки — ошибка валидации, кадр не проходит в домен.
4. Кодек не мутирует домен; домен не знает о кодировке (разделение слоёв).
