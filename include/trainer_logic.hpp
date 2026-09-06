#pragma once
enum class SituationState {
 Normal,
 Warning,
 Emergency
};
enum class DispatcherCommand {
 None,
 AcknowledgeAlert,
 ReduceLoad,
 RestoreConnection,
 ResetScenario
};
bool is_load_valid(double load_percent);
SituationState calculate_state(double load_percent,
 bool connection_ok,
int active_alerts);
void print_state(SituationState state);
void print_status(double load_percent,
 bool connection_ok,
 int active_alerts,
 SituationState state);
void apply_command(DispatcherCommand command,
 double& load_percent,
bool& connection_ok,
int& active_alerts);
