#include <iostream>
#include "trainer_logic.hpp"
int read_menu_item() {
 std::cout << "\n1. Показать состояние\n";
 std::cout << "2. Изменить нагрузку\n";
 std::cout << "3. Отправить команду диспетчера\n";
 std::cout << "4. Пересчитать состояние\n";
 std::cout << "0. Выход\n";
 std::cout << "Выбор: ";
 int item = -1;
 std::cin >> item;
 return item;
}
int main() {
 double load_percent = 62.0;
 bool connection_ok = true;
 int active_alerts = 1;
 SituationState state = calculate_state(load_percent, connection_ok, active_alerts);
 bool running = true;
 while (running) {
 int item = read_menu_item();
 switch (item) {
 case 1:
 print_status(load_percent, connection_ok, active_alerts, state);
 break;
 case 2:
 std::cout << "Новая нагрузка, %: ";
 std::cin >> load_percent;
 if (!is_load_valid(load_percent)) {
 std::cout << "Ошибка: значение должно быть от 0 до 100.\n";
load_percent = 100.0;
 }
 break;
 case 3:
 apply_command(DispatcherCommand::ReduceLoad, load_percent, connection_ok, active_alerts);
 break;
 case 4:
 state = calculate_state(load_percent, connection_ok, active_alerts);
 std::cout << "Состояние пересчитано.\n";
 break;
 case 0:
 running = false;
 break;
 default:
 std::cout << "Неизвестный пункт меню.\n";
 }
 }
}
