#ifndef SKYBLIP_TEST_SPOCK_DRIVER_H
#define SKYBLIP_TEST_SPOCK_DRIVER_H

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace skyblip::spock_driver {

inline bool find_string_field(const std::string& line, const std::string& key, std::string& out) {
    const std::string needle = "\"" + key + "\":\"";
    const size_t pos = line.find(needle);
    if (pos == std::string::npos) return false;
    const size_t start = pos + needle.size();
    const size_t end = line.find('"', start);
    if (end == std::string::npos) return false;
    out = line.substr(start, end - start);
    return true;
}

inline std::string action_name(const std::string& line) {
    std::string action;
    if (!find_string_field(line, "action", action)) return {};
    const size_t sep = action.rfind("::");
    return sep == std::string::npos ? action : action.substr(sep + 2);
}

inline std::string raw_args(const std::string& line) {
    const size_t pos = line.find("\"args\":[");
    if (pos == std::string::npos) return {};
    const size_t start = pos + 8;
    const size_t end = line.find(']', start);
    if (end == std::string::npos) return {};
    return line.substr(start, end - start);
}

inline std::string trim_quotes(const std::string& text) {
    size_t a = 0;
    while (a < text.size() && (text[a] == ' ' || text[a] == '"')) a++;
    size_t b = text.size();
    while (b > a && (text[b - 1] == ' ' || text[b - 1] == '"')) b--;
    return text.substr(a, b - a);
}

inline std::vector<std::string> split_args(const std::string& line) {
    const std::string body = raw_args(line);
    std::vector<std::string> tokens;
    if (body.empty()) return tokens;
    size_t i = 0;
    while (i <= body.size()) {
        size_t comma = body.find(',', i);
        if (comma == std::string::npos) comma = body.size();
        tokens.push_back(trim_quotes(body.substr(i, comma - i)));
        if (comma == body.size()) break;
        i = comma + 1;
    }
    return tokens;
}

inline bool arg_bool(const std::vector<std::string>& args, size_t index) {
    return index < args.size() && args[index] == "true";
}

inline int arg_int(const std::vector<std::string>& args, size_t index) {
    return index < args.size() ? std::atoi(args[index].c_str()) : 0;
}

template <typename ResetFn, typename StepFn, typename PrintFn>
int run(ResetFn&& on_reset, StepFn&& on_step, PrintFn&& on_print) {
    std::string line;
    while (std::getline(std::cin, line)) {
        std::string op;
        if (!find_string_field(line, "op", op)) continue;
        if (op == "quit") break;
        if (op == "reset") {
            on_reset();
            std::printf("{\"state\":");
            on_print();
            std::printf("}\n");
            std::fflush(stdout);
            continue;
        }
        if (op == "step") {
            on_step(action_name(line), split_args(line));
            std::printf("{\"outcome\":\"took\",\"state\":");
            on_print();
            std::printf(",\"saw\":[]}\n");
            std::fflush(stdout);
        }
    }
    return 0;
}

}

#endif
