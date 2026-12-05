#include "fe/sys.h"

#include <cstdio>

#include <array>
#include <iostream>
#include <memory>

#include "fe/term.h"
#include "fe/utf8.h"

#ifdef _WIN32
#    include <windows.h>
#    ifdef _MSC_VER
#        include <crtdbg.h>
#    endif
#    include <cstdlib>
#    define popen  _popen
#    define pclose _pclose
#else // POSIX (macos / linux / BSD)
#    include <dlfcn.h>
#    include <sys/wait.h>
#endif

#if defined(__x86_64__) || defined(_M_X64)
#    ifdef _MSC_VER
#        include <intrin.h>
#    else
#        include <cpuid.h>
#    endif
#endif

using namespace std::string_literals;

namespace fs = std::filesystem;

namespace fe::sys {

std::optional<fs::path> path_to_lib([[maybe_unused]] const void* addr) {
#if defined(_WIN32)
    HMODULE mod = nullptr;
    auto flags  = GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT;
    if (!GetModuleHandleExW(flags, reinterpret_cast<LPCWSTR>(addr), &mod)) return {};

    std::wstring buf;
    buf.resize(512);
    while (true) {
        DWORD len = GetModuleFileNameW(mod, buf.data(), (DWORD)buf.size());
        if (len == 0) return {};

        if (len < buf.size() - 1) {
            buf.resize(len);
            break;
        }

        buf.resize(buf.size() * 2); // buffer too small
    }

    return fs::weakly_canonical(fs::path(buf));
#else // POSIX (macos / linux / BSD)
    Dl_info info;
    if (dladdr(addr, &info) == 0) return {};
    return fs::weakly_canonical(info.dli_fname);
#endif
}

// see https://stackoverflow.com/a/478960
std::string exec(std::string cmd) {
    using PipeCloser = int (*)(FILE*); // spell out type explicitly to get rid of warning
    if (auto pipe = std::unique_ptr<FILE, PipeCloser>(popen(cmd.c_str(), "r"), pclose)) {
        std::array<char, 128> buffer;
        std::string result;
        while (fgets(buffer.data(), buffer.size(), pipe.get()) != nullptr)
            result += buffer.data();
        return result;
    } else
        throwf("`popen()` failed");
}

std::string find_cmd(std::string cmd) {
    auto out = exec(Which + " "s + cmd);
    if (auto it = out.find('\n'); it != std::string::npos) out.erase(it);
    return out;
}

std::string require_cmd(std::string_view name) {
    auto cmd = find_cmd(std::string(name));
    if (!fs::exists(cmd))
        throwf<CmdNotFound>("could not find command `{}`; resolved path `{}` does not exist", name, cmd);
    return cmd;
}

int system(std::string cmd) {
    std::cout << cmd << std::endl;
    int status = std::system(cmd.c_str());
#ifdef _WIN32
    return status;
#else
    if (status == -1) return -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
#endif
}

void require_run(const std::string& cmd) {
    if (auto rc = sys::system(cmd); rc != 0) throwf("command `{}` exited with error code {}", cmd, rc);
}

int run(std::string cmd, std::string args /* = {}*/) {
#ifdef _WIN32
    cmd += ".exe";
#else
    cmd = "./"s + cmd;
#endif
    return sys::system(cmd + " "s + args);
}

std::string escape(const fs::path& path) {
    std::string str;
    for (char c : path.string()) {
        if (utf8::isspace(static_cast<unsigned char>(c))) str += '\\';
        str += c;
    }
    return str;
}

std::optional<std::array<uint32_t, 4>> cpuid([[maybe_unused]] uint32_t leaf) {
#if defined(__x86_64__) || defined(_M_X64)
    auto r = std::array<uint32_t, 4>{};
#    ifdef _MSC_VER
    __cpuidex(reinterpret_cast<int*>(r.data()), int(leaf), 0);
#    else
    __cpuid_count(leaf, 0, r[0], r[1], r[2], r[3]);
#    endif
    return r;
#else
    return {};
#endif
}

void headless() {
#ifdef _WIN32
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    _set_error_mode(_OUT_TO_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#    ifdef _MSC_VER
    for ([[maybe_unused]] int type : {_CRT_WARN, _CRT_ERROR, _CRT_ASSERT}) {
        _CrtSetReportMode(type, _CRTDBG_MODE_FILE | _CRTDBG_MODE_DEBUG);
        _CrtSetReportFile(type, _CRTDBG_FILE_STDERR);
    }
#    endif
#endif
}

} // namespace fe::sys
