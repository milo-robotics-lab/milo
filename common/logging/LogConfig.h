#pragma once

#include <spdlog/spdlog.h>
#include <string>
#include <unordered_map>

#include <typeindex>
#include <type_traits>
#include <functional>
#include <fmt/format.h>

namespace milo {

struct LogCode {
    std::type_index type;
    int value;

    template<typename E,
             typename = std::enable_if_t<std::is_enum_v<E>>>
    LogCode(E code)
        : type(typeid(E)),
          value(static_cast<int>(code)) {}

    bool operator==(const LogCode& other) const {
        return type == other.type && value == other.value;
    }
};

struct LogCodeHash {
    std::size_t operator()(const LogCode& code) const {
        return code.type.hash_code() ^
               (std::hash<int>{}(code.value) << 1);
    }
};

struct LogConfig {
    spdlog::level::level_enum level;
    std::string message;
};

using LogConfigMap = std::unordered_map<LogCode, LogConfig, LogCodeHash>;

}

template <>
struct fmt::formatter<milo::LogCode> {
    constexpr auto parse(fmt::format_parse_context& ctx) {
        return ctx.begin();
    }

    template <typename FormatContext>
    auto format(const milo::LogCode& code, FormatContext& ctx) const {
        return fmt::format_to(
            ctx.out(),
            "[{}:{}]",
            code.type.name(),
            code.value
        );
    }
};