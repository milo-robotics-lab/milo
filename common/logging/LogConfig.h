#pragma once

#include <spdlog/spdlog.h>
#include <string>
#include <unordered_map>
#include <cxxabi.h>
#include <cstdlib>
#include <memory>
#include <magic_enum/magic_enum.hpp>
#include <string>

#include <typeindex>
#include <type_traits>
#include <functional>
#include <fmt/format.h>

namespace milo {

struct LogCode {
    std::type_index type;
    int value;
    std::string name;

    template <typename Enum,
              typename = std::enable_if_t<std::is_enum_v<Enum>>>
    LogCode(Enum code)
        : type(typeid(Enum)),
          value(static_cast<int>(code)),
          name(magic_enum::enum_name(code))
    {}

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
            "{}",
            code.name
        );
    }
};
