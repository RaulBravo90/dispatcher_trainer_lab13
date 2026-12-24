#include <nlohmann/json.hpp>
#include <iostream>
#include <cmath>

int main() {
    const auto j = nlohmann::json::parse(
        R"({"source_id":"sensor-A","sequence":4,"parameter":"load","value":72.5})");

    if (!j.is_object()
        || !j.contains("source_id") || !j["source_id"].is_string()
        || !j.contains("sequence")  || !j["sequence"].is_number_unsigned()
        || !j.contains("parameter") || !j["parameter"].is_string()
        || !j.contains("value")     || !j["value"].is_number()
        || !std::isfinite(j["value"].get<double>()))
        return 1;

    std::cout << j["source_id"].get<std::string>() << " "
              << j["value"].get<double>() << '\n';
    return 0;
}
