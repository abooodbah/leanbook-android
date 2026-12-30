// Portable checks of the host logic that needs no window: the request rules
// both hosts apply, the test-hook parser, the saved settings, the reader
// message parser and the external link rule. CTest runs this on every system.

#include "core/HostJson.h"
#include "core/HostRules.h"
#include "core/HostText.h"
#include "core/Json.h"
#include "core/Links.h"
#include "core/ReaderSettings.h"
#include "core/SmokeProbe.h"
#include "core/TestHooks.h"
#include "windows/WebViewStart.h"

#include <iostream>
#include <optional>
#include <string>
#include <vector>

namespace {

int failures = 0;

void Check(bool condition, const char* description) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL  " << description << '\n';
    }
}

void TestJson() {
    using namespace leanbook::host_json;
    auto message = ParseMessage(R"("{\"type\":\"rendered\",\"tab\":3,\"ms\":40.5}")");
    Check(message.has_value(), "a JSON string holding an object parses");
    if (message) {
        Check(GetString(*message, "type") == std::optional<std::string>("rendered"),
              "type is read");
        Check(GetUnsigned(*message, "tab") == std::optional<unsigned>(3u), "tab is read");
        Check(!GetUnsigned(*message, "ms").has_value(), "a fraction is not an unsigned value");
    }
    message = ParseMessage(R"({"type":"link","href":"https://example.com/a?b=\u00e9&c=\ud83d\ude00"})");
    Check(message && GetString(*message, "href") ==
                         std::optional<std::string>("https://example.com/a?b=\xC3\xA9&c=\xF0\x9F\x98\x80"),
          "escapes and surrogate pairs decode to UTF-8");
    message = ParseMessage(R"({"type":"x","nested":{"a":[1,2,{"b":null}]},"flag":true})");
    Check(message && GetString(*message, "type").has_value(), "nested values are skipped");
    Check(!ParseMessage(R"({"type":"x",})").has_value(), "a trailing comma is refused");
    Check(!ParseMessage(R"({"type":"x"} extra)").has_value(), "trailing text is refused");
    Check(!ParseMessage(R"({"type":"\ud800"})").has_value(), "a lone surrogate is refused");
    Check(!ParseMessage("[1,2]").has_value(), "an array is not a message");
    std::string deep;
    for (int index = 0; index < 40; ++index) {
        deep += "{\"a\":";
    }
    deep += "1";
    for (int index = 0; index < 40; ++index) {
        deep += "}";
    }
    Check(!ParseMessage(deep).has_value(), "nesting is bounded");
    Check(!ParseMessage(std::string(70000, ' ')).has_value(), "size is bounded");
    message = ParseMessage(R"({"type":"selectTab","id":-1})");
    Check(message && !GetUnsigned(*message, "id").has_value(), "negative ids are refused");

    using leanbook::core::EscapeJsonString;
    Check(EscapeJsonString("a\"b\\c\n\x01") == "a\\\"b\\\\c\\n\\u0001",
          "quotes, backslashes and control characters are escaped");
    Check(EscapeJsonString("\xE2\x80\xA8\xE2\x80\xA9") == "\\u2028\\u2029",
          "line and paragraph separators are escaped for JavaScript");
    Check(EscapeJsonString("\xE4\xB9\xA6") == "\xE4\xB9\xA6", "other UTF-8 passes unchanged");
}

void TestHostRules() {
    namespace hr = leanbook::host_rules;
    const std::string_view win = hr::kWindowsOrigin;
    const std::string_view lin = hr::kLinuxOrigin;
    Check(hr::AssetPath("https://app.leanbook.invalid/reader.html", win) == "reader.html",
          "the reader page is an asset");
    Check(hr::AssetPath("leanbook://app/fonts/ibm-plex-sans-latin-400-normal.woff2?x#y", lin) ==
              "fonts/ibm-plex-sans-latin-400-normal.woff2",
          "a font in a folder is an asset, without its query and fragment");
    Check(hr::AssetPath("LEANBOOK://APP/reader.js", lin) == "reader.js",
          "the origin ignores ASCII case");
    Check(hr::AssetPath("leanbook://app/../secret", lin).empty() &&
              hr::AssetPath("leanbook://app/a//b.js", lin).empty() &&
              hr::AssetPath("leanbook://app/./b.js", lin).empty() &&
              hr::AssetPath("leanbook://app/a%2e%2e/b.js", lin).empty() &&
              hr::AssetPath("leanbook://app/a\\b.js", lin).empty() &&
              hr::AssetPath("leanbook://app/", lin).empty(),
          "empty, dot and escaped segments are refused");
    Check(hr::AssetPath("leanbook://app/book/1/1/OEBPS/a.xhtml", lin).empty() &&
              hr::AssetPath("leanbook://app/Book/1/1/a.css", lin).empty(),
          "book parts are never assets");
    Check(hr::AssetPath("https://example.com/reader.html", win).empty() &&
              hr::AssetPath("leanbook://app/reader.html", win).empty(),
          "another origin is never an asset");
    Check(hr::AssetPath("leanbook://app/" + std::string(300, 'a') + ".js", lin).empty(),
          "a very long asset path is refused");

    Check(std::string(hr::AssetContentType("reader.html")) == "text/html; charset=utf-8" &&
              std::string(hr::AssetContentType("reader.js")) == "text/javascript; charset=utf-8" &&
              std::string(hr::AssetContentType("reader.css")) == "text/css; charset=utf-8" &&
              std::string(hr::AssetContentType("fonts/a.woff2")) == "font/woff2",
          "asset types follow their suffix");
    Check(hr::AssetContentType("notes.txt") == nullptr && hr::AssetContentType("a.exe") == nullptr &&
              hr::AssetContentType(".js") == nullptr && hr::AssetContentType("readerhtml") == nullptr,
          "other files are refused");

    Check(hr::IsAllowedNavigation("leanbook://app/reader.html", lin) &&
              hr::IsAllowedNavigation("leanbook://app/reader.html?lang=ja", lin) &&
              hr::IsAllowedNavigation("https://app.leanbook.invalid/reader.html?lang=zh-CN", win) &&
              hr::IsAllowedNavigation("leanbook://app/reader.html?lang=ru", lin) &&
              hr::IsAllowedNavigation("https://app.leanbook.invalid/reader.html?lang=ru", win) &&
              !hr::IsAllowedNavigation("leanbook://app/reader.html?lang=uk", lin) &&
              hr::IsAllowedNavigation("about:blank", lin),
          "the reader page and a blank frame may load");
    Check(hr::IsAllowedNavigation("leanbook://app/book/1/1/OEBPS/Text/a.xhtml#n1", lin) &&
              hr::IsAllowedNavigation("https://app.leanbook.invalid/book/2/1/a%20b.xhtml", win),
          "a chapter of the open book may load in the chapter frame");
    Check(!hr::IsAllowedNavigation("leanbook://app/books/1/1/a.xhtml", lin) &&
              !hr::IsAllowedNavigation("https://app.leanbook.invalid/book/1/1/a.xhtml", lin) &&
              !hr::IsAllowedNavigation("https://example.com/book/1/1/a.xhtml", win),
          "book paths count only on the app origin");
    Check(!hr::IsAllowedNavigation("leanbook://app/reader.html?lang=fr", lin) &&
              !hr::IsAllowedNavigation("leanbook://app/reader.html#x", lin) &&
              !hr::IsAllowedNavigation("leanbook://app/other.html", lin) &&
              !hr::IsAllowedNavigation("https://example.com/", lin) &&
              !hr::IsAllowedNavigation("file:///etc/passwd", lin) &&
              !hr::IsAllowedNavigation("javascript:alert(1)", lin) &&
              !hr::IsAllowedNavigation("https://app.leanbook.invalid/reader.html", lin),
          "every other navigation is refused");

    Check(hr::IsAppRequest("leanbook://app/reader.css", lin) &&
              hr::IsAppRequest("https://app.leanbook.invalid/book/1/1/x.png", win),
          "app requests are answered");
    Check(!hr::IsAppRequest("http://127.0.0.1:8080/x.png", lin) &&
              !hr::IsAppRequest("https://app.leanbook.invalid.example.com/x", lin) &&
              !hr::IsAppRequest("leanbook://app/x", win) &&
              !hr::IsAppRequest("leanbook://app/" + std::string(5000, 'a'), lin),
          "requests to anywhere else are refused");

    Check(hr::BlockedLine("http://x/\n\x7f") == "LEANBOOK_BLOCKED http://x/??\n",
          "a blocked request is one printable line");
    Check(hr::BlockedLine(std::string(2000, 'a')).size() == std::string("LEANBOOK_BLOCKED \n").size() + 512,
          "a blocked line is bounded");

    Check(hr::IsBookFileName("a.epub") && hr::IsBookFileName("/x/Book.EPUB") &&
              !hr::IsBookFileName(".epub") && !hr::IsBookFileName("a.epub.zip") && !hr::IsBookFileName("a.pdf") &&
              !hr::IsBookFileName("aepub"),
          "a book file's name ends in .epub, in any case");

    // The Linux request guard lets a page ask only for the app itself.
    Check(hr::IsGuardedRequestAllowed("leanbook://app/reader.html") &&
              hr::IsGuardedRequestAllowed("LEANBOOK://APP/book/1/1/a.xhtml") &&
              hr::IsGuardedRequestAllowed("blob:leanbook://app/1f2e") &&
              hr::IsGuardedRequestAllowed("data:image/png;base64,AAAA") &&
              hr::IsGuardedRequestAllowed("about:blank"),
          "the guard lets the app, its blobs, data: and about: through");
    Check(!hr::IsGuardedRequestAllowed("http://127.0.0.1:9/x.png") &&
              !hr::IsGuardedRequestAllowed("https://example.com/") &&
              !hr::IsGuardedRequestAllowed("leanbook://other/x") &&
              !hr::IsGuardedRequestAllowed("blob:https://example.com/1f2e") &&
              !hr::IsGuardedRequestAllowed("file:///etc/passwd") &&
              !hr::IsGuardedRequestAllowed("ws://127.0.0.1:9/") &&
              !hr::IsGuardedRequestAllowed("") &&
              !hr::IsGuardedRequestAllowed("leanbook://app/" + std::string(5000, 'a')),
          "the guard stops every other request");

    // Each chapter the reader shows, and why, printed in a test run.
    Check(hr::ChapterLine(0, "open") == std::optional<std::string>("LEANBOOK_CHAPTER 0 open\n") &&
              hr::ChapterLine(2, "contents") ==
                  std::optional<std::string>("LEANBOOK_CHAPTER 2 contents\n"),
          "a chapter line names the chapter and the cause");
    bool causes = true;
    for (const char* cause : {"open", "next", "previous", "contents", "link", "back", "tab", "place", "find",
                              "bookmark"}) {
        causes = causes && hr::ChapterLine(1, cause).has_value();
    }
    Check(causes, "every cause the reader sends is printed");
    Check(!hr::ChapterLine(1, "").has_value() && !hr::ChapterLine(1, "Open").has_value() &&
              !hr::ChapterLine(1, "open\nLEANBOOK_EXTERNAL x").has_value() &&
              !hr::ChapterLine(1, "scroll").has_value(),
          "any other cause is not printed");
}

void TestHooks() {
    namespace th = leanbook::test_hooks;
    Check(th::ParseExitAfterRender("--exit-after-render=0") == std::optional<unsigned>(0u) &&
              th::ParseExitAfterRender("--exit-after-render=600000") ==
                  std::optional<unsigned>(600000u),
          "exit-after-render takes 0 to 600000 ms");
    Check(!th::ParseExitAfterRender("--exit-after-render=600001") &&
              !th::ParseExitAfterRender("--exit-after-render=") &&
              !th::ParseExitAfterRender("--exit-after-render=3s") &&
              !th::ParseExitAfterRender("--exit-after-render=-1") &&
              !th::ParseExitAfterRender("--exit-after-render=1234567") &&
              !th::ParseExitAfterRender("--exit-after-renders=1"),
          "anything but plain milliseconds is refused");
    Check(th::FormatTimingLine("rendered", 812, "state=empty") ==
              "LEANBOOK_TIMING rendered 812 state=empty\n" &&
              th::FormatTimingLine("window-visible", 5) == "LEANBOOK_TIMING window-visible 5\n",
          "timing lines have one shape");

    th::Arguments parsed = th::ParseArguments({"a.epub", "--trace-timing", "-x", "b.epub"});
    Check(parsed.paths == std::vector<std::string>{"a.epub", "b.epub"} && parsed.traceTiming &&
              parsed.testHook && !parsed.smokeTest,
          "books and hooks are read apart; unknown options are ignored");
    parsed = th::ParseArguments({"--", "--smoke-test", "-a.epub"});
    Check(parsed.paths == std::vector<std::string>{"--smoke-test", "-a.epub"} && !parsed.smokeTest &&
              !parsed.testHook,
          "after -- everything is a path");
    parsed = th::ParseArguments({"--smoke-test", "a.epub", "b.epub", "c.epub", "d.epub", "e.epub"});
    Check(parsed.smokeTest && parsed.testHook &&
              parsed.paths == std::vector<std::string>{"a.epub", "b.epub", "c.epub", "d.epub"},
          "the smoke test opens at most four books");
    parsed = th::ParseArguments({"--exit-after-render=3s"});
    Check(parsed.testHook && !parsed.exitAfterRenderMs,
          "a hook with an unreadable value still marks a test run");
    parsed = th::ParseArguments({});
    Check(!parsed.testHook && parsed.paths.empty(), "no arguments is a normal launch");
    parsed = th::ParseArguments({"--guard-test=8123"});
    Check(parsed.testHook && parsed.guardTestPort == std::optional<unsigned>(8123u),
          "the guard test takes a port");
    Check(!th::ParseArguments({"--guard-test=0"}).guardTestPort &&
              !th::ParseArguments({"--guard-test=65536"}).guardTestPort &&
              !th::ParseArguments({"--guard-test=80x"}).guardTestPort &&
              th::ParseArguments({"--guard-test="}).testHook,
          "a port outside 1 to 65535 is refused, and still marks a test run");
    parsed = th::ParseArguments({"--screenshot=out.png", "a.epub"});
    Check(parsed.testHook && parsed.screenshotPath == "out.png" &&
              parsed.paths == std::vector<std::string>{"a.epub"} && !parsed.smokeTest,
          "--screenshot takes a file and marks a test run");
}

void TestSmokeVerdict() {
    namespace hr = leanbook::host_rules;
    namespace hj = leanbook::host_json;
    const auto verdict = [](const char* json, const char* expect, std::uint64_t refused = 0) {
        const std::optional<hj::Object> values = hj::ParseMessage(json);
        return values && hr::SmokeProbePasses(*values, expect, "en", refused);
    };
    const char* book =
        R"({"state":"book","lang":"en","title":0,"open":"Open","offOrigin":0,"csp":0,"frameText":9,)"
        R"("media":0,"frameScript":0,"heard":1,"scripts":0,"handlers":0,"active":0})";
    Check(verdict(book, "book") && verdict(book, ""), "a clean chapter passes");
    Check(!verdict(book, "error"), "the expected state must match");
    Check(!verdict(book, "book", 1), "a refused request fails the test");
    Check(!verdict(R"({"state":"book","lang":"en","open":"Open","offOrigin":0,"csp":0,"frameText":9,)"
                   R"("media":0,"frameScript":1,"heard":1,"scripts":0,"handlers":0,"active":0})", "book"),
          "a script that ran in the chapter fails the test");
    Check(!verdict(R"({"state":"book","lang":"en","open":"Open","offOrigin":0,"csp":0,"frameText":9,)"
                   R"("media":0,"frameScript":0,"heard":1,"scripts":0,"handlers":2,"active":0})", "book"),
          "an event handler left in the chapter fails the test");
    Check(!verdict(R"({"state":"book","lang":"en","open":"Open","offOrigin":1,"csp":0,"frameText":9,)"
                   R"("media":0,"frameScript":0,"heard":1,"scripts":0,"handlers":0,"active":0})", "book"),
          "a resource from outside the app fails the test");
    Check(!verdict(R"({"state":"book","lang":"en","open":"Open","offOrigin":0,"csp":0,"frameText":9,)"
                   R"("media":0,"frameScript":0,"heard":0,"scripts":0,"handlers":0,"active":0})", "book"),
          "a reader that cannot hear the chapter fails the test");
    Check(verdict(R"({"state":"error","lang":"en","title":27,"open":"Open","offOrigin":0,"csp":0})", "error") &&
              !verdict(R"({"state":"error","lang":"en","title":0,"open":"Open","offOrigin":0,"csp":0})", "error"),
          "an error page passes only with its words");
}

void TestReaderSettings() {
    namespace rs = leanbook::settings;
    using rs::Theme;
    const Theme all[] = {Theme::System, Theme::Light, Theme::Dark, Theme::Dim, Theme::Dusk};
    const char* names[] = {"system", "light", "dark", "dim", "dusk"};
    for (int index = 0; index < 5; ++index) {
        Check(std::string(rs::ThemeName(all[index])) == names[index], "each theme saves under its name");
        Check(rs::ParseTheme(names[index]) == all[index], "each saved name reads back");
        Check(rs::IsThemeName(names[index]), "the five names are themes");
    }
    Check(rs::ParseTheme("DIM") == Theme::Dim && rs::ParseTheme("Dusk") == Theme::Dusk,
          "theme names ignore ASCII case");
    Check(rs::ParseTheme("sepia") == Theme::System && !rs::IsThemeName("sepia") &&
              !rs::IsThemeName(""),
          "an unknown name reads as System and is refused");
    Check(rs::NextTheme(Theme::System) == Theme::Light && rs::NextTheme(Theme::Dusk) == Theme::System,
          "the theme cycle wraps");
    const auto same = [](rs::Rgb color, int red, int green, int blue) {
        return color.red == red && color.green == green && color.blue == blue;
    };
    Check(same(rs::ThemeCanvas(Theme::Light, true), 0xfa, 0xf9, 0xf7) &&
              same(rs::ThemeCanvas(Theme::Dark, false), 0x0e, 0x0d, 0x0b) &&
              same(rs::ThemeCanvas(Theme::Dim, false), 0x1e, 0x20, 0x23) &&
              same(rs::ThemeCanvas(Theme::Dusk, false), 0x22, 0x1e, 0x19),
          "each theme paints the Lean canvas");
    Check(same(rs::ThemeCanvas(Theme::System, true), 0x0e, 0x0d, 0x0b) &&
              same(rs::ThemeCanvas(Theme::System, false), 0xfa, 0xf9, 0xf7),
          "System paints Dark or Light");

    using rs::Language;
    const auto system = [](const char* tag) { return std::string(rs::SystemInterfaceLanguage(tag)); };
    Check(rs::ParseLanguage("ru") == Language::Russian && rs::ParseLanguage("RU") == Language::Russian &&
              std::string(rs::LanguageName(Language::Russian)) == "ru",
          "Russian is a saved language");
    Check(system("ru") == "ru" && system("ru-RU") == "ru" && system("ru_RU.UTF-8") == "ru" &&
              system("uk-UA") == "en" && system("be-BY") == "en" && system("rus") == "en",
          "the system language picks Russian for ru tags only");
    Check(rs::ReaderUrl("leanbook://app/reader.html", Language::System, "ru-RU") ==
                  "leanbook://app/reader.html?lang=ru" &&
              rs::IsReaderUrl("leanbook://app/reader.html?lang=ru", "leanbook://app/reader.html"),
          "the reader page opens in Russian");
    Check(rs::ParseLanguage("ja") == Language::Japanese &&
              rs::ParseLanguage("zh-cn") == Language::ChineseSimplified &&
              rs::ParseLanguage("fr") == Language::System,
          "saved languages read back; others read as System");
    Check(system("ja_JP.UTF-8") == "ja" && system("zh-Hans-HK") == "zh-CN" &&
              system("zh_TW") == "en" && system("fr-FR") == "en" && system("") == "en",
          "the system language picks Japanese, Simplified Chinese or English");
    const char* base = "leanbook://app/reader.html";
    Check(rs::ReaderUrl(base, Language::System, "ja-JP") == "leanbook://app/reader.html?lang=ja" &&
              rs::ReaderUrl(base, Language::English, "zh-CN") == "leanbook://app/reader.html?lang=en",
          "the reader opens with the resolved language in its query");

    // Reading options: text size, line spacing, page width, font, view and
    // columns, each from a fixed list.
    rs::ReadingOptions reading;
    Check(rs::ReadingOptionsJson(reading) ==
              "{\"type\":\"reading\",\"textSize\":\"100\",\"lineSpacing\":\"book\",\"pageWidth\":\"medium\","
              "\"font\":\"book\",\"view\":\"scroll\",\"columns\":\"1\"}",
          "the defaults are 100%, the book's spacing and font, medium width, scrolling, one column");
    Check(rs::SetReadingOption(&reading, "TextSize", "150") && rs::SetReadingOption(&reading, "LineSpacing", "1.8") &&
              rs::SetReadingOption(&reading, "PageWidth", "wide") && rs::SetReadingOption(&reading, "Font", "sans") &&
              rs::SetReadingOption(&reading, "View", "paged") && rs::SetReadingOption(&reading, "Columns", "2"),
          "every allowed value is set");
    Check(reading.textSize == "150" && reading.lineSpacing == "1.8" && reading.pageWidth == "wide" &&
              reading.font == "sans" && reading.view == "paged" && reading.columns == "2",
          "each option keeps its value");
    Check(!rs::SetReadingOption(&reading, "TextSize", "1000") && !rs::SetReadingOption(&reading, "TextSize", "") &&
              !rs::SetReadingOption(&reading, "Font", "Comic Sans") &&
              !rs::SetReadingOption(&reading, "PageWidth", "\"};alert(1)//") &&
              !rs::SetReadingOption(&reading, "Zoom", "100") && reading.textSize == "150" && reading.font == "sans",
          "a value or name outside the lists changes nothing");
    std::size_t named = 0;
    for (const rs::ReadingOptionName& option : rs::kReadingOptionNames) {
        named += rs::SetReadingOption(&reading, option.name, reading.*option.member) ? 1 : 0;
    }
    Check(named == 6, "every saved name reads back");
    Check(rs::SetReadingOption(&reading, "textSize", "90") && reading.textSize == "90" &&
              rs::SetReadingOption(&reading, "pageWidth", "full") && reading.pageWidth == "full",
          "the reader page's names set the same options");
}

void TestLinks() {
    using leanbook::core::NormalizeExternalLink;
    Check(NormalizeExternalLink("HTTPS://example.com/a?b#c") ==
              std::optional<std::string>("https://example.com/a?b#c"),
          "a web link keeps its path and lowers its scheme");
    Check(NormalizeExternalLink("mailto:a@example.com?subject=x&attach=/etc/passwd#f") ==
              std::optional<std::string>("mailto:a@example.com?subject=x"),
          "mailto keeps only safe parameters");
    Check(!NormalizeExternalLink("javascript:alert(1)") && !NormalizeExternalLink("file:///c:/x") &&
              !NormalizeExternalLink("https://") && !NormalizeExternalLink("https://a b") &&
              !NormalizeExternalLink("ftp://example.com/") && !NormalizeExternalLink(""),
          "other schemes and malformed links are refused");
}

// The WebView2 start rule from LeanSlides: one retry on a second folder.
void TestWebViewStart() {
    namespace wh = leanbook::windows_host;
    Check(wh::NextWebViewStartStep(false) == wh::WebViewStartStep::RetryOnRecoveryFolder &&
              wh::NextWebViewStartStep(true) == wh::WebViewStartStep::GiveUp,
          "a failed start is retried once on the recovery folder");
    Check(wh::WebViewFolder(L"C:\\Data\\LeanBook", false) == L"C:\\Data\\LeanBook\\WebView2" &&
              wh::WebViewFolder(L"C:\\Data\\LeanBook\\", true) ==
                  L"C:\\Data\\LeanBook\\WebView2\\Recovery",
          "the WebView2 folders sit inside the data folder");
    Check(wh::kWebViewStartTimeoutMs == 20000, "a start that hangs is given 20 s");
}

}  // namespace

// The hosts' own strings come from the reader's string table in every
// language (core/HostText.h, scripts/host-text.mjs).
void TestHostText() {
    namespace ht = leanbook::host_text;
    Check(ht::Text("en", "host.openTitle") == "Open a book" &&
              ht::Text("zh-CN", "host.openTitle") == "\346\211\223\345\274\200\345\233\276\344\271\246" &&
              ht::Text("ja", "host.openTitle") == "\346\234\254\343\202\222\351\226\213\343\201\217",
          "the Open dialog's title is in each language");
    Check(ht::Text("fr", "host.notBook") == "LeanBook opens .epub files." &&
              ht::Text("ja", "host.none") == "host.none",
          "another language gives English, and an unknown key gives the key");
    const char* keys[] = {"host.openTitle", "host.epubFilter", "host.notBook", "host.guardTitle",
                          "host.guardDetail", "host.webviewMissing"};
    bool all = true;
    for (const char* key : keys) {
        for (const char* language : {"zh-CN", "ja", "ru"}) {
            all = all && ht::Text(language, key) != ht::Text("en", key) && ht::Text(language, key) != key;
        }
    }
    Check(all, "every host string is translated");
}

int main() {
    TestHostText();
    TestJson();
    TestHostRules();
    TestHooks();
    TestSmokeVerdict();
    TestReaderSettings();
    TestLinks();
    TestWebViewStart();
    if (failures != 0) {
        std::cerr << failures << " host logic check(s) failed\n";
        return 1;
    }
    std::cout << "host logic checks passed\n";
    return 0;
}
