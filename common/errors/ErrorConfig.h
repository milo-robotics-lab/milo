#pragma once

#include <spdlog/spdlog.h>
#include <string>
#include <unordered_map>

#include <typeindex>
#include <type_traits>
#include <functional>
#include <fmt/format.h>

namespace milo {

struct ErrorCode {
    std::type_index type;
    int value;

    template<typename E,
             typename = std::enable_if_t<std::is_enum_v<E>>>
    ErrorCode(E code)
        : type(typeid(E)),
          value(static_cast<int>(code)) {}

    bool operator==(const ErrorCode& other) const {
        return type == other.type && value == other.value;
    }
};

struct ErrorCodeHash {
    std::size_t operator()(const ErrorCode& code) const {
        return code.type.hash_code() ^
               (std::hash<int>{}(code.value) << 1);
    }
};

struct ErrorConfig {
    spdlog::level::level_enum level;
    std::string message;
    bool notify_user = false;
};

using ErrorConfigMap = std::unordered_map<ErrorCode, ErrorConfig, ErrorCodeHash>;

}

template <>
struct fmt::formatter<milo::ErrorCode> {
    constexpr auto parse(fmt::format_parse_context& ctx) {
        return ctx.begin();
    }

    template <typename FormatContext>
    auto format(const milo::ErrorCode& code, FormatContext& ctx) const {
        return fmt::format_to(
            ctx.out(),
            "[{}:{}]",
            code.type.name(),
            code.value
        );
    }
};