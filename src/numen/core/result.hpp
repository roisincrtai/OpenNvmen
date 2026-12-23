#pragma once

#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

namespace numen {

enum class Errc {
    Failed,
    Invalid,
    NotFound,
    Exists,
    Io,
    Corrupt,
    Unsupported,
    OutOfMemory,
    OutOfRange,
    Cancelled,
    Busy,
};

constexpr std::string_view errcName(Errc code) {
    switch (code) {
    case Errc::Failed: return "failed";
    case Errc::Invalid: return "invalid";
    case Errc::NotFound: return "not found";
    case Errc::Exists: return "exists";
    case Errc::Io: return "input or output failed";
    case Errc::Corrupt: return "corrupt";
    case Errc::Unsupported: return "unsupported";
    case Errc::OutOfMemory: return "out of memory";
    case Errc::OutOfRange: return "out of range";
    case Errc::Cancelled: return "cancelled";
    case Errc::Busy: return "busy";
    }
    return "unknown";
}

struct Error {
    Errc code = Errc::Failed;
    std::string message;

    Error() = default;
    Error(Errc c, std::string m) : code(c), message(std::move(m)) {}
    explicit Error(std::string m) : message(std::move(m)) {}

    bool operator==(const Error &) const = default;
};

inline Error fail(std::string message) { return Error(Errc::Failed, std::move(message)); }
inline Error fail(Errc code, std::string message) { return Error(code, std::move(message)); }

[[noreturn]] inline void resultFatal(const Error &error) {
    std::fprintf(stderr, "numen: a result holding an error was used as a value: %s\n", error.message.c_str());
    std::abort();
}

template <class T>
class [[nodiscard]] Result {
public:
    static_assert(!std::is_same_v<std::remove_cvref_t<T>, Error>);

    Result(const T &value) : state_(std::in_place_index<0>, value) {}
    Result(T &&value) : state_(std::in_place_index<0>, std::move(value)) {}
    Result(Error error) : state_(std::in_place_index<1>, std::move(error)) {}
    template <class U>
        requires(std::is_constructible_v<T, U &&> && !std::is_same_v<std::remove_cvref_t<U>, T> &&
                 !std::is_same_v<std::remove_cvref_t<U>, Error> && !std::is_same_v<std::remove_cvref_t<U>, Result>)
    Result(U &&value) : state_(std::in_place_index<0>, std::forward<U>(value)) {}

    bool ok() const { return state_.index() == 0; }
    explicit operator bool() const { return ok(); }

    T &value() & {
        if (!ok()) resultFatal(std::get<1>(state_));
        return std::get<0>(state_);
    }
    const T &value() const & {
        if (!ok()) resultFatal(std::get<1>(state_));
        return std::get<0>(state_);
    }
    T &&value() && {
        if (!ok()) resultFatal(std::get<1>(state_));
        return std::move(std::get<0>(state_));
    }
    T &operator*() & { return value(); }
    const T &operator*() const & { return value(); }
    T &&operator*() && { return std::move(*this).value(); }
    T *operator->() { return &value(); }
    const T *operator->() const { return &value(); }

    template <class U>
    T valueOr(U &&fallback) const & {
        return ok() ? std::get<0>(state_) : static_cast<T>(std::forward<U>(fallback));
    }

    const Error &error() const {
        static const Error none;
        return ok() ? none : std::get<1>(state_);
    }

private:
    std::variant<T, Error> state_;
};

template <>
class [[nodiscard]] Result<void> {
public:
    Result() = default;
    Result(Error error) : error_(std::move(error)), failed_(true) {}

    bool ok() const { return !failed_; }
    explicit operator bool() const { return ok(); }
    void value() const {
        if (failed_) resultFatal(error_);
    }
    const Error &error() const { return error_; }

private:
    Error error_;
    bool failed_ = false;
};

using Status = Result<void>;

}
