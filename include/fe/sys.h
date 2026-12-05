#pragma once

#include <cstdint>

#include <array>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace fe::sys {

#ifdef _WIN32
static constexpr auto Which         = "where";
static constexpr auto Path_Sep      = ';';
static constexpr auto Path_Sep_word = "semicolon";
static constexpr auto Path_Sep_Word = "Semicolon";
#else
/// Name of the command that locates an executable on this platform.
static constexpr auto Which = "which";
/// Separates the entries of a `PATH`-like environment variable on this platform; Windows needs `;`, Unix `:`.
static constexpr auto Path_Sep      = ':';
static constexpr auto Path_Sep_word = "colon";
static constexpr auto Path_Sep_Word = "Colon";
#endif

/// Path of the executable or dynamic library that contains @p addr.
/// Pass the address of a function of your own to find out where *you* have been loaded from.
/// @returns `std::nullopt` if an error occurred or the platform is not supported.
std::optional<std::filesystem::path> path_to_lib(const void* addr);

/// Executes command @p cmd.
/// @returns the output as string.
std::string exec(std::string cmd);

/// Locates @p cmd via sys::which; the resulting path may not exist.
std::string find_cmd(std::string cmd);

/// Thrown by sys::require_cmd when a command cannot be located on the system.
class CmdNotFound : public std::logic_error {
public:
    CmdNotFound(const std::string& s)
        : std::logic_error(s) {}
};

/// Locates @p name on the system or throws CmdNotFound.
std::string require_cmd(std::string_view name);

/// Wraps `std::system` and makes the return value usable.
int system(std::string cmd);

/// Runs @p cmd via sys::system and throws if it exits with a non-zero status.
void require_run(const std::string& cmd);

/// Wraps sys::system and puts `.exe` at the back (Windows) and `./` at the front (otherwise) of @p cmd.
int run(std::string cmd, std::string args = {});

/// Executes the x86 instruction `cpuid` with @p leaf (`eax`) and subleaf 0 (`ecx`).
/// @returns `eax`, `ebx`, `ecx`, and `edx`, or `std::nullopt` if the host is no x86-64.
std::optional<std::array<uint32_t, 4>> cpuid(uint32_t leaf);

/// Returns the @p path as `std::string` and escapes all whitespaces with backslash.
std::string escape(const std::filesystem::path& path);

/// Reports a failed `assert`, a debug CRT check, `abort`, and a crash on `stderr` rather than in a modal dialog.
/// Call it first thing in `main` of every tool and test that may run unattended, e.g. in CI.
/// A no-op except on Windows.
void headless();

} // namespace fe::sys
