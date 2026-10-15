# dispatcher_trainer_lab5

## Лабораторная работа 5

**Тема:** наследование, полиморфизм и интерфейсы в объектной модели диспетчерского тренажёра.

**Вариант D:** диспетчер роботизированной линии.

## Среда разработки

- VS Code и Docker Dev Container.
- C++20.
- CMake и Ninja.
- clangd и CodeLLDB.

## Сборка и запуск

Из корневого каталога проекта выполните:

```bash
cmake -S . -B build/debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug
./build/debug/dispatcher_trainer
```

В VS Code также можно использовать команды CMake: Configure, CMake: Build и Run Without Debugging.

## Описание предметной области

Объект наблюдения — роботизированная линия. Диспетчерская модель содержит объекты, описывающие роботов, зоны безопасности, пути движения, аварийные и предупредительные сообщения, а также AR-подсказки.

Основные классы:

- `ISystemElement` — общий абстрактный интерфейс элементов системы.
- `IVisualDescriptorProvider` — интерфейс получения визуального описания.
- `Robot` — робот и уровень заряда его батареи.
- `SafetyZone` — зона безопасности и её состояние.
- `RobotPath` — путь движения робота.
- `Alarm` — предупреждение или аварийное сообщение.
- `ARRobotHint` — AR-подсказка, связанная с конкретным роботом.
- `DispatcherModel` — хранение объектов и сбор их текстовых описаний.
- `VisualDescriptor` — структура визуального описания.
- `ConsoleVisualRenderer` — вывод визуальных описаний в консоль.

Вариант D предусматривает параметры `robot_count`, `task_queue`, `safety_zone_state` и `battery_level`. В текущей демонстрационной модели явно представлены состояние зоны безопасности и заряд батареи. `robot_count` и `task_queue` требуют отдельной реализации, если они должны быть представлены в рамках этой лабораторной.

Визуальные слои варианта D: `zone_map`, `robots`, `paths`, `alarms`, `ar_robot_marker`.

## Принципы реализации

- Используется общий интерфейс `ISystemElement`.
- Объекты хранятся через `std::unique_ptr<ISystemElement>`.
- Методы `summary()` вызываются полиморфно через базовый интерфейс.
- Визуальное описание отделено от доменной модели.
- Доменные классы не выполняют консольный ввод и вывод.
- AR-подсказка содержит идентификатор связанного робота.

## Схема классов

```mermaid
classDiagram
    class ISystemElement {
        <<interface>>
        +id() string
        +kind() string
        +status() string
        +summary() string
    }

    class IVisualDescriptorProvider {
        <<interface>>
        +toVisualDescriptor() VisualDescriptor
    }

    class Robot
    class SafetyZone
    class RobotPath
    class Alarm
    class ARRobotHint

    class DispatcherModel {
        -elements
        +addElement(element)
        +collectSummaries()
        +collectVisualDescriptors()
    }

    class VisualDescriptor {
        +elementId
        +visualKind
        +label
        +color
        +priority
    }

    class ConsoleVisualRenderer {
        +render(items)
    }

    ISystemElement <|.. Robot
    ISystemElement <|.. SafetyZone
    ISystemElement <|.. RobotPath
    ISystemElement <|.. Alarm
    ISystemElement <|.. ARRobotHint

    IVisualDescriptorProvider <|.. Robot
    IVisualDescriptorProvider <|.. SafetyZone
    IVisualDescriptorProvider <|.. RobotPath
    IVisualDescriptorProvider <|.. Alarm
    IVisualDescriptorProvider <|.. ARRobotHint

    DispatcherModel o-- ISystemElement
    IVisualDescriptorProvider ..> VisualDescriptor
    ConsoleVisualRenderer ..> VisualDescriptor
```

## Проверка работы

Сборка и запуск программы проверены. Консоль выводит сводки пяти объектов и визуальные описания.

Позднее связывание проверено через CodeLLDB: при выполнении `element->summary()` управление перешло в `Robot::summary()`.

## Результат

Реализована полиморфная объектная модель диспетчера роботизированной линии с отдельным интерфейсом визуального описания и AR-заготовкой.

Перед окончательным коммитом необходимо проверить все требования методички, включая проверку инвариантов конструкторов и наличие требуемых перечислений.