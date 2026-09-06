#include <iostream>
#include "trainer/model.hpp"
#include "trainer/log.hpp"
#include "trainer/commands.hpp"

int main() {
    ParameterList parameters = {
        {"route_load", 45.0, 0.0, 100.0, "%"},
        {"active_units", 6.0, 0.0, 20.0, "ед."},
        {"communication_quality", 92.0, 50.0, 100.0, "%"}
    };
    EventLog log;
    addEvent(log, "INFO", "system", "тренажер запущен");

    std::string line;
    bool running = true;

    while (running) {
        std::cout << "dispatcher> ";
        if (!std::getline(std::cin, line)) break;

        auto tokens = splitCommand(line);
        if (tokens.empty()) continue;

        const std::string& command = tokens[0];

       // ВСТАВЬТЕ ЭТОТ БЛОК ДЛЯ HELP В САМОЕ НАЧАЛО:
        if (command == "help") {
            std::cout << "Доступные команды:\n"
                      << "  help                                 - Показать справку\n"
                      << "  status                               - Показать текущие параметры\n"
                      << "  set <параметр> <значение>            - Изменить значение параметра\n"
                      << "  log                                  - Показать журнал событий\n"
                      << "  visual                               - Показать доступные слои\n"
                      << "  exit                                 - Завершить программу\n";
        }  if (command == "status") {
            printParameters(parameters);
        } else if (command == "log") {
            printEventLog(log);
        } else if (command == "visual") {
            for (const auto& layer : visualLayerNames()) {
                std::cout << "  - " << layer << "\n";
            }
        } else if (command == "set") {
            if (tokens.size() != 3) {
                std::cout << "Формат: set <parameter> <value>\n";
                continue;
            }
            try {
                double val = std::stod(tokens[2]);
                if (setParameter(parameters, tokens[1], val)) {
                    addEvent(log, "INFO", tokens[1], "изменено на " + tokens[2]);
                    checkParametersAndLogWarnings(parameters, log);
                } else {
                    std::cout << "Параметр не найден.\n";
                }
            } catch (...) {
                std::cout << "Ошибка: некорректное число.\n";
            }
        } else if (command == "exit") {
            running = false;
        }   else {
            std::cout << "Неизвестная команда. Введите help.\n";
            addEvent(log, "ERROR", "command", "неизвестная команда: " + command);
        }
    }
    return 0;
}
