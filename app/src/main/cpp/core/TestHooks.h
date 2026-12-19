#pragma once

// The test hooks of docs/SPEC.md section 9, free of platform headers so
// tests/hosts/HostLogicTests.cpp checks the parsing on every system. Both
// hosts read their arguments as UTF-8 and hand them here.
//
//   --smoke-test [FILE...]  open a window of its own with up to four books as
//                           tabs, check the page, exit 0 or 1
//   --trace-timing          print "LEANBOOK_TIMING <event> <ms> [details]" lines
//   --exit-after-render=MS  close the window MS ms after the first page shows
//   --screenshot=FILE       save a PNG of the window once the first page shows,
//                           then close it
//   --guard-test=PORT       Linux: load a page with no policy whose every
//                           request points at 127.0.0.1:PORT, print each one
//                           the request guard stops, then close
//
// In any test run the environment variables LEANBOOK_TEST_THEME and
// LEANBOOK_TEST_LANGUAGE choose the theme and language, since the user's
// settings are not read.
//
// Every hook is inert unless its flag is given.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace leanbook::test_hooks {

constexpr std::string_view kSmokeTestFlag = "--smoke-test";
constexpr std::string_view kTraceTimingFlag = "--trace-timing";
constexpr std::string_view kExitAfterRenderFlag = "--exit-after-render=";
constexpr std::string_view kScreenshotFlag = "--screenshot=";
constexpr std::string_view kGuardTestFlag = "--guard-test=";
constexpr std::size_t kMaximumSmokeBooks = 4;

// A TCP port, 1 to 65535, written as plain decimal digits.
inline std::optional<unsigned> ParsePort(std::string_view digits) {
    if (digits.empty() || digits.size() > 5) {
        return std::nullopt;
    }
    unsigned value = 0;
    for (const char digit : digits) {
        if (digit < '0' || digit > '9') {
            return std::nullopt;
        }
        value = value * 10 + static_cast<unsigned>(digit - '0');
    }
    if (value == 0 || value > 65535) {
        return std::nullopt;
    }
    return value;
}

// Accepts 0 to 600000 milliseconds written as plain decimal digits.
inline std::optional<unsigned> ParseExitAfterRender(std::string_view argument) {
    if (argument.substr(0, kExitAfterRenderFlag.size()) != kExitAfterRenderFlag) {
        return std::nullopt;
    }
    const std::string_view digits = argument.substr(kExitAfterRenderFlag.size());
    if (digits.empty() || digits.size() > 6) {
        return std::nullopt;
    }
    unsigned value = 0;
    for (const char digit : digits) {
        if (digit < '0' || digit > '9') {
            return std::nullopt;
        }
        value = value * 10 + static_cast<unsigned>(digit - '0');
    }
    if (value > 600000) {
        return std::nullopt;
    }
    return value;
}

// One trace line including its newline, for example
// "LEANBOOK_TIMING rendered 812 chapter=0\n".
inline std::string FormatTimingLine(
    std::string_view event, std::uint64_t milliseconds, std::string_view details = {}) {
    std::string line = "LEANBOOK_TIMING ";
    line += event;
    line += ' ';
    line += std::to_string(milliseconds);
    if (!details.empty()) {
        line += ' ';
        line += details;
    }
    line += '\n';
    return line;
}

struct Arguments {
    bool smokeTest = false;
    bool traceTiming = false;
    std::optional<unsigned> exitAfterRenderMs;
    std::string screenshotPath;  // empty when not asked for
    std::optional<unsigned> guardTestPort;
    // Set by any hook flag, even one whose value cannot be read, so a test
    // run never touches the user's settings.
    bool testHook = false;
    std::vector<std::string> paths;
};

// Reads the command line after the program name. "--" ends the options;
// every later argument is a path. Unknown options are ignored. --smoke-test
// opens at most kMaximumSmokeBooks books, as tabs.
inline Arguments ParseArguments(const std::vector<std::string>& arguments) {
    Arguments parsed;
    bool afterSeparator = false;
    for (std::size_t index = 0; index < arguments.size(); ++index) {
        const std::string& argument = arguments[index];
        if (afterSeparator) {
            parsed.paths.push_back(argument);
            continue;
        }
        if (argument == "--") {
            afterSeparator = true;
            continue;
        }
        if (argument == kSmokeTestFlag) {
            parsed.smokeTest = true;
            parsed.testHook = true;
            continue;
        }
        if (argument == kTraceTimingFlag) {
            parsed.traceTiming = true;
            parsed.testHook = true;
            continue;
        }
        if (argument.rfind(kExitAfterRenderFlag, 0) == 0) {
            parsed.exitAfterRenderMs = ParseExitAfterRender(argument);
            parsed.testHook = true;
            continue;
        }
        if (argument.rfind(kScreenshotFlag, 0) == 0) {
            parsed.screenshotPath = argument.substr(kScreenshotFlag.size());
            parsed.testHook = true;
            continue;
        }
        if (argument.rfind(kGuardTestFlag, 0) == 0) {
            parsed.guardTestPort = ParsePort(std::string_view(argument).substr(kGuardTestFlag.size()));
            parsed.testHook = true;
            continue;
        }
        if (!argument.empty() && argument.front() == '-') {
            continue;
        }
        parsed.paths.push_back(argument);
    }
    if (parsed.smokeTest && parsed.paths.size() > kMaximumSmokeBooks) {
        parsed.paths.resize(kMaximumSmokeBooks);
    }
    return parsed;
}

}  // namespace leanbook::test_hooks
