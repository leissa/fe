#pragma once

#include <cassert>
#include <concepts>

#include <format>
#include <memory>
#include <type_traits>
#include <utility>

#include <fe/term.h>

namespace fe {

template<class T>
concept Nodeable = requires(T n) {
    T::Node;
    n.node();
};

/// Like Nodeable, but for a class that spans a *set* of node kinds instead of a single one.
/// Such a class declares `static constexpr bool isa_node(<node type>)` to decide membership.
/// This keeps RuntimeCast::isa from falling back to a `dynamic_cast` for abstract bases that merely group nodes.
template<class T>
concept NodeSetable = requires(T n) {
    { T::isa_node(n.node()) } -> std::convertible_to<bool>;
};

/// Inherit from this class for some nice `dynamic_cast`-style wrappers.
/// Each one deduces `this S& self` and yields a `const T*` if `self` is `const`.
class RuntimeCast {
public:
    /// `static_cast` with debug check.
    template<class T>
    auto as(this auto& self) {
        assert(isa_<T>(self));
        return cast_<T>(self);
    }

    /// `dynamic_cast`.
    /// If @p T isa fe::Nodeable, it will use `node()`, otherwise a `dynamic_cast`.
    template<class T>
    auto isa(this auto& self) {
        return isa_<T>(self);
    }

    /// Like as() but - instead of merely asserting via isa() in `Debug` builds - throws a `std::logic_error` with a
    /// formatted message when the cast fails.
    /// @p fmt / @p args describe what was expected: a plain string works, as does a fe::cite_string plus arguments.
    /// If `const S*` is `std::formattable`, the offending object is appended to the message as a `` `citation` ``.
    template<class T, class S, class... Args>
    auto expect(this S& self, cite_string<Args...> fmt, Args&&... args) {
        if (auto res = isa_<T>(self)) return res;
        auto what = format_cite(fmt, std::forward<Args>(args)...);
        if constexpr (std::formattable<const S*, char>)
            throwf("expected {}, but got `{}`", what, static_cast<const S*>(std::addressof(self)));
        else
            throwf("expected {}", what);
    }

private:
    template<class S, class T>
    using Like = std::conditional_t<std::is_const_v<S>, const T, T>;

    /// Goes through this base, so a sideways @p T fails at run time rather than at compile time, just like the
    /// `dynamic_cast`.
    template<class T, class S>
    static Like<S, T>* cast_(S& self) {
        return static_cast<Like<S, T>*>(static_cast<Like<S, RuntimeCast>*>(std::addressof(self)));
    }

    template<class T, class S>
    static Like<S, T>* isa_(S& self) {
        if constexpr (Nodeable<T>)
            return self.node() == T::Node ? cast_<T>(self) : nullptr;
        else if constexpr (NodeSetable<T>)
            return T::isa_node(self.node()) ? cast_<T>(self) : nullptr;
        else
            return dynamic_cast<Like<S, T>*>(std::addressof(self));
    }
};

} // namespace fe
