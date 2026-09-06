#pragma once
#include <string>
#include <vector>
#include "trainer/model.hpp"

// КЭШ И ТИПЫ ДАННЫХ БЕРУТСЯ ИЗ MODEL.HPP, СТРУКТУРУ ТУТ ЗАНОВО ПИСАТЬ НЕЛЬЗЯ
using EventLog = std::vector<EventRecord>;

void addEvent(EventLog& log, const std::string& severity, const std::string& source, const std::string& message);
void printEventLog(const EventLog& log);
void checkParametersAndLogWarnings(const ParameterList& parameters, EventLog& log);