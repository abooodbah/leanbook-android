#pragma once

// The --smoke-test check both hosts run in the reader page once it reports a
// first render (docs/SPEC.md section 9). The script reads the page and the
// chapter frame and returns one JSON object; SmokeProbePasses decides.
//
// With a book the probe also clicks the chapter's first web link, if it has
// one, so a test can see that the host is asked to open it (and prints
// LEANBOOK_EXTERNAL) while no request leaves the app. It also adds a script
// to the chapter, which the chapter's Content Security Policy must stop
// (frameScript stays 0), and checks that the reader's own listeners hear a
// click in the chapter (heard is 1). chapter is the spine index of the
// chapter shown, or -1 with no book.

#include <cstdint>
#include <string>
#include <string_view>

#include "core/HostJson.h"

namespace leanbook::host_rules {

// A function body: each host wraps it as "(function(){...}())".
inline constexpr char kSmokeProbeScript[] = R"JS(
var origin = location.protocol + "//" + location.host + "/";
function offOrigin(view) {
  try {
    return view.performance.getEntriesByType("resource").filter(function (entry) {
      return entry.name.indexOf(origin) !== 0 && !/^(blob|data|about):/i.test(entry.name);
    }).length;
  } catch (error) {
    return 0;
  }
}
var root = document.documentElement;
var title = document.getElementById("stateTitle");
var frame = document.getElementById("chapterFrame");
var doc = null;
try { doc = frame ? frame.contentDocument : null; } catch (error) { doc = null; }
var result = {
  state: root.dataset.renderState || "",
  lang: root.lang,
  title: title && !title.hidden ? title.textContent.trim().length : 0,
  open: (document.getElementById("openButton") || {}).textContent || "",
  offOrigin: offOrigin(window) + (doc && doc.defaultView ? offOrigin(doc.defaultView) : 0),
  csp: window.__leanbookCspViolations || 0,
  frameText: 0, media: 0, frameScript: 0, heard: 0, scripts: 0, handlers: 0, active: 0, frameTitle: "", broken: 0, external: 0,
  contents: document.querySelectorAll("#contentsList a").length,
  atStart: 0,
  chapter: -1,
  tabs: Number(root.dataset.tabs || 0),
  activeTab: root.dataset.activeTab === undefined ? -1 : Number(root.dataset.activeTab),
  place: "",
  markedPlace: root.dataset.markedPlace || "",
  markInView: Number(root.dataset.markInView || 0),
  markedParagraphPx: Number(root.dataset.markedParagraphPx || 0),
  textSize: root.dataset.readingTextSize || "",
  lineSpacing: root.dataset.readingLineSpacing || "",
  widthChoice: root.dataset.readingPageWidth || "",
  font: root.dataset.readingFont || "",
  paragraphPx: 0, paragraphLine: "", paragraphFont: "",
  sheetWidth: 0,
  status: "",
  view: root.dataset.readingView || "",
  columns: root.dataset.readingColumns || "",
  columnsShown: 0, page: -1, pages: 0, pageStep: 0, frameScroll: 0,
  markedPages: Number(root.dataset.markedPages || 0),
  findResults: root.dataset.findResults === undefined ? -1 : Number(root.dataset.findResults),
  findChapters: Number(root.dataset.findChapters || 0),
  findMs: Number(root.dataset.findMs || -1),
  findSpine: root.dataset.findSpine === undefined ? -1 : Number(root.dataset.findSpine),
  findShown: Number(root.dataset.findShown || 0),
  findSelection: "", findInView: 0, findFirstChapter: ""
};
// The chapter the reader shows, as an index in the spine, and its place.
var pane = document.getElementById("readerPane");
if (pane && pane.dataset.spine !== undefined) {
  result.chapter = Number(pane.dataset.spine);
  result.place = pane.dataset.place || "";
  // "start", a place, or "" once the reader has moved the view.
  result.hold = pane.dataset.hold || "";
  // The paged view: the page shown, from 0, and how far the chapter's own
  // view has moved, which must be that many pages.
  result.columnsShown = Number(pane.dataset.columnsShown || 0);
  result.page = pane.dataset.page === undefined ? -1 : Number(pane.dataset.page);
  result.pages = Number(pane.dataset.pages || 0);
  result.pageStep = Number(pane.dataset.pageStep || 0);
  // The page's inside when the paged view last measured it, and the sheet's
  // inside now, so a page measured at the wrong moment shows.
  result.pageBox = pane.dataset.pageBox || "";
  var sheetNow = document.getElementById("chapterSheet");
  if (sheetNow) {
    var sheetStyle = window.getComputedStyle(sheetNow);
    result.sheetInside = Math.round(sheetNow.clientWidth - parseFloat(sheetStyle.paddingLeft) -
      parseFloat(sheetStyle.paddingRight)) + "x" + Math.round(sheetNow.clientHeight -
      parseFloat(sheetStyle.paddingTop) - parseFloat(sheetStyle.paddingBottom));
  }
  result.windowSize = window.innerWidth + "x" + window.innerHeight;
  result.sizeLog = pane.dataset.sizeLog || "";
}
// Every control a person can reach has a name a screen reader can say, and
// every string of the page is in the page's language.
function nameOf(element) {
  var named = "";
  var labelledBy = element.getAttribute("aria-labelledby");
  if (labelledBy) {
    named = labelledBy.split(/\s+/).map(function (id) {
      var label = document.getElementById(id);
      return label ? label.textContent : "";
    }).join(" ");
  }
  named = named.trim() || (element.getAttribute("aria-label") || "").trim();
  if (!named && element.labels && element.labels.length) {
    named = element.labels[0].textContent.trim();
  }
  if (!named && element.localName === "iframe") {
    named = (element.title || "").trim();
  }
  return named || element.textContent.trim() || (element.title || "").trim() ||
    (element.getAttribute("placeholder") || "").trim();
}
var describe = function (element) {
  if (!element) {
    return "";
  }
  return element.id || (element.localName + ":" + (nameOf(element) || "").slice(0, 24));
};
result.controls = 0;
result.unnamed = 0;
result.unnamedList = [];
document.querySelectorAll("button, a[href], input:not([type=hidden]), select, textarea, iframe, [role=tab], [tabindex]").forEach(function (element) {
  if (!element.getClientRects().length) {
    return;
  }
  result.controls += 1;
  if (!nameOf(element)) {
    result.unnamed += 1;
    if (result.unnamedList.length < 5) {
      result.unnamedList.push(element.outerHTML.slice(0, 80));
    }
  }
});
result.untranslated = 0;
result.untranslatedList = [];
if (window.LeanBookText) {
  // A string counts when it is another language's words for its key; text
  // the reader put there itself, such as a book's author, does not.
  var expect = function (element, key, actual) {
    var shown = actual.trim();
    var stale = shown !== window.LeanBookText.text(root.lang, key) &&
      window.LeanBookText.languages.some(function (other) {
        return shown === window.LeanBookText.text(other, key);
      });
    if (stale) {
      result.untranslated += 1;
      if (result.untranslatedList.length < 5) {
        result.untranslatedList.push(key);
      }
    }
  };
  document.querySelectorAll("[data-i18n]").forEach(function (element) {
    expect(element, element.dataset.i18n, element.textContent);
  });
  [["aria-label", "i18nAriaLabel"], ["title", "i18nTitle"], ["placeholder", "i18nPlaceholder"]].forEach(function (pair) {
    document.querySelectorAll("[data-i18n-" + pair[0] + "]").forEach(function (element) {
      expect(element, element.dataset[pair[1]], element.getAttribute(pair[0]) || "");
    });
  });
}
result.focused = describe(document.activeElement === document.body ? null : document.activeElement);
result.focusPath = root.dataset.focusPath || "";
// What a screen reader last heard, the frame's name, and the language of
// the text taken from the book.
result.announced = (document.getElementById("liveStatus") || {}).textContent || "";
result.frameName = frame ? frame.title : "";
result.contentsLang = (document.getElementById("contentsList") || { getAttribute: function () { return ""; } }).getAttribute("lang") || "";
result.bookmarkNames = Array.prototype.map.call(document.querySelectorAll("#bookmarksList .bookmark-go"), function (button) {
  return Array.prototype.map.call(button.children, function (part) { return part.textContent; }).join(": ");
});
result.bookmarks = result.bookmarkNames.length;
result.bookmarksShown = document.getElementById("bookmarks") && !document.getElementById("bookmarks").hidden ? 1 : 0;
result.findSummary = (document.getElementById("findSummary") || {}).textContent || "";
result.position = (document.getElementById("chapterPosition") || {}).textContent || "";
// Windows high contrast: the page sees forced colours, and the current
// chapter in the contents is marked by an underline, not by colour alone.
result.forcedColors = window.matchMedia("(forced-colors: active)").matches ? 1 : 0;
var currentEntry = document.querySelector('#contentsList a[aria-current="location"]');
result.contrastStyled = currentEntry &&
  /underline/.test(window.getComputedStyle(currentEntry).textDecorationLine) ? 1 : 0;
var firstChapter = document.querySelector("#findList .find-chapter-name");
result.findFirstChapter = firstChapter ? firstChapter.textContent : "";
var sheet = document.getElementById("chapterSheet");
result.sheetWidth = sheet ? Math.round(sheet.getBoundingClientRect().width) : 0;
var toast = document.getElementById("statusToast");
result.status = toast && !toast.hidden ? toast.textContent : "";
var scroller = document.getElementById("docScroller");
if (scroller) {
  // A chapter opens at its start: the top, or the right edge for vertical text.
  var vertical = (document.getElementById("readerPane") || root).hasAttribute("data-vertical");
  var maxLeft = scroller.scrollWidth - scroller.clientWidth;
  // A right-to-left view counts its offset from the right, from 0 down.
  var fromRight = window.getComputedStyle(scroller).direction === "rtl"
    ? -scroller.scrollLeft : maxLeft - scroller.scrollLeft;
  result.atStart = (vertical ? fromRight <= 2 : scroller.scrollTop <= 2) ? 1 : 0;
  // How far the view is from the start, and the sizes behind it, so a
  // failure says why.
  result.startGap = Math.round(vertical ? fromRight : scroller.scrollTop);
  result.viewLeft = Math.round(scroller.scrollLeft);
  result.viewWidth = scroller.clientWidth;
  result.pageWidth = scroller.scrollWidth;
  result.frameWidth = frame ? frame.offsetWidth : 0;
  result.chapterWidth = doc && doc.documentElement ? doc.documentElement.scrollWidth : 0;
  result.frameHeight = frame ? frame.offsetHeight : 0;
  result.chapterHeight = doc && doc.documentElement ? Math.round(doc.documentElement.getBoundingClientRect().height) : 0;
}
if (doc && doc.body) {
  result.frameText = doc.body.textContent.trim().length;
  result.media = doc.querySelectorAll("img,svg").length;
  result.scripts = doc.querySelectorAll("script").length;
  result.active = doc.querySelectorAll(
    "iframe,frame,object,embed,form,input,button,textarea,select,base,meta[http-equiv]").length;
  var all = doc.getElementsByTagName("*");
  for (var i = 0; i < all.length; i += 1) {
    for (var j = 0; j < all[i].attributes.length; j += 1) {
      if (/^on/i.test(all[i].attributes[j].name)) {
        result.handlers += 1;
      }
    }
  }
  result.frameTitle = doc.title;
  result.frameScroll = Math.round(Math.abs(doc.defaultView.scrollX) + doc.defaultView.scrollY);
  // The columns of text on the page shown: the body's boxes inside the frame.
  result.pageColumns = Array.prototype.filter.call(doc.body.getClientRects(), function (box) {
    return box.width > 0 && box.left >= -1 && box.right <= frame.clientWidth + 1;
  }).length;
  // The text Find selected, and whether all of it is in view: inside the
  // chapter's frame and inside the reading area.
  var selection = doc.getSelection();
  if (selection && selection.rangeCount) {
    result.findSelection = selection.toString();
    var hit = selection.getRangeAt(0).getBoundingClientRect();
    var frameBox = frame.getBoundingClientRect();
    var viewBox = scroller ? scroller.getBoundingClientRect() : frameBox;
    var left = frameBox.left + hit.left;
    var top = frameBox.top + hit.top;
    result.findTop = Math.round(top - viewBox.top);
    result.findInView = hit.width > 0 && hit.left >= -1 && hit.top >= -1 &&
      hit.right <= frame.clientWidth + 1 && hit.bottom <= frame.clientHeight + 1 &&
      left >= viewBox.left - 1 && top >= viewBox.top - 1 &&
      left + hit.width <= viewBox.right + 1 && top + hit.height <= viewBox.bottom + 1 ? 1 : 0;
  }
  var paragraph = doc.querySelector("p");
  if (paragraph) {
    var look = doc.defaultView.getComputedStyle(paragraph);
    result.paragraphPx = Math.round(parseFloat(look.fontSize) * 10) / 10;
    result.paragraphLine = look.lineHeight;
    result.paragraphFont = look.fontFamily.split(",")[0].replace(/["']/g, "").trim();
  }
  var injected = doc.createElement("script");
  injected.textContent = "window.parent.__leanbookFrameScript = 1;";
  (doc.head || doc.documentElement).appendChild(injected);
  injected.remove();
  result.frameScript = window.__leanbookFrameScript || 0;
  var heard = 0;
  var listen = function () { heard += 1; };
  doc.addEventListener("click", listen, true);
  doc.documentElement.dispatchEvent(new doc.defaultView.MouseEvent("click", { bubbles: true }));
  doc.removeEventListener("click", listen, true);
  result.heard = heard;
  result.broken = root.querySelector("[data-chapter-note]") ? 1 : 0;
  var link = doc.querySelector('a[data-leanbook-link="external"]');
  if (link) {
    link.click();
    result.external = 1;
  }
}
return JSON.stringify(result);
)JS";

// expect is "empty", "book" or "error" (from LEANBOOK_SMOKE_EXPECT), or empty
// to accept "empty" and "book".
inline bool SmokeProbePasses(const host_json::Object& values, std::string_view expect,
                             std::string_view language, std::uint64_t refused) {
    const std::string state = host_json::GetString(values, "state").value_or("");
    const auto number = [&values](const char* key, unsigned fallback) {
        return host_json::GetUnsigned(values, key).value_or(fallback);
    };
    const bool page = host_json::GetString(values, "lang").value_or("") == language &&
                      !host_json::GetString(values, "open").value_or("").empty() &&
                      number("offOrigin", 1) == 0 && number("csp", 1) == 0 && refused == 0;
    if (!page) {
        return false;
    }
    if (expect.empty() ? (state != "empty" && state != "book") : state != expect) {
        return false;
    }
    if (state == "book") {
        return (number("frameText", 0) > 0 || number("media", 0) > 0) && number("scripts", 1) == 0 &&
               number("handlers", 1) == 0 && number("active", 1) == 0 &&
               number("frameScript", 1) == 0 && number("heard", 0) == 1;
    }
    return number("title", 0) > 0;
}

}  // namespace leanbook::host_rules
