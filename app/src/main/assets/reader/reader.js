(function () {
  "use strict";

  // The host bridge: WebView2 on Windows, WebKitGTK's message handler on
  // Linux. Messages are JSON strings both ways (docs/SPEC.md section 3).
  var webView2Bridge = window.chrome && window.chrome.webview;
  var webKitBridge = window.webkit &&
    window.webkit.messageHandlers &&
    window.webkit.messageHandlers.leanbook;
  var Text = window.LeanBookText;
  var Find = window.LeanBookFind;
  var systemTheme = window.matchMedia("(prefers-color-scheme: dark)");
  var root = document.documentElement;
  var elements = {
    chapterFrame: document.getElementById("chapterFrame"),
    chrome: document.getElementById("chrome"),
    chapterNav: document.getElementById("chapterNav"),
    chapterNote: document.getElementById("chapterNote"),
    chapterPosition: document.getElementById("chapterPosition"),
    chapterSheet: document.getElementById("chapterSheet"),
    addBookmark: document.getElementById("addBookmark"),
    bookmarks: document.getElementById("bookmarks"),
    bookmarksEmpty: document.getElementById("bookmarksEmpty"),
    bookmarksList: document.getElementById("bookmarksList"),
    clearBookmarks: document.getElementById("clearBookmarks"),
    showBookmarks: document.getElementById("showBookmarks"),
    showContents: document.getElementById("showContents"),
    clearPlaces: document.getElementById("clearPlaces"),
    contents: document.getElementById("contents"),
    contentsList: document.getElementById("contentsList"),
    contentsToggle: document.getElementById("contentsToggle"),
    docScroller: document.getElementById("docScroller"),
    fileMeta: document.getElementById("fileMeta"),
    fileName: document.getElementById("fileName"),
    findForm: document.getElementById("findForm"),
    findInput: document.getElementById("findInput"),
    findList: document.getElementById("findList"),
    findResults: document.getElementById("findResults"),
    findSummary: document.getElementById("findSummary"),
    liveStatus: document.getElementById("liveStatus"),
    nextChapter: document.getElementById("nextChapter"),
    nextPage: document.getElementById("nextPage"),
    openButton: document.getElementById("openButton"),
    previousChapter: document.getElementById("previousChapter"),
    previousPage: document.getElementById("previousPage"),
    readerPane: document.getElementById("readerPane"),
    settingsButton: document.getElementById("settingsButton"),
    settingsClose: document.getElementById("settingsClose"),
    settingsPanel: document.getElementById("settingsPanel"),
    settingsVersion: document.getElementById("settingsVersion"),
    shortcutList: document.getElementById("shortcutList"),
    stateEyebrow: document.getElementById("stateEyebrow"),
    stateMessage: document.getElementById("stateMessage"),
    stateOpenButton: document.getElementById("stateOpenButton"),
    statePane: document.getElementById("statePane"),
    stateTitle: document.getElementById("stateTitle"),
    status: document.getElementById("statusToast"),
    tabStrip: document.getElementById("tabStrip"),
    textLarger: document.getElementById("textLarger"),
    textReset: document.getElementById("textReset"),
    textSizeValue: document.getElementById("textSizeValue"),
    textSmaller: document.getElementById("textSmaller"),
    lineSpacing: document.getElementById("lineSpacing"),
    themeButton: document.getElementById("themeButton"),
    themeLabel: document.getElementById("themeLabel"),
    themeSwatch: document.getElementById("themeSwatch")
  };

  var THEMES = ["system", "light", "dark", "dim", "dusk"];
  var RTL_LANGUAGES = ["ar", "he", "fa", "ur", "yi", "ps", "sd", "ug", "dv", "ku"];
  var language = "en";
  // The language setting (system, en, zh-CN, ja or ru) and the system's language
  // tag, from the host; the interface follows them in place.
  var languageChoice = "system";
  var systemTag = "";
  var currentTheme = "system";
  var settingsReturnFocus = null;
  var toastTimer = 0;
  var firstRenderSent = false;

  // The open books, one per tab, and the one shown. Each keeps the host's
  // report, the URL its parts are served under, and where the reader is in
  // it. Only the shown book's current chapter is loaded.
  var books = [];
  var book = null;

  // How books are set (docs/SPEC.md section 8): the host saves these and
  // sends them at the start. Each value is one of a fixed list.
  var READING_CHOICES = {
    textSize: ["80", "90", "100", "110", "120", "135", "150", "175", "200"],
    lineSpacing: ["book", "1.4", "1.6", "1.8", "2.0"],
    pageWidth: ["narrow", "medium", "wide", "full"],
    font: ["book", "serif", "sans"],
    view: ["scroll", "paged"],
    columns: ["1", "2"]
  };
  var reading = { textSize: "100", lineSpacing: "book", pageWidth: "medium", font: "book", view: "scroll", columns: "1" };
  var placeTimer = 0;

  // The paged view (docs/SPEC.md section 7). The chapter is laid out in
  // columns as tall as the page, and the frame shows one page at a time by
  // scrolling its own document. Pages run left to right, right to left in
  // a right-to-left chapter, and down in vertical text, which has one
  // column. PAGE_GAP is the space between columns, hidden between pages.
  var PAGE_GAP = 48;
  var MIN_COLUMN = 280;

  // Messages to the host

  function post(message) {
    var json = JSON.stringify(message);
    if (webView2Bridge) {
      webView2Bridge.postMessage(json);
    } else if (webKitBridge) {
      webKitBridge.postMessage(json);
    }
  }

  function reportRendered(state) {
    if (!firstRenderSent) {
      firstRenderSent = true;
      post({ type: "rendered", state: state });
      if (testActions !== null) {
        window.setTimeout(runTestActions, 200);
      }
    }
  }

  // Test runs only (docs/SPEC.md section 9): the steps the host passes from
  // LEANBOOK_TEST_ACTIONS, carried out once the first page shows. The host
  // checks the page after the reader says it is done.
  var testActions = null;

  function pause(milliseconds) {
    return new Promise(function (resolve) {
      window.setTimeout(resolve, milliseconds);
    });
  }

  function paragraphSize() {
    var doc = frameDocument();
    var paragraph = doc && doc.querySelector("p");
    return paragraph ? Math.round(parseFloat(doc.defaultView.getComputedStyle(paragraph).fontSize) * 10) / 10 : 0;
  }

  function runTestActions() {
    var steps = String(testActions || "").split(";").map(function (step) {
      return step.trim();
    }).filter(Boolean);
    testActions = null;
    var next = function (index) {
      if (index >= steps.length) {
        savePlace();
        post({ type: "actionsDone" });
        return;
      }
      Promise.resolve(runTestAction(steps[index])).then(function () {
        next(index + 1);
      });
    };
    next(0);
  }

  // Runs a step that may turn to another chapter, and waits for it.
  function afterTurn(action) {
    var before = book ? book.spineIndex : -1;
    var loaded = book ? book.loadedUrl : "";
    action();
    if (book && (book.spineIndex !== before || book.loadedUrl !== loaded)) {
      return waitForChapter();
    }
    return pause(250);
  }

  // Whether the first character of a place is inside the reading area.
  function isPlaceInView(place) {
    var doc = frameDocument();
    var found = doc && parsePlace(place) ? findPlace(doc, parsePlace(place)) : null;
    if (!found || !found.node) {
      return false;
    }
    var box = charBox(found.node, found.offset);
    var frame = elements.chapterFrame.getBoundingClientRect();
    var view = elements.docScroller.getBoundingClientRect();
    return box.right > 0 && box.bottom > 0 && box.left < frame.width && box.top < frame.height &&
      frame.left + box.right > view.left && frame.left + box.left < view.right &&
      frame.top + box.bottom > view.top && frame.top + box.top < view.bottom;
  }

  function runTestAction(step) {
    var colon = step.indexOf(":");
    var name = colon < 0 ? step : step.slice(0, colon);
    var value = colon < 0 ? "" : step.slice(colon + 1);
    var scroller = elements.docScroller;
    switch (name) {
      case "chapter":
        showChapter(Number(value), "", null, "contents");
        return waitForChapter();
      case "next":
        nextChapter();
        return waitForChapter();
      case "scroll":
        // As the reader would: the hold on the start or a place ends.
        releaseStart();
        if (book && book.vertical) {
          // The view of a vertical chapter scrolls from the right (below).
          scroller.scrollLeft = -(scroller.scrollWidth - scroller.clientWidth) * Number(value);
        } else {
          scroller.scrollTop = (scroller.scrollHeight - scroller.clientHeight) * Number(value);
        }
        return pause(600);
      case "tab":
        tabByPosition(Number(value));
        return waitForChapter();
      case "closeTab":
        if (book) {
          var others = books.length > 1;
          closeTab(book);
          return others ? waitForChapter() : pause(100);
        }
        return pause(0);
      case "textSize":
      case "lineSpacing":
      case "pageWidth":
      case "font":
      case "view":
      case "columns":
        setReading(name, value);
        return pause(400);
      case "nextPage":
      case "previousPage":
        return afterTurn(name === "nextPage" ? nextPage : previousPage);
      case "page":
        releaseStart();
        goToPage(value === "end" ? (book ? book.pages - 1 : 0) : Number(value));
        savePlace();
        return pause(200);
      case "key":
        // A key as the reader would press it in the chapter.
        return afterTurn(function () {
          var doc = frameDocument();
          var target = doc && doc.body ? doc.body : elements.docScroller;
          target.dispatchEvent(new target.ownerDocument.defaultView.KeyboardEvent("keydown", {
            key: value === "Space" ? " " : value.replace(/^Shift\+/, "").replace("Space", " "),
            shiftKey: /^Shift\+/.test(value), bubbles: true, cancelable: true
          }));
        });
      case "wheel":
        // One movement of the wheel by N notches, as quick events.
        return afterTurn(function () {
          var notches = Math.min(Math.abs(Number(value)) || 1, 10);
          for (var notch = 0; notch < notches; notch += 1) {
            elements.docScroller.dispatchEvent(new WheelEvent("wheel", {
              deltaY: Number(value) < 0 ? -100 : 100, bubbles: true, cancelable: true
            }));
          }
        }).then(function () {
          return pause(250);
        });
      case "nudge":
        // Moves the chapter's own view by a number of pages, as focus or a
        // selection can, without a page turn.
        releaseStart();
        if (book && book.pageStep && frameDocument()) {
          var nudged = Number(value) * book.pageStep;
          frameDocument().defaultView.scrollTo(book.vertical ? 0 : (book.pageRtl ? -nudged : nudged),
            book.vertical ? nudged : 0);
        }
        return pause(400);
      case "click":
        // The page buttons, or the margin of the page on one side.
        return afterTurn(function () {
          if (value === "nextPage" || value === "previousPage") {
            elements[value].click();
          } else {
            var box = elements.chapterSheet.getBoundingClientRect();
            elements.chapterSheet.dispatchEvent(new MouseEvent("click", {
              clientX: value === "left" ? box.left + 4 : box.right - 4,
              clientY: box.top + box.height / 2, bubbles: true, cancelable: true
            }));
          }
        });
      case "find":
        elements.findInput.value = value;
        runFind(value);
        return waitForFind();
      case "findResult":
        return afterTurn(function () {
          chooseResult(Number(value));
        });
      case "findNext":
        return afterTurn(function () {
          stepResult(1);
        });
      case "openSettings":
        openSettings(false);
        return pause(200);
      case "language":
        // As a person would: the language's button in Settings.
        var choice = elements.settingsPanel.querySelector('input[name="settings-language"][value="' + value + '"]');
        if (choice) {
          choice.click();
        }
        return pause(300);
      case "press":
        // A key pressed where the focus is.
        var focused = document.activeElement || document.body;
        focused.dispatchEvent(new KeyboardEvent("keydown", {
          key: value.replace(/^Shift\+/, ""), shiftKey: /^Shift\+/.test(value), bubbles: true, cancelable: true
        }));
        return pause(150);
      case "noteFocus":
        // Notes where the focus is, for the check of the focus path.
        var noted = document.activeElement;
        var name = noted && noted !== document.body
          ? noted.id || noted.localName + ":" + noted.textContent.trim().slice(0, 24) : "none";
        root.dataset.focusPath = (root.dataset.focusPath ? root.dataset.focusPath + ">" : "") + name;
        return pause(0);
      case "clearPlaces":
        post({ type: "clearPlaces" });
        return pause(300);
      case "bookmark":
      case "showBookmarks":
      case "clickClearBookmarks":
        // The buttons a person would press.
        ({ bookmark: elements.addBookmark, showBookmarks: elements.showBookmarks,
          clickClearBookmarks: elements.clearBookmarks })[name].click();
        return pause(300);
      case "goBookmark":
        return afterTurn(function () {
          goToBookmark(Number(value));
        });
      case "removeBookmark":
        elements.bookmarksList.querySelectorAll(".bookmark-remove")[Number(value)].click();
        return pause(300);
      case "back":
        return afterTurn(goBack);
      case "release":
        // As the reader's first touch would, so the place is read from the
        // page again. Notes whether the marked place is in view.
        releaseStart();
        root.dataset.markInView = isPlaceInView(root.dataset.markedPlace) ? "1" : "0";
        return pause(0);
      case "wait":
        return pause(Math.min(Number(value) || 0, 5000));
      case "mark":
        // Notes the place, the first paragraph's size and the number of
        // pages now, so the check can compare them after later steps.
        savePlace();
        root.dataset.markedPlace = book ? book.place : "";
        root.dataset.markedParagraphPx = String(paragraphSize());
        root.dataset.markedPages = String(book && isPaged() ? book.pages : 0);
        return pause(0);
      default:
        return pause(0);
    }
  }

  // Interface text

  function t(key, values) {
    return Text.text(language, key, values);
  }

  function translatePage() {
    root.lang = language;
    document.querySelectorAll("[data-i18n]").forEach(function (element) {
      element.textContent = t(element.dataset.i18n);
    });
    ["aria-label", "title", "placeholder"].forEach(function (attribute) {
      var data = "i18n" + attribute.replace(/(^|-)([a-z])/g, function (whole, dash, letter) {
        return letter.toUpperCase();
      });
      document.querySelectorAll("[data-i18n-" + attribute + "]").forEach(function (element) {
        element.setAttribute(attribute, t(element.dataset[data]));
      });
    });
  }

  function announce(message) {
    elements.liveStatus.textContent = "";
    window.setTimeout(function () {
      elements.liveStatus.textContent = message;
    }, 30);
  }

  function showStatus(message, tone) {
    window.clearTimeout(toastTimer);
    elements.status.textContent = message;
    elements.status.dataset.tone = tone === "warning" || tone === "error" ? tone : "info";
    elements.status.hidden = !message;
    toastTimer = window.setTimeout(function () {
      elements.status.hidden = true;
    }, tone === "warning" || tone === "error" ? 8000 : 5000);
  }

  // Theme

  function themeDisplayName(theme) {
    return theme === "system"
      ? t("theme.systemShown", { theme: t(systemTheme.matches ? "theme.dark" : "theme.light") })
      : t("theme." + theme);
  }

  function isDarkTheme() {
    return currentTheme === "dark" || currentTheme === "dim" || currentTheme === "dusk" ||
      (currentTheme === "system" && systemTheme.matches);
  }

  function applyTheme(theme) {
    currentTheme = THEMES.indexOf(theme) > 0 ? theme : "system";
    if (currentTheme === "system") {
      root.removeAttribute("data-theme");
    } else {
      root.setAttribute("data-theme", currentTheme);
    }
    elements.themeLabel.textContent = t("theme." + currentTheme);
    elements.themeSwatch.dataset.swatch = currentTheme;
    var name = themeDisplayName(currentTheme);
    elements.themeButton.setAttribute("aria-label", t("theme.buttonLabel", { name: name }));
    elements.themeButton.title = t("theme.buttonTitle", { name: name });
    updateSettingsPanel();
    styleChapter();
  }

  function chooseTheme(theme) {
    applyTheme(theme);
    post({ type: "setTheme", theme: currentTheme });
  }

  function cycleTheme() {
    chooseTheme(THEMES[(THEMES.indexOf(currentTheme) + 1) % THEMES.length]);
    announce(themeDisplayName(currentTheme));
  }

  systemTheme.addEventListener("change", function () {
    applyTheme(currentTheme);
  });

  // The chapter frame. Its document is the book's, rewritten by the core
  // from an allow list and served with a policy that runs nothing
  // (docs/SPEC.md section 4); the frame's sandbox allows no scripts either.
  // The reader reaches into it only to style, size and follow links.

  function frameDocument() {
    try {
      var doc = elements.chapterFrame.contentDocument;
      return doc && doc.documentElement && book && book.loadedUrl &&
        doc.URL === book.loadedUrl ? doc : null;
    } catch (error) {
      return null;
    }
  }

  // The reader's look for a chapter. It comes first in the chapter's head,
  // so the book's own styles win in the Light theme. In the dark themes the
  // text, links and backgrounds follow the theme so that text stays
  // readable; pictures are left as they are.
  function chapterCss() {
    var styles = window.getComputedStyle(root);
    var token = function (name) {
      return styles.getPropertyValue(name).trim();
    };
    var dark = isDarkTheme();
    var css =
      ":root{color-scheme:" + (dark ? "dark" : "light") + ";}" +
      "html{height:auto!important;min-height:0!important;overflow:hidden!important;" +
      "background:transparent!important;color:" + token("--text-primary") + ";" +
      "font-family:Georgia,\"Noto Serif\",\"Times New Roman\",serif;font-size:18px;line-height:1.6;" +
      "overflow-wrap:break-word;}" +
      "body{margin:0;min-height:0!important;}" +
      "img,svg,video{max-width:100%;}img{height:auto;}" +
      "a{color:" + token("--link") + ";}" +
      "::selection{background:" + token("--selection") + ";}" +
      // The result Find shows (showFindHit), in the system's colours under
      // high contrast.
      "::highlight(leanbook-find){background-color:" + token("--find-hit") + ";color:inherit;}" +
      "@media (forced-colors:active){::highlight(leanbook-find){background-color:Mark;color:MarkText;}}" +
      readingCss();
    if (dark) {
      css +=
        "html,body{background:transparent!important;color:" + token("--text-primary") + "!important;}" +
        "body *:not(svg):not(svg *){color:inherit!important;background-color:transparent!important;" +
        "border-color:" + token("--border-strong") + "!important;text-shadow:none!important;}" +
        "a,a *{color:" + token("--link") + "!important;}";
    }
    return css + pageCss();
  }

  function isPaged() {
    return reading.view === "paged";
  }

  // The paged view's layout of a chapter: as wide and as tall as one page,
  // with its columns, and pictures no taller than a page.
  function pageCss() {
    var box = book && book.pageBox;
    if (!isPaged() || !box) {
      return "";
    }
    // Both the count and the width: WebKit makes no columns for a count of
    // 1 alone, and a column's width runs down the page in vertical text.
    var across = book.vertical ? box.height : box.width;
    var column = Math.floor((across - (box.columns - 1) * PAGE_GAP) / box.columns);
    return "html{width:" + box.width + "px!important;height:" + box.height + "px!important;" +
      "min-width:0!important;max-width:none!important;min-height:0!important;max-height:none!important;" +
      "margin:0!important;padding:0!important;overflow:hidden!important;" +
      "column-count:" + box.columns + "!important;column-width:" + column + "px!important;" +
      "column-gap:" + PAGE_GAP + "px!important;column-fill:auto!important;}" +
      "img,svg,video{max-height:" + box.height + "px!important;object-fit:contain;break-inside:avoid;}";
  }

  // The text options over the book's own styles. The text size scales the
  // book's own base size, so a book's headings and notes keep their
  // proportions; line spacing and the reader's fonts replace the book's.
  var READER_FONTS = {
    serif: "\"Noto Serif\",Georgia,\"DejaVu Serif\",\"Times New Roman\",serif",
    sans: "\"IBM Plex Sans\",\"Noto Sans\",\"DejaVu Sans\",system-ui,sans-serif"
  };

  function readingCss() {
    var css = "";
    var size = Number(reading.textSize) || 100;
    if (size !== 100 && book && book.baseFontPx) {
      css += "body{font-size:" + (book.baseFontPx * size / 100).toFixed(2) + "px!important;}";
    }
    if (reading.lineSpacing !== "book") {
      css += "body,body *:not(svg):not(svg *){line-height:" + reading.lineSpacing + "!important;}";
    }
    if (READER_FONTS[reading.font]) {
      if (reading.font === "sans") {
        css += "@font-face{font-family:\"IBM Plex Sans\";font-weight:400;" +
          "src:url(/fonts/ibm-plex-sans-latin-400-normal.woff2) format(\"woff2\");}";
      }
      css += "body,body *:not(code):not(pre):not(kbd):not(samp):not(svg):not(svg *)" +
        "{font-family:" + READER_FONTS[reading.font] + "!important;}";
    }
    return css;
  }

  function styleChapter() {
    var doc = frameDocument();
    if (!doc) {
      return;
    }
    var style = doc.getElementById("leanbook-reader-style");
    if (!style) {
      style = doc.createElement("style");
      style.id = "leanbook-reader-style";
      var head = doc.head || doc.documentElement.insertBefore(doc.createElement("head"), doc.body);
      head.insertBefore(style, head.firstChild);
    }
    if (!book.baseFontPx && doc.body) {
      // The book's own base size, read once per chapter before any is set.
      style.textContent = chapterCss();
      book.baseFontPx = parseFloat(doc.defaultView.getComputedStyle(doc.body).fontSize) || 18;
    }
    style.textContent = chapterCss();
    sizeFrame();
  }

  function isVertical(doc) {
    var mode = function (element) {
      if (!element) {
        return "";
      }
      var style = doc.defaultView.getComputedStyle(element);
      return style.writingMode || style.webkitWritingMode || "";
    };
    return /^vertical/.test(mode(doc.documentElement)) || /^vertical/.test(mode(doc.body));
  }

  function sizeFrame() {
    var doc = frameDocument();
    if (!doc) {
      return;
    }
    if (isPaged()) {
      sizePages(doc);
      return;
    }
    var frame = elements.chapterFrame;
    book.pageBox = null;
    if (doc.defaultView.scrollX || doc.defaultView.scrollY) {
      doc.defaultView.scrollTo(0, 0);
    }
    if (book.vertical) {
      // Vertical text starts at the right, and so does the view: the reading
      // area is right to left for a vertical chapter (reader.css), so a
      // scroll offset of 0 is the chapter's start. When the chapter grows
      // wider as its fonts arrive, it grows to the left and the view keeps
      // its place. A view reset by layout lands on the start, not the end.
      // Measuring from the left edge instead once left a first launch on the
      // Windows runner at the chapter's far left.
      var scroller = elements.docScroller;
      // The width first, so a horizontal scrollbar takes its height before
      // the frame's height is fitted to what is left. The page must not
      // scroll up and down: on Windows a vertical scrollbar would take width
      // from the view after it was placed at the right edge.
      fitVerticalWidth(doc, frame);
      // The rest of the column, from the top of the reading area to the
      // margin below the chapter buttons, is measured from its boxes. The
      // scroll height is not used: WebView2 at times leaves that margin out
      // of it, so the frame had two heights in turn, and the text broke into
      // other columns each time.
      var row = elements.chapterNav;
      var rest = row.getBoundingClientRect().bottom + parseFloat(window.getComputedStyle(row).marginBottom) -
        scroller.getBoundingClientRect().top + scroller.scrollTop - frame.getBoundingClientRect().height;
      frame.style.height = Math.max(240, Math.floor(scroller.clientHeight - rest)) + "px";
      // The height sets how many columns the text needs.
      fitVerticalWidth(doc, frame);
      noteSize(doc, frame.style.width + "x" + frame.style.height + "@" + scroller.clientHeight);
      if (book.hold) {
        applyHold();
      }
    } else {
      frame.style.width = "";
      var rect = doc.documentElement.getBoundingClientRect();
      var body = doc.body ? doc.body.getBoundingClientRect() : rect;
      frame.style.height = Math.ceil(Math.max(rect.height, body.bottom, 32)) + "px";
      noteSize(doc, frame.style.height);
      if (book.hold) {
        applyHold();
      }
    }
  }

  // Makes the frame as wide as a vertical chapter. The chapter's own box is
  // measured, because its scroll width is never less than the frame's: a
  // frame that was once too wide, after larger text or a first measure at a
  // low height, would stay so. What reaches past the box is added.
  function fitVerticalWidth(doc, frame) {
    var html = doc.documentElement;
    frame.style.width = Math.max(32, Math.ceil(html.getBoundingClientRect().width)) + "px";
    if (html.scrollWidth > html.clientWidth) {
      frame.style.width = Math.ceil(html.scrollWidth) + "px";
    }
  }

  // The page: the sheet's inner size, and two columns where they fit.
  function measurePageBox() {
    var sheet = elements.chapterSheet;
    var style = window.getComputedStyle(sheet);
    var width = Math.max(120, Math.floor(sheet.clientWidth - parseFloat(style.paddingLeft) -
      parseFloat(style.paddingRight)));
    var height = Math.max(120, Math.floor(sheet.clientHeight - parseFloat(style.paddingTop) -
      parseFloat(style.paddingBottom)));
    var columns = !book.vertical && reading.columns === "2" && width >= 2 * MIN_COLUMN + PAGE_GAP ? 2 : 1;
    return { width: width, height: height, columns: columns };
  }

  function sizePages(doc) {
    var frame = elements.chapterFrame;
    var box = measurePageBox();
    var old = book.pageBox;
    book.pageBox = box;
    frame.style.width = box.width + "px";
    frame.style.height = box.height + "px";
    if (!old || old.width !== box.width || old.height !== box.height || old.columns !== box.columns) {
      var style = doc.getElementById("leanbook-reader-style");
      if (style) {
        style.textContent = chapterCss();
      }
    }
    var html = doc.documentElement;
    book.pageRtl = !book.vertical && doc.defaultView.getComputedStyle(html).direction === "rtl";
    book.pageStep = (book.vertical ? box.height : box.width) + PAGE_GAP;
    var extent = book.vertical ? html.scrollHeight : html.scrollWidth;
    book.pages = Math.max(1, Math.ceil((extent + PAGE_GAP - 2) / book.pageStep));
    elements.readerPane.dataset.columnsShown = String(box.columns);
    elements.readerPane.dataset.pageBox = box.width + "x" + box.height;
    elements.readerPane.dataset.pageStep = String(book.pageStep);
    if (book.hold) {
      applyHold();
    } else {
      goToPage(book.page);
    }
  }

  // Shows a page of the chapter, from 0, in the paged view.
  function goToPage(page) {
    var doc = frameDocument();
    if (!book || !doc || !isPaged() || !book.pageStep) {
      return;
    }
    book.page = Math.max(0, Math.min(book.pages - 1, Math.floor(page) || 0));
    var offset = book.page * book.pageStep;
    if (book.vertical) {
      doc.defaultView.scrollTo(0, offset);
    } else {
      doc.defaultView.scrollTo(book.pageRtl ? -offset : offset, 0);
    }
    updatePageControls();
  }

  // The page a box of the chapter (in the frame's view) is on.
  function pageOfBox(rect) {
    var view = frameDocument().defaultView;
    if (book.vertical) {
      return Math.floor(((rect.top + rect.bottom) / 2 + view.scrollY) / book.pageStep);
    }
    var middle = (rect.left + rect.right) / 2 + view.scrollX;
    return Math.floor((book.pageRtl ? book.pageBox.width - middle : middle) / book.pageStep);
  }

  // A page moved by something other than a page turn, such as focus or a
  // selection, settles on the page it moved to.
  function onFrameScroll() {
    var doc = frameDocument();
    if (!book || !doc || !isPaged() || !book.pageStep) {
      return;
    }
    var view = doc.defaultView;
    var offset = book.vertical ? view.scrollY : Math.abs(view.scrollX);
    var page = Math.round(offset / book.pageStep);
    if (page !== book.page || Math.abs(offset - page * book.pageStep) > 1) {
      goToPage(page);
      if (!book.hold) {
        savePlaceSoon();
      }
    }
  }

  // The last frame heights set, with the chapter each was measured in, for
  // the smoke probe when a test finds a frame of the wrong height.
  function noteSize(doc, height) {
    var log = (elements.readerPane.dataset.sizeLog || "").split(" ").filter(Boolean);
    log.push((doc.title || "?").replace(/\s+/g, "_").slice(0, 12) + "=" + height);
    elements.readerPane.dataset.sizeLog = log.slice(-8).join(" ");
  }

  // Brings an element of the chapter into view, in the scroller.
  function scrollToElement(element) {
    if (isPaged()) {
      goToPage(pageOfBox(element.getBoundingClientRect()));
      return;
    }
    var scroller = elements.docScroller;
    var frameBox = elements.chapterFrame.getBoundingClientRect();
    var scrollerBox = scroller.getBoundingClientRect();
    var box = element.getBoundingClientRect();
    if (book.vertical) {
      scroller.scrollLeft += frameBox.left + box.right - scrollerBox.right + 24;
    } else {
      scroller.scrollTop += frameBox.top + box.top - scrollerBox.top - 24;
    }
  }

  function scrollToStart() {
    var scroller = elements.docScroller;
    if (isPaged()) {
      goToPage(0);
      return;
    }
    scroller.scrollTop = 0;
    // Vertical writing starts at the right, where the view's offset is 0.
    scroller.scrollLeft = 0;
  }

  function scrollToEnd() {
    var scroller = elements.docScroller;
    if (isPaged()) {
      goToPage(book.pages - 1);
    } else if (book.vertical) {
      scroller.scrollLeft = -(scroller.scrollWidth - scroller.clientWidth);
    } else {
      scroller.scrollTop = scroller.scrollHeight;
    }
  }

  function findFragment(doc, fragment) {
    if (!doc || !fragment) {
      return null;
    }
    var element = doc.getElementById(fragment);
    if (!element) {
      var named = doc.getElementsByName(fragment);
      element = named.length ? named[0] : null;
    }
    return element;
  }

  // The place in a book (docs/SPEC.md section 7): the chapter, the path of
  // child elements from its body to the element that holds the first text in
  // view, and how many characters into that element it starts. It does not
  // depend on the text size, the page width or the window.

  function parsePlace(place) {
    var match = /^v1;(\d{1,7});((?:\d{1,7}(?:\/\d{1,7}){0,63})?);(\d{1,7})$/.exec(String(place || ""));
    if (!match) {
      return null;
    }
    return {
      spine: Number(match[1]),
      path: match[2] ? match[2].split("/").map(Number) : [],
      offset: Number(match[3])
    };
  }

  // Text nodes of an element in order, leaving out style sheets and empty
  // text when only text that shows is wanted.
  function textWalker(doc, container, shownOnly) {
    return doc.createTreeWalker(container, NodeFilter.SHOW_TEXT, {
      acceptNode: function (node) {
        var parent = node.parentElement;
        if (!parent || /^(style|script|title)$/i.test(parent.localName)) {
          return NodeFilter.FILTER_REJECT;
        }
        return !shownOnly || /\S/.test(node.data) ? NodeFilter.FILTER_ACCEPT : NodeFilter.FILTER_SKIP;
      }
    });
  }

  function charBox(node, index) {
    var range = node.ownerDocument.createRange();
    range.setStart(node, index);
    range.setEnd(node, Math.min(index + 1, node.data.length));
    var rects = range.getClientRects();
    return rects.length ? rects[0] : range.getBoundingClientRect();
  }

  // The part of the chapter in view, in the chapter's own coordinates.
  function visibleRegion() {
    var frameBox = elements.chapterFrame.getBoundingClientRect();
    var scrollerBox = elements.docScroller.getBoundingClientRect();
    return {
      top: scrollerBox.top - frameBox.top,
      right: scrollerBox.left + elements.docScroller.clientWidth - frameBox.left
    };
  }

  // The first character in view: below the top of the view, or for vertical
  // text left of its right edge.
  function firstVisibleText(doc) {
    var inView;
    if (isPaged() && book.pageBox) {
      // The page is the frame's view; earlier pages are before its edge.
      var width = book.pageBox.width;
      inView = book.vertical ? function (box) { return box.bottom > 1; }
        : book.pageRtl ? function (box) { return box.left < width - 1; }
          : function (box) { return box.right > 1; };
    } else {
      var region = visibleRegion();
      var vertical = book.vertical;
      inView = function (box) {
        return vertical ? box.left < region.right - 1 : box.bottom > region.top + 1;
      };
    }
    var walker = textWalker(doc, doc.body, true);
    for (var node = walker.nextNode(); node; node = walker.nextNode()) {
      var range = doc.createRange();
      range.selectNodeContents(node);
      var box = range.getBoundingClientRect();
      if ((box.width === 0 && box.height === 0) || !inView(box)) {
        continue;
      }
      var low = 0;
      var high = node.data.length - 1;
      while (low < high) {
        var middle = (low + high) >> 1;
        if (inView(charBox(node, middle))) {
          high = middle;
        } else {
          low = middle + 1;
        }
      }
      return { node: node, offset: low };
    }
    return null;
  }

  function elementPath(body, element) {
    var path = [];
    var node = element;
    for (; node && node !== body; node = node.parentElement) {
      var index = 0;
      for (var sibling = node.previousElementSibling; sibling; sibling = sibling.previousElementSibling) {
        index += 1;
      }
      path.unshift(index);
    }
    return node === body && path.length <= 64 ? path.join("/") : null;
  }

  function textOffset(doc, element, target, offset) {
    var walker = textWalker(doc, element, false);
    var count = 0;
    for (var node = walker.nextNode(); node; node = walker.nextNode()) {
      if (node === target) {
        return count + offset;
      }
      count += node.data.length;
    }
    return count;
  }

  function currentPlace() {
    var doc = frameDocument();
    if (!book || !doc || !doc.body) {
      return "";
    }
    var start = "v1;" + book.spineIndex + ";;0";
    if (isAtStart()) {
      return start;
    }
    var found = firstVisibleText(doc);
    var path = found ? elementPath(doc.body, found.node.parentElement) : null;
    if (path === null) {
      return start;
    }
    var offset = textOffset(doc, found.node.parentElement, found.node, found.offset);
    return offset > 1000000 ? start : "v1;" + book.spineIndex + ";" + path + ";" + offset;
  }

  // Where a place is in the chapter shown: its element, and the text node
  // and offset of its character when the element has it. Nothing for the
  // chapter's start, or a place this chapter does not have.
  function findPlace(doc, parsed) {
    var element = doc.body;
    for (var index = 0; index < parsed.path.length && element; index += 1) {
      element = element.children[parsed.path[index]];
    }
    if (!element || (!parsed.path.length && parsed.offset === 0)) {
      return null;
    }
    var walker = textWalker(doc, element, false);
    var remaining = parsed.offset;
    for (var node = walker.nextNode(); node; node = walker.nextNode()) {
      if (remaining < node.data.length) {
        return { element: element, node: node, offset: remaining };
      }
      remaining -= node.data.length;
    }
    return { element: element, node: null, offset: 0 };
  }

  // Scrolls the chapter so the place's character is first in view.
  function scrollToPlace(place) {
    var doc = frameDocument();
    var parsed = parsePlace(place);
    if (!doc || !doc.body || !parsed || parsed.spine !== book.spineIndex) {
      return;
    }
    var found = findPlace(doc, parsed);
    if (!found) {
      scrollToStart();
      return;
    }
    var box = found.node ? charBox(found.node, found.offset) : found.element.getBoundingClientRect();
    if (isPaged()) {
      goToPage(pageOfBox(box));
      return;
    }
    var region = visibleRegion();
    var share = book.hold === place ? book.holdLead || 0 : 0;
    var lead = Math.round(share * (book.vertical ? elements.docScroller.clientWidth : elements.docScroller.clientHeight));
    if (book.vertical) {
      elements.docScroller.scrollLeft += box.right - region.right + lead;
    } else {
      elements.docScroller.scrollTop += box.top - region.top - lead;
    }
  }

  // The place is saved a moment after the view stops moving, and on leaving
  // a chapter or a book. The host keeps it with the book's key.
  function savePlaceSoon() {
    window.clearTimeout(placeTimer);
    placeTimer = window.setTimeout(savePlace, 400);
  }

  // The place shown: the one held, or the first character in view.
  function shownPlace() {
    return book.hold && book.hold.indexOf("v1;") === 0 ? book.hold : currentPlace();
  }

  function savePlace() {
    window.clearTimeout(placeTimer);
    placeTimer = 0;
    if (!book || !frameDocument()) {
      return;
    }
    var place = shownPlace();
    if (!place) {
      return;
    }
    elements.readerPane.dataset.place = place;
    if (place !== book.place) {
      book.place = place;
      if (/^[0-9a-f]{16}$/.test(String(book.report.key || ""))) {
        post({ type: "place", key: book.report.key, place: place });
      }
    }
  }

  // Following links. Web links open in the browser on a click; links into
  // the book go to their chapter; anything else does nothing.

  function archivePathFromUrl(url) {
    if (!book || url.pathname.indexOf(book.base) !== 0) {
      return null;
    }
    try {
      return url.pathname.slice(book.base.length).split("/").map(decodeURIComponent).join("/");
    } catch (error) {
      return null;
    }
  }

  function decodeFragment(hash) {
    if (!hash || hash.length < 2) {
      return "";
    }
    try {
      return decodeURIComponent(hash.slice(1));
    } catch (error) {
      return hash.slice(1);
    }
  }

  function onChapterClick(event) {
    if (event.button !== 0) {
      return;
    }
    var target = event.target;
    var link = target && target.closest ? target.closest("a") : null;
    if (!link) {
      return;
    }
    event.preventDefault();
    var href = link.getAttribute("href");
    if (!href) {
      return;
    }
    var kind = link.getAttribute("data-leanbook-link");
    var doc = link.ownerDocument;
    var url;
    try {
      url = new URL(href, doc.baseURI);
    } catch (error) {
      return;
    }
    if (kind === "external") {
      post({ type: "openExternal", url: url.href });
      return;
    }
    if (kind === "fragment") {
      var element = findFragment(doc, decodeFragment(url.hash));
      if (element) {
        rememberPlace();
        scrollToElement(element);
      }
      return;
    }
    if (kind === "internal") {
      var index = spineIndexOf(archivePathFromUrl(url));
      if (index >= 0) {
        rememberPlace();
        showChapter(index, decodeFragment(url.hash), null, "link");
      }
    }
  }

  // The chapter frame does not scroll; keys pressed in it turn pages or
  // scroll the reader, by the shortcut table.
  function onChapterKey(event) {
    runShortcut(event);
  }

  function onChapterLoaded() {
    var doc = frameDocument();
    if (!book || !doc) {
      return;
    }
    var html = doc.documentElement;
    // Chinese, Japanese and right-to-left text need the book's language
    // where a chapter does not state its own.
    if (!html.getAttribute("lang") && !html.getAttribute("xml:lang") && book.report.language) {
      html.setAttribute("lang", book.report.language);
    }
    var primary = String(book.report.language || "").toLowerCase().split("-")[0];
    if (!html.getAttribute("dir") && RTL_LANGUAGES.indexOf(primary) >= 0) {
      html.setAttribute("dir", "rtl");
    }
    book.baseFontPx = 0;
    styleChapter();
    book.vertical = isVertical(doc);
    if (book.vertical) {
      elements.readerPane.setAttribute("data-vertical", "");
    } else {
      elements.readerPane.removeAttribute("data-vertical");
    }
    sizeFrame();
    if (window.ResizeObserver) {
      if (book.resizeObserver) {
        book.resizeObserver.disconnect();
      }
      book.resizeObserver = new window.ResizeObserver(function () {
        sizeFrame();
      });
      book.resizeObserver.observe(html);
      if (doc.body) {
        book.resizeObserver.observe(doc.body);
      }
    }
    doc.addEventListener("click", onChapterClick, true);
    doc.addEventListener("auxclick", function (event) {
      event.preventDefault();
    }, true);
    doc.addEventListener("keydown", onChapterKey);
    doc.addEventListener("wheel", onPagedWheel, { passive: false });
    doc.defaultView.addEventListener("scroll", onFrameScroll);
    ["wheel", "keydown", "pointerdown", "touchstart"].forEach(function (type) {
      doc.addEventListener(type, releaseStart, { capture: true, passive: true });
    });
    doc.addEventListener("mouseup", onBackButton);
    if (html.hasAttribute("data-leanbook-broken")) {
      showChapterNote(t("chapter.broken", { name: chapterName(book.spineIndex) }),
        book.report.spine[book.spineIndex].path);
    }
    var target = findFragment(doc, book.pendingFragment);
    book.pendingFragment = "";
    setHold(null);
    var place = parsePlace(book.pendingPlace);
    if (target) {
      scrollToElement(target);
    } else if (book.pendingScroll) {
      restoreScroll(book.pendingScroll);
    } else if (place && place.spine === book.spineIndex) {
      // A remembered place, held while fonts and pictures arrive.
      setHold(book.pendingPlace);
      applyHold();
    } else if (book.pendingEnd) {
      // The previous page from a chapter's first: the last page of this one.
      setHold("end");
      applyHold();
    } else {
      setHold("start");
      scrollToStart();
    }
    book.pendingScroll = null;
    book.pendingPlace = "";
    book.pendingEnd = false;
    // The frame is measured again a moment after the chapter loads. On the
    // Windows runner a chapter opened from Find once kept the height of the
    // chapter shown before it (cause not found), which left the result out
    // of view; a held place or result is placed again with the new height.
    [100, 300, 1000].forEach(function (delay) {
      window.setTimeout(function () {
        if (frameDocument() === doc) {
          sizeFrame();
        }
      }, delay);
    });
    if (book.pendingFind) {
      var hit = book.pendingFind;
      book.pendingFind = null;
      showFindHit(hit);
    }
    savePlace();
    resolveChapterWaiters();
    elements.docScroller.setAttribute("aria-busy", "false");
    root.dataset.renderState = "book";
    reportRendered("book");
  }

  elements.chapterFrame.addEventListener("load", onChapterLoaded);

  // A chapter that opens at its start, or at a remembered place, stays there
  // until the reader first scrolls, types, clicks or touches. Layout that
  // moves it before then is undone: fonts and pictures arriving, a new text
  // size or page width, a resized window. On the Windows runner a vertical
  // chapter was seen back at the far left after it had been placed at its
  // start.
  function applyHold() {
    if (!book || !book.hold) {
      return;
    }
    if (book.hold === "start") {
      scrollToStart();
    } else if (book.hold === "end") {
      scrollToEnd();
    } else {
      scrollToPlace(book.hold);
    }
  }

  // The hold is shown on the reader for the smoke probe, so a test that
  // finds the view moved can tell whether the hold had ended.
  // lead is the share of the view left above a held place in the scrolling
  // view, worked out each time the view is placed.
  function setHold(hold, lead) {
    if (book) {
      book.hold = hold;
      book.holdLead = hold ? lead || 0 : 0;
      elements.readerPane.dataset.hold = hold || "";
    }
  }

  // Holds the view where it is now, before a change of layout.
  function holdPlace() {
    if (book && !book.hold && frameDocument()) {
      setHold(book.place || currentPlace() || null);
    }
  }

  function isAtStart() {
    var scroller = elements.docScroller;
    if (isPaged()) {
      return !book || book.page === 0;
    }
    if (book && book.vertical) {
      return scroller.scrollLeft >= -2;
    }
    return scroller.scrollTop <= 2;
  }

  function releaseStart() {
    if (book && book.hold) {
      setHold(null);
    }
  }

  elements.docScroller.addEventListener("scroll", function () {
    if (!book) {
      return;
    }
    if (book.hold === "start" && !isAtStart()) {
      scrollToStart();
    } else if (!book.hold) {
      savePlaceSoon();
    }
  });
  ["wheel", "keydown", "pointerdown", "touchstart"].forEach(function (type) {
    elements.docScroller.addEventListener(type, releaseStart, { capture: true, passive: true });
  });

  // The reading area can change size while the window does not: a scroll
  // bar comes or goes, or the contents are shown or hidden. That keeps the
  // place as a resized window does. Without it a vertical chapter placed at
  // its start was once found at its far left on the Windows runner, on a
  // first launch.
  if (window.ResizeObserver) {
    new window.ResizeObserver(function () {
      holdPlace();
      sizeFrame();
    }).observe(elements.docScroller);
    // The page is the sheet's inside. Its size can change after the pages
    // were measured, as when two columns widen it: on the Windows runner a
    // page measured before that kept one column's width.
    new window.ResizeObserver(function () {
      var box = book && book.pageBox;
      if (!box || !isPaged()) {
        return;
      }
      var now = measurePageBox();
      if (now.width !== box.width || now.height !== box.height || now.columns !== box.columns) {
        holdPlace();
        sizeFrame();
      }
    }).observe(elements.chapterSheet);
  }

  // Chapters

  function chapterName(index) {
    var entries = book.report.contents;
    for (var position = 0; position < entries.length; position += 1) {
      if (entries[position].spine === index && entries[position].title) {
        return entries[position].title;
      }
    }
    return t("chapter.numbered", { number: index + 1 });
  }

  function spineIndexOf(path) {
    if (!book || path === null) {
      return -1;
    }
    var spine = book.report.spine;
    for (var index = 0; index < spine.length; index += 1) {
      if (spine[index].path === path) {
        return index;
      }
    }
    var lower = path.toLowerCase();
    for (var other = 0; other < spine.length; other += 1) {
      if (spine[other].path.toLowerCase() === lower) {
        return other;
      }
    }
    return -1;
  }

  function encodePath(path) {
    return path.split("/").map(encodeURIComponent).join("/");
  }

  function problemFor(index) {
    var problems = book.report.problems || [];
    for (var position = 0; position < problems.length; position += 1) {
      if (problems[position].spine === index) {
        return problems[position];
      }
    }
    return null;
  }

  function showChapterNote(message, path) {
    var note = elements.chapterNote;
    note.replaceChildren();
    note.appendChild(document.createTextNode(message + " "));
    if (path) {
      var code = document.createElement("code");
      code.textContent = path;
      note.appendChild(code);
    }
    note.setAttribute("data-chapter-note", "");
    note.hidden = false;
  }

  function hideChapterNote() {
    elements.chapterNote.hidden = true;
    elements.chapterNote.removeAttribute("data-chapter-note");
    elements.chapterNote.replaceChildren();
  }

  // The chapters the Next and Previous buttons visit: the linear ones.
  function neighbour(index, step) {
    var spine = book.report.spine;
    for (var next = index + step; next >= 0 && next < spine.length; next += step) {
      if (spine[next].linear) {
        return next;
      }
    }
    return -1;
  }

  // The page buttons and the position: shown in the paged view only.
  function updatePageControls() {
    if (!book) {
      return;
    }
    var paged = isPaged();
    var index = book.spineIndex;
    elements.previousPage.hidden = !paged;
    elements.nextPage.hidden = !paged;
    elements.previousPage.disabled = book.page <= 0 && neighbour(index, -1) < 0;
    elements.nextPage.disabled = book.page >= book.pages - 1 && neighbour(index, 1) < 0;
    var values = { current: index + 1, total: book.report.spine.length, page: book.page + 1, pages: book.pages };
    elements.chapterPosition.textContent = t(paged ? "page.position" : "chapter.position", values);
    if (paged) {
      elements.readerPane.dataset.page = String(book.page);
      elements.readerPane.dataset.pages = String(book.pages);
    } else {
      delete elements.readerPane.dataset.page;
      delete elements.readerPane.dataset.pages;
    }
  }

  function updateChapterControls() {
    var index = book.spineIndex;
    elements.previousChapter.disabled = neighbour(index, -1) < 0;
    elements.nextChapter.disabled = neighbour(index, 1) < 0;
    updatePageControls();
    var current = null;
    elements.contentsList.querySelectorAll("a[data-spine]").forEach(function (link) {
      if (Number(link.dataset.spine) === index && !current) {
        current = link;
        link.setAttribute("aria-current", "location");
      } else {
        link.removeAttribute("aria-current");
      }
    });
    rovingStops(elements.contentsList, "a[data-spine]", '[aria-current="location"]');
    if (current && current.scrollIntoView) {
      current.scrollIntoView({ block: "nearest" });
    }
  }

  // cause says what chose the chapter: open, next, previous, contents, link,
  // back, tab, place, find or bookmark. A test run prints it (LEANBOOK_CHAPTER), so a chapter that was
  // not asked for can be traced.
  function showChapter(index, fragment, scroll, cause) {
    if (!book || index < 0 || index >= book.report.spine.length) {
      return;
    }
    var sameChapter = index === book.spineIndex && frameDocument();
    book.spineIndex = index;
    // Screen readers name the frame by the chapter's title.
    elements.chapterFrame.title = chapterName(index);
    elements.readerPane.dataset.spine = String(index);
    post({ type: "chapter", index: index, cause: cause });
    if (sameChapter) {
      updateChapterControls();
      var element = findFragment(frameDocument(), fragment);
      // The reader asked for another place, so one held before is let go.
      setHold(null);
      if (element) {
        scrollToElement(element);
      } else if (book.pendingPlace) {
        setHold(book.pendingPlace);
        applyHold();
        book.pendingPlace = "";
      } else if (scroll) {
        restoreScroll(scroll);
      } else {
        scrollToStart();
      }
      savePlaceSoon();
      return;
    }
    hideChapterNote();
    var problem = problemFor(index);
    if (problem) {
      updateChapterControls();
      // A chapter that cannot be shown is named; the rest of the book reads.
      showChapterNote(t("chapter.missing", { name: chapterName(index) }), problem.path);
      book.loadedUrl = "";
      book.pendingPlace = "";
      elements.chapterFrame.src = "about:blank";
      elements.chapterFrame.style.height = "0px";
      root.dataset.renderState = "book";
      reportRendered("book");
      resolveChapterWaiters();
      return;
    }
    book.pendingFragment = fragment || "";
    book.pendingScroll = scroll || null;
    book.page = 0;
    book.loadedUrl = new URL(book.base + encodePath(book.report.spine[index].path), window.location.href).href;
    elements.docScroller.setAttribute("aria-busy", "true");
    // The chapter is asked for before the controls are brought up to date:
    // showing the current entry of the contents lays out the whole page, and
    // the host can read the chapter in that time.
    elements.chapterFrame.src = book.loadedUrl;
    updateChapterControls();
  }

  function nextChapter() {
    if (book) {
      var next = neighbour(book.spineIndex, 1);
      if (next >= 0) {
        showChapter(next, "", null, "next");
      }
    }
  }

  // Pages: the next and previous page in the paged view, crossing into the
  // next or previous chapter at either end; a screen in the scrolling view.
  function bookRightToLeft() {
    return !!book && (book.vertical || book.pageRtl || book.report.direction === "rtl");
  }

  function scrollView(direction, amount) {
    var scroller = elements.docScroller;
    if (book.vertical) {
      scroller.scrollBy({ left: -direction * (amount || scroller.clientWidth * 0.9) });
    } else {
      scroller.scrollBy({ top: direction * (amount || scroller.clientHeight * 0.9) });
    }
  }

  function nextPage() {
    if (!book) {
      return;
    }
    releaseStart();
    if (!isPaged()) {
      scrollView(1);
    } else if (book.page < book.pages - 1) {
      goToPage(book.page + 1);
      announcePage();
      savePlaceSoon();
    } else {
      nextChapter();
    }
  }

  function previousPage() {
    if (!book) {
      return;
    }
    releaseStart();
    if (!isPaged()) {
      scrollView(-1);
    } else if (book.page > 0) {
      goToPage(book.page - 1);
      announcePage();
      savePlaceSoon();
    } else {
      var previous = neighbour(book.spineIndex, -1);
      if (previous >= 0) {
        book.pendingEnd = true;
        showChapter(previous, "", null, "previous");
      }
    }
  }

  // A screen reader hears the new page's number after a page turn.
  function announcePage() {
    announce(t("page.position", { page: book.page + 1, pages: book.pages }));
  }

  function lineStep(direction) {
    if (!book) {
      return;
    }
    releaseStart();
    if (isPaged()) {
      (direction > 0 ? nextPage : previousPage)();
    } else {
      scrollView(direction, 48);
    }
  }

  // Left and Right follow the page: in a right-to-left or vertical book the
  // next page is on the left.
  function sidewaysStep(toRight) {
    if (!book) {
      return;
    }
    var forward = bookRightToLeft() ? !toRight : toRight;
    if (isPaged()) {
      (forward ? nextPage : previousPage)();
    } else {
      releaseStart();
      scrollView(forward ? 1 : -1, 48);
    }
  }

  function chapterEdge(end) {
    if (!book) {
      return;
    }
    releaseStart();
    if (end) {
      scrollToEnd();
    } else {
      scrollToStart();
    }
    savePlaceSoon();
  }

  // The wheel turns one page per movement in the paged view.
  var wheel = { total: 0, locked: false, timer: 0 };

  function onPagedWheel(event) {
    if (!book || !isPaged() || event.ctrlKey) {
      return;
    }
    event.preventDefault();
    window.clearTimeout(wheel.timer);
    wheel.timer = window.setTimeout(function () {
      wheel.locked = false;
      wheel.total = 0;
    }, 200);
    if (wheel.locked) {
      return;
    }
    var scale = event.deltaMode === 1 ? 16 : event.deltaMode === 2 ? 400 : 1;
    var sideways = Math.abs(event.deltaX) > Math.abs(event.deltaY);
    wheel.total += (sideways ? event.deltaX * (bookRightToLeft() ? -1 : 1) : event.deltaY) * scale;
    if (Math.abs(wheel.total) >= 40) {
      wheel.locked = true;
      (wheel.total > 0 ? nextPage : previousPage)();
      wheel.total = 0;
    }
  }

  elements.docScroller.addEventListener("wheel", onPagedWheel, { passive: false });
  elements.nextPage.addEventListener("click", nextPage);
  elements.previousPage.addEventListener("click", previousPage);
  // A click in the page's margin turns the page that way.
  elements.chapterSheet.addEventListener("click", function (event) {
    if (!book || !isPaged() || event.target !== elements.chapterSheet) {
      return;
    }
    var box = elements.chapterSheet.getBoundingClientRect();
    sidewaysStep(event.clientX > box.left + box.width / 2);
  });

  function previousChapter() {
    if (book) {
      var previous = neighbour(book.spineIndex, -1);
      if (previous >= 0) {
        showChapter(previous, "", null, "previous");
      }
    }
  }

  // Back after a link: the reader's own short history.

  function rememberPlace() {
    if (!book) {
      return;
    }
    book.history.push({
      spine: book.spineIndex,
      top: elements.docScroller.scrollTop,
      left: elements.docScroller.scrollLeft,
      place: currentPlace()
    });
    if (book.history.length > 100) {
      book.history.shift();
    }
  }

  function goBack() {
    if (!book || !book.history.length) {
      return;
    }
    var place = book.history.pop();
    showChapter(place.spine, "", { top: place.top, left: place.left, place: place.place }, "back");
  }

  // Back to a place in the history: the scroll offsets in the scrolling
  // view, the place itself in the paged view.
  function restoreScroll(scroll) {
    if (isPaged()) {
      if (scroll.place) {
        setHold(scroll.place);
        applyHold();
      }
      return;
    }
    elements.docScroller.scrollTop = scroll.top;
    elements.docScroller.scrollLeft = scroll.left;
  }

  function onBackButton(event) {
    if (event.button === 3) {
      event.preventDefault();
      goBack();
    }
  }

  document.addEventListener("mouseup", onBackButton);
  elements.nextChapter.addEventListener("click", nextChapter);
  elements.previousChapter.addEventListener("click", previousChapter);

  // Waiting for the chapter being loaded, for the test actions below.
  var chapterWaiters = [];

  function waitForChapter() {
    return new Promise(function (resolve) {
      chapterWaiters.push(resolve);
      window.setTimeout(resolve, 10000);
    });
  }

  function resolveChapterWaiters() {
    var waiting = chapterWaiters;
    chapterWaiters = [];
    waiting.forEach(function (resolve) {
      resolve();
    });
  }

  // Reading options: text size, line spacing, page width and font. A change
  // keeps the reader's place.

  function applyReading(values) {
    Object.keys(READING_CHOICES).forEach(function (name) {
      var value = values && String(values[name]);
      if (READING_CHOICES[name].indexOf(value) >= 0) {
        reading[name] = value;
      }
    });
    holdPlace();
    elements.readerPane.dataset.pageWidth = reading.pageWidth;
    elements.readerPane.dataset.view = reading.view;
    elements.readerPane.dataset.columns = reading.columns;
    Object.keys(READING_CHOICES).forEach(function (name) {
      root.dataset["reading" + name.charAt(0).toUpperCase() + name.slice(1)] = reading[name];
    });
    updateReadingControls();
    styleChapter();
    updatePageControls();
  }

  function setReading(name, value) {
    if (READING_CHOICES[name] && READING_CHOICES[name].indexOf(value) >= 0 && reading[name] !== value) {
      var change = {};
      change[name] = value;
      applyReading(change);
      post({ type: "setReading", name: name, value: value });
    }
  }

  function stepTextSize(step) {
    var sizes = READING_CHOICES.textSize;
    var index = Math.max(0, Math.min(sizes.length - 1, sizes.indexOf(reading.textSize) + step));
    setReading("textSize", step === 0 ? "100" : sizes[index]);
    announce(t("text.sizeNow", { percent: reading.textSize }));
  }

  function updateReadingControls() {
    var sizes = READING_CHOICES.textSize;
    elements.textSizeValue.textContent = reading.textSize + "%";
    elements.textSmaller.disabled = reading.textSize === sizes[0];
    elements.textLarger.disabled = reading.textSize === sizes[sizes.length - 1];
    elements.lineSpacing.value = reading.lineSpacing;
    elements.settingsPanel.querySelectorAll("[data-reading]").forEach(function (button) {
      button.setAttribute("aria-pressed", reading[button.dataset.reading] === button.dataset.value ? "true" : "false");
    });
  }

  elements.textSmaller.addEventListener("click", function () {
    stepTextSize(-1);
  });
  elements.textLarger.addEventListener("click", function () {
    stepTextSize(1);
  });
  elements.textReset.addEventListener("click", function () {
    stepTextSize(0);
  });
  elements.lineSpacing.addEventListener("change", function () {
    setReading("lineSpacing", elements.lineSpacing.value);
  });
  elements.settingsPanel.addEventListener("click", function (event) {
    var button = event.target.closest ? event.target.closest("[data-reading]") : null;
    if (button) {
      setReading(button.dataset.reading, button.dataset.value);
    }
  });

  // Forgetting every remembered place: the host clears its file.
  elements.clearPlaces.addEventListener("click", function () {
    post({ type: "clearPlaces" });
  });

  // Bookmarks (docs/SPEC.md section 7). The host keeps them and answers each
  // change with the book's list as it now is. A bookmark is a place and how
  // far through the chapter's text it is; its name is the chapter's, from
  // the open book, so nothing of the book's text is kept.

  // The list beside the book: its contents, its bookmarks, or the results
  // of Find while there is a query.
  var pane = "contents";

  function showPane(name) {
    pane = name || pane;
    var found = finding.query !== "";
    elements.findResults.hidden = !found;
    elements.contentsList.hidden = found || pane !== "contents";
    elements.bookmarks.hidden = found || pane !== "bookmarks";
    elements.showContents.setAttribute("aria-pressed", !found && pane === "contents" ? "true" : "false");
    elements.showBookmarks.setAttribute("aria-pressed", !found && pane === "bookmarks" ? "true" : "false");
  }

  function choosePane(name) {
    elements.findInput.value = "";
    clearFind();
    showPane(name);
  }

  // How much of the chapter's text comes before a place, in thousandths. It
  // is the same for every text size, page width and view.
  function placeShare(doc, place) {
    var found = findPlace(doc, parsePlace(place));
    if (!found || !found.node) {
      return 0;
    }
    var walker = textWalker(doc, doc.body, false);
    var total = 0;
    var before = 0;
    for (var node = walker.nextNode(); node; node = walker.nextNode()) {
      if (node === found.node) {
        before = total + found.offset;
      }
      total += node.data.length;
    }
    return total ? Math.round(1000 * before / total) : 0;
  }

  function addBookmark() {
    var doc = book && frameDocument();
    var place = doc && doc.body ? shownPlace() : "";
    if (place) {
      post({ type: "addBookmark", key: String(book.report.key || ""), place: place, permille: placeShare(doc, place) });
    }
  }

  // The book's bookmarks in the order of the book.
  function bookmarksOf(items, spine) {
    return (Array.isArray(items) ? items : []).map(function (item) {
      var parsed = parsePlace(item.place);
      return parsed && parsed.spine < spine.length
        ? { place: item.place, spine: parsed.spine, path: parsed.path.concat(parsed.offset), permille: Number(item.permille) || 0 }
        : null;
    }).filter(Boolean).sort(function (one, other) {
      var order = one.spine - other.spine || one.permille - other.permille;
      for (var index = 0; !order && index < Math.min(one.path.length, other.path.length); index += 1) {
        order = one.path[index] - other.path[index];
      }
      return order;
    });
  }

  function renderBookmarks() {
    var fragment = document.createDocumentFragment();
    book.bookmarks.forEach(function (bookmark, index) {
      var name = chapterName(bookmark.spine);
      var position = t("bookmarks.position", { percent: Math.floor(bookmark.permille / 10) });
      var item = document.createElement("li");
      var go = document.createElement("button");
      go.type = "button";
      go.className = "bookmark-go";
      go.dir = "auto";
      go.dataset.index = String(index);
      // The position is the reader's own words, laid out in their own
      // direction, on the side the book's title is on.
      var title = document.createElement("span");
      title.className = "bookmark-name";
      title.lang = String(book.report.language || "");
      title.textContent = name;
      var where = document.createElement("span");
      where.className = "bookmark-position";
      where.appendChild(document.createElement("bdi")).textContent = position;
      go.append(title, where);
      var remove = document.createElement("button");
      remove.type = "button";
      remove.className = "bookmark-remove";
      remove.dataset.index = String(index);
      remove.setAttribute("aria-label", t("bookmarks.remove", { name: name, position: position }));
      remove.title = remove.getAttribute("aria-label");
      remove.textContent = "\u00d7";
      item.append(go, remove);
      fragment.appendChild(item);
    });
    elements.bookmarksList.replaceChildren(fragment);
    elements.bookmarksList.hidden = !book.bookmarks.length;
    elements.bookmarksEmpty.hidden = book.bookmarks.length > 0;
    rovingStops(elements.bookmarksList, ".bookmark-go", "[aria-current]");
    followBookmarkStop();
  }

  // Tab goes from the bookmark it is on to that bookmark's Remove button.
  function followBookmarkStop() {
    elements.bookmarksList.querySelectorAll("li").forEach(function (item) {
      item.lastChild.tabIndex = item.firstChild.tabIndex;
    });
  }

  function goToBookmark(index) {
    var bookmark = book && book.bookmarks[index];
    if (!bookmark) {
      return;
    }
    rememberPlace();
    book.pendingPlace = bookmark.place;
    showChapter(bookmark.spine, "", null, "bookmark");
    focusBook();
  }

  var removedIndex = -1;

  function removeBookmark(index) {
    var bookmark = book && book.bookmarks[index];
    if (bookmark) {
      removedIndex = index;
      post({ type: "removeBookmark", key: book.report.key, place: bookmark.place });
    }
  }

  // The host's answer to a change.
  function onBookmarks(message) {
    books.forEach(function (entry) {
      if (entry.report.key === message.key) {
        entry.bookmarks = bookmarksOf(message.items, entry.report.spine);
      }
    });
    if (book && book.report.key === message.key) {
      var focused = elements.bookmarksList.contains(document.activeElement);
      renderBookmarks();
      if (focused) {
        // The focus stays in the list: on the bookmark after the removed one.
        var buttons = elements.bookmarksList.querySelectorAll(".bookmark-go");
        (buttons[Math.min(Math.max(removedIndex, 0), buttons.length - 1)] || elements.addBookmark).focus();
      }
    }
    removedIndex = -1;
    if (["added", "removed", "exists", "full", "notSaved"].indexOf(message.result) >= 0) {
      showStatus(t("bookmarks." + message.result), /^(full|notSaved)$/.test(message.result) ? "warning" : "info");
    }
  }

  elements.showContents.addEventListener("click", function () {
    choosePane("contents");
  });
  elements.showBookmarks.addEventListener("click", function () {
    choosePane("bookmarks");
  });
  elements.addBookmark.addEventListener("click", function () {
    showPane("bookmarks");
    addBookmark();
  });
  elements.bookmarksList.addEventListener("click", function (event) {
    var button = event.target.closest ? event.target.closest("button") : null;
    if (button) {
      (button.className === "bookmark-remove" ? removeBookmark : goToBookmark)(Number(button.dataset.index));
    }
  });
  elements.bookmarksList.addEventListener("keydown", function (event) {
    var button = event.target.closest ? event.target.closest("button") : null;
    if (button && event.key === "Delete") {
      event.preventDefault();
      removeBookmark(Number(button.dataset.index));
      return;
    }
    onRovingKey(elements.bookmarksList, ".bookmark-go", event);
    followBookmarkStop();
  });

  // Removing the bookmarks of every book takes a second press of the button,
  // within a few seconds.
  var clearTimer = 0;

  function armClearBookmarks(armed) {
    window.clearTimeout(clearTimer);
    clearTimer = armed ? window.setTimeout(armClearBookmarks, 8000) : 0;
    elements.clearBookmarks.dataset.i18n = armed ? "bookmarks.clearConfirm" : "bookmarks.clear";
    elements.clearBookmarks.textContent = t(elements.clearBookmarks.dataset.i18n);
  }

  elements.clearBookmarks.addEventListener("click", function () {
    var confirmed = clearTimer !== 0;
    armClearBookmarks(!confirmed);
    if (confirmed) {
      post({ type: "clearBookmarks" });
    } else {
      announce(t("bookmarks.clearConfirm"));
    }
  });
  elements.clearBookmarks.addEventListener("blur", function () {
    armClearBookmarks(false);
  });

  function onBookmarksCleared(message) {
    if (!message.ok) {
      showStatus(t("bookmarks.notSaved"), "warning");
      return;
    }
    books.forEach(function (entry) {
      entry.bookmarks = [];
    });
    if (book) {
      renderBookmarks();
    }
    showStatus(t("bookmarks.cleared"), "info");
  }

  // Find across the book (docs/SPEC.md section 10). The host's core finds
  // every match; the reader lists them under their chapters and finds the
  // chosen one again in the chapter it shows (assets/find.js).

  var finding = { id: 0, query: "", results: [], current: -1, started: 0, waiters: [] };

  function runFind(query) {
    if (!book) {
      return;
    }
    if (!Find.foldQuery(query)) {
      clearFind();
      return;
    }
    if (query === finding.query && finding.results.length) {
      stepResult(1);
      return;
    }
    finding.id += 1;
    finding.query = query;
    finding.results = [];
    finding.current = -1;
    finding.started = window.performance.now();
    elements.findList.replaceChildren();
    elements.findSummary.textContent = t("find.searching");
    showPane();
    post({ type: "find", tab: book.tab, query: query, id: finding.id });
  }

  function clearFind() {
    var doc = frameDocument();
    if (doc && doc.defaultView.CSS && doc.defaultView.CSS.highlights) {
      doc.defaultView.CSS.highlights.delete("leanbook-find");
    }
    finding.id += 1;
    finding.query = "";
    finding.results = [];
    finding.message = null;
    finding.current = -1;
    elements.findList.replaceChildren();
    elements.findSummary.textContent = "";
    showPane();
    delete root.dataset.findResults;
    delete root.dataset.findChapters;
    resolveFindWaiters();
  }

  function waitForFind() {
    return new Promise(function (resolve) {
      finding.waiters.push(resolve);
      window.setTimeout(resolve, 15000);
    });
  }

  function resolveFindWaiters() {
    var waiting = finding.waiters;
    finding.waiters = [];
    waiting.forEach(function (resolve) {
      resolve();
    });
  }

  function showFindResults(message, again) {
    if (!book || message.id !== finding.id) {
      return;
    }
    finding.message = message;
    if (!again) {
      root.dataset.findMs = String(Math.round(window.performance.now() - finding.started));
    }
    finding.results = Array.isArray(message.results) ? message.results : [];
    var count = finding.results.length;
    var chapters = Number(message.chapters) || 0;
    root.dataset.findResults = String(count);
    root.dataset.findChapters = String(chapters);
    var summary = count === 0 ? t("find.none") : t("find.summary", {
      results: count === 1 ? t("find.oneResult") : t("find.results", { count: count }),
      chapters: chapters === 1 ? t("find.oneChapter") : t("find.chapters", { count: chapters })
    });
    if (message.truncated) {
      summary += " " + t("find.truncated", { count: count });
    }
    elements.findSummary.textContent = summary;
    // Each match under its chapter's name. The text is the book's, so it is
    // only ever set as text.
    var fragment = document.createDocumentFragment();
    var group = null;
    var spine = -1;
    finding.results.forEach(function (hit, index) {
      if (hit.spine !== spine || !group) {
        spine = hit.spine;
        var chapter = document.createElement("li");
        chapter.className = "find-chapter";
        var name = document.createElement("span");
        name.className = "find-chapter-name";
        name.id = "findChapter" + index;
        name.textContent = chapterName(hit.spine);
        group = document.createElement("ol");
        group.setAttribute("aria-labelledby", name.id);
        chapter.append(name, group);
        fragment.appendChild(chapter);
      }
      var item = document.createElement("li");
      var button = document.createElement("button");
      button.type = "button";
      button.className = "find-hit";
      button.dataset.index = String(index);
      var mark = document.createElement("mark");
      mark.textContent = String(hit.match || "");
      button.append(document.createTextNode(String(hit.before || "")), mark,
        document.createTextNode(String(hit.after || "")));
      item.appendChild(button);
      group.appendChild(item);
    });
    elements.findList.replaceChildren(fragment);
    rovingStops(elements.findList, ".find-hit", '[aria-current="true"]');
    if (!again) {
      announce(summary);
    }
    resolveFindWaiters();
  }

  // Shows result number `index`, in its chapter, selected.
  function chooseResult(index) {
    var hit = finding.results[index];
    if (!book || !hit || !(hit.spine >= 0 && hit.spine < book.report.spine.length)) {
      return;
    }
    finding.current = index;
    elements.findList.querySelectorAll(".find-hit").forEach(function (button) {
      if (Number(button.dataset.index) === index) {
        button.setAttribute("aria-current", "true");
        if (button.scrollIntoView) {
          button.scrollIntoView({ block: "nearest" });
        }
      } else {
        button.removeAttribute("aria-current");
      }
    });
    rovingStops(elements.findList, ".find-hit", '[aria-current="true"]');
    var target = { query: finding.query, ordinal: Number(hit.ordinal) || 0, spine: hit.spine };
    root.dataset.findSpine = String(hit.spine);
    rememberPlace();
    if (hit.spine === book.spineIndex && frameDocument()) {
      showFindHit(target);
    } else {
      book.pendingFind = target;
      showChapter(hit.spine, "", null, "find");
    }
  }

  function stepResult(step) {
    var count = finding.results.length;
    if (count) {
      chooseResult(finding.current < 0 ? (step > 0 ? 0 : count - 1) : (finding.current + step + count) % count);
    }
  }

  // Finds the match again in the chapter shown, selects it and holds the
  // view on it.
  function showFindHit(target) {
    var doc = frameDocument();
    if (!doc || !doc.body || target.spine !== book.spineIndex) {
      return;
    }
    var nodes = [];
    var walker = textWalker(doc, doc.body, false);
    for (var node = walker.nextNode(); node; node = walker.nextNode()) {
      nodes.push(node);
    }
    var range = Find.locate(nodes, target.query, target.ordinal);
    root.dataset.findShown = range ? "1" : "0";
    if (!range) {
      showStatus(t("find.notShown"), "warning");
      return;
    }
    // Selected, so it can be copied, and highlighted, since a selection in
    // a frame without the focus may not show.
    var selection = doc.getSelection();
    selection.removeAllRanges();
    selection.addRange(range);
    var view = doc.defaultView;
    if (view.CSS && view.CSS.highlights && view.Highlight) {
      view.CSS.highlights.set("leanbook-find", new view.Highlight(range));
    }
    var element = range.startContainer.parentElement;
    var path = element ? elementPath(doc.body, element) : null;
    if (path !== null) {
      // A third of the view is left above the result in the scrolling view.
      var offset = textOffset(doc, element, range.startContainer, range.startOffset);
      setHold("v1;" + book.spineIndex + ";" + path + ";" + offset, 1 / 3);
      applyHold();
    }
    savePlace();
  }

  elements.findForm.addEventListener("submit", function (event) {
    event.preventDefault();
    runFind(elements.findInput.value);
  });
  elements.findInput.addEventListener("keydown", function (event) {
    if (event.key === "Escape" && (elements.findInput.value || finding.query)) {
      event.preventDefault();
      event.stopPropagation();
      elements.findInput.value = "";
      clearFind();
    }
  });
  elements.findInput.addEventListener("input", function () {
    if (!elements.findInput.value) {
      clearFind();
    }
  });
  elements.findList.addEventListener("click", function (event) {
    var button = event.target.closest ? event.target.closest(".find-hit") : null;
    if (button) {
      chooseResult(Number(button.dataset.index));
    }
  });

  function focusFind() {
    if (!book) {
      return;
    }
    setContentsShown(true);
    elements.findInput.focus();
    elements.findInput.select();
  }

  // Contents

  function renderContents() {
    var fragment = document.createDocumentFragment();
    (book.report.contents || []).forEach(function (entry, position) {
      var item = document.createElement("li");
      var title = entry.title || t("contents.untitled", { number: position + 1 });
      var level = Math.min(Math.max(entry.level || 1, 1), 9);
      if (entry.spine >= 0) {
        var link = document.createElement("a");
        link.href = "#";
        link.textContent = title;
        link.dataset.level = String(level);
        link.dataset.spine = String(entry.spine);
        link.dataset.fragment = entry.fragment || "";
        item.appendChild(link);
      } else {
        var text = document.createElement("span");
        text.className = "outline-text";
        text.textContent = title;
        item.appendChild(text);
      }
      fragment.appendChild(item);
    });
    elements.contentsList.replaceChildren(fragment);
  }

  // A list the Tab key enters once, at its current item, and the arrow
  // keys move through: the contents and the results of Find.
  function rovingStops(list, selector, currentSelector) {
    var items = list.querySelectorAll(selector);
    var current = list.querySelector(selector + currentSelector) || items[0] || null;
    items.forEach(function (item) {
      item.tabIndex = item === current ? 0 : -1;
    });
  }

  function onRovingKey(list, selector, event) {
    var items = Array.prototype.slice.call(list.querySelectorAll(selector));
    var position = items.indexOf(event.target.closest ? event.target.closest(selector) : null);
    if (position < 0 || event.ctrlKey || event.altKey || event.metaKey) {
      return;
    }
    var moves = { ArrowDown: position + 1, ArrowUp: position - 1, Home: 0, End: items.length - 1 };
    if (!Object.prototype.hasOwnProperty.call(moves, event.key)) {
      return;
    }
    event.preventDefault();
    var next = items[Math.max(0, Math.min(items.length - 1, moves[event.key]))];
    items.forEach(function (item) {
      item.tabIndex = item === next ? 0 : -1;
    });
    next.focus();
  }

  elements.contentsList.addEventListener("keydown", function (event) {
    onRovingKey(elements.contentsList, "a[data-spine]", event);
  });
  elements.findList.addEventListener("keydown", function (event) {
    onRovingKey(elements.findList, ".find-hit", event);
  });

  elements.contentsList.addEventListener("click", function (event) {
    var link = event.target.closest("a[data-spine]");
    if (!link) {
      return;
    }
    event.preventDefault();
    rememberPlace();
    showChapter(Number(link.dataset.spine), link.dataset.fragment, null, "contents");
    focusBook();
  });

  function setContentsShown(shown) {
    if (shown) {
      elements.contents.removeAttribute("data-collapsed");
    } else {
      elements.contents.setAttribute("data-collapsed", "");
    }
    var key = shown ? "contents.hide" : "contents.show";
    elements.contentsToggle.setAttribute("aria-expanded", shown ? "true" : "false");
    elements.contentsToggle.setAttribute("aria-label", t(key));
    elements.contentsToggle.title = t(key);
    elements.contentsToggle.dataset.i18nAriaLabel = key;
    elements.contentsToggle.dataset.i18nTitle = key;
  }

  elements.contentsToggle.addEventListener("click", function () {
    setContentsShown(elements.contents.hasAttribute("data-collapsed"));
  });

  // Opening a book

  // Tabs. Each book opened is a tab; only the shown one's chapter is loaded,
  // and the host serves only that book's parts.

  function firstLinear(spine) {
    var first = 0;
    while (first < spine.length - 1 && !spine[first].linear) {
      first += 1;
    }
    return first;
  }

  // Leaving the shown book: its place is saved, and its chapter unloaded.
  function leaveBook() {
    if (!book) {
      return;
    }
    savePlace();
    if (book.resizeObserver) {
      book.resizeObserver.disconnect();
      book.resizeObserver = null;
    }
    book.loadedUrl = "";
    setHold(null);
  }

  function showBookChrome() {
    var report = book.report;
    elements.statePane.hidden = true;
    elements.readerPane.hidden = false;
    root.setAttribute("data-has-document", "");
    elements.fileName.textContent = report.title || book.fileName;
    elements.fileMeta.textContent = report.creator || book.fileName;
    // Text from the book is in the book's language, for screen readers.
    var bookLanguage = String(report.language || "");
    [elements.fileName, elements.fileMeta, elements.contentsList, elements.findList].forEach(function (element) {
      element.setAttribute("lang", bookLanguage);
    });
    elements.fileName.title = book.fileName;
    // Right-to-left books turn their pages the other way.
    elements.chapterNav.dir = report.direction === "rtl" ? "rtl" : "ltr";
    renderContents();
    renderBookmarks();
    showPane("contents");
    post({ type: "documentTitle", title: report.title || book.fileName });
  }

  function activateBook(entry) {
    if (book === entry) {
      return;
    }
    leaveBook();
    book = entry;
    elements.findInput.value = "";
    clearFind();
    post({ type: "activate", tab: entry.tab });
    showBookChrome();
    renderTabs();
    var spine = entry.report.spine || [];
    var place = parsePlace(entry.place || entry.pendingPlace);
    if (place && place.spine < spine.length) {
      var cause = entry.place ? "tab" : "place";
      entry.pendingPlace = entry.place || entry.pendingPlace;
      showChapter(place.spine, "", null, cause);
    } else {
      showChapter(firstLinear(spine), "", null, "open");
    }
    focusBook();
  }

  function showBook(message) {
    var report = message.report || {};
    var key = String(report.key || "");
    for (var index = 0; index < books.length; index += 1) {
      if (key && books[index].report.key === key) {
        // The same book again, even from a moved or renamed file: its tab
        // comes forward and the new one is not kept.
        post({ type: "close", tab: message.tab });
        activateBook(books[index]);
        return;
      }
    }
    var entry = {
      tab: message.tab,
      base: String(message.base || ""),
      fileName: String(message.fileName || ""),
      report: report,
      spineIndex: -1,
      loadedUrl: "",
      pendingFragment: "",
      pendingScroll: null,
      pendingPlace: parsePlace(message.place) ? String(message.place) : "",
      place: "",
      bookmarks: bookmarksOf(message.bookmarks, report.spine || []),
      hold: null,
      page: 0,
      pages: 1,
      pageBox: null,
      pageStep: 0,
      pageRtl: false,
      pendingEnd: false,
      pendingFind: null,
      baseFontPx: 0,
      vertical: false,
      history: [],
      resizeObserver: null
    };
    books.push(entry);
    activateBook(entry);
    setContentsShown(true);
    var notices = report.notices || [];
    if (notices.indexOf("fixed-layout") >= 0) {
      showStatus(t("notice.fixedLayout"), "warning");
    } else if (notices.indexOf("contents-truncated") >= 0) {
      showStatus(t("notice.contentsTruncated"), "warning");
    }
  }

  function closeTab(entry) {
    var index = books.indexOf(entry);
    if (index < 0) {
      return;
    }
    if (entry === book) {
      leaveBook();
      book = null;
      elements.chapterFrame.src = "about:blank";
    }
    books.splice(index, 1);
    post({ type: "close", tab: entry.tab });
    if (book) {
      renderTabs();
    } else if (books.length) {
      activateBook(books[Math.min(index, books.length - 1)]);
    } else {
      showNoBook();
    }
  }

  // The last tab closed: the empty page again.
  // The empty page's words, and the toolbar's with no book.
  function showStateText() {
    elements.statePane.dataset.state = "empty";
    elements.stateEyebrow.textContent = "LeanBook";
    elements.stateTitle.textContent = t("empty.title");
    elements.stateMessage.textContent = t("empty.message");
    elements.stateOpenButton.textContent = t("empty.openButton");
    elements.fileName.textContent = "LeanBook";
    elements.fileMeta.textContent = t("app.tagline");
    elements.fileName.removeAttribute("lang");
    elements.fileMeta.removeAttribute("lang");
  }

  function showNoBook() {
    delete elements.readerPane.dataset.spine;
    delete elements.readerPane.dataset.place;
    elements.readerPane.hidden = true;
    root.removeAttribute("data-has-document");
    elements.statePane.hidden = false;
    showStateText();
    post({ type: "documentTitle", title: "" });
    renderTabs();
    resolveChapterWaiters();
  }

  function renderTabs() {
    elements.tabStrip.hidden = books.length < 2;
    var fragment = document.createDocumentFragment();
    books.forEach(function (entry, position) {
      var selected = entry === book;
      var item = document.createElement("div");
      item.className = "tab";
      item.setAttribute("role", "tab");
      item.setAttribute("aria-selected", selected ? "true" : "false");
      item.setAttribute("aria-controls", "readerPane");
      item.setAttribute("aria-keyshortcuts", "Delete Control+W");
      item.tabIndex = selected ? 0 : -1;
      item.dataset.position = String(position);
      item.title = entry.fileName;
      var label = document.createElement("span");
      label.className = "tab-label";
      label.textContent = entry.report.title || entry.fileName;
      var close = document.createElement("span");
      close.className = "tab-close";
      // A tab may not hold a control (ARIA): the close mark is for the
      // pointer, and the keyboard closes a tab with Delete or Ctrl+W.
      close.title = t("tabs.closeTitle");
      close.setAttribute("aria-hidden", "true");
      item.append(label, close);
      fragment.appendChild(item);
    });
    elements.tabStrip.replaceChildren(fragment);
    root.dataset.tabs = String(books.length);
    root.dataset.activeTab = String(books.indexOf(book));
  }

  function tabAt(target) {
    var node = target && target.closest ? target.closest(".tab") : null;
    return node ? books[Number(node.dataset.position)] || null : null;
  }

  function cycleTab(step) {
    if (books.length > 1 && book) {
      activateBook(books[(books.indexOf(book) + step + books.length) % books.length]);
    }
  }

  function tabByPosition(position) {
    if (books.length && position < books.length) {
      activateBook(books[position]);
    }
  }

  elements.tabStrip.addEventListener("click", function (event) {
    var entry = tabAt(event.target);
    if (!entry) {
      return;
    }
    if (event.target.classList.contains("tab-close")) {
      closeTab(entry);
    } else {
      activateBook(entry);
    }
  });
  elements.tabStrip.addEventListener("auxclick", function (event) {
    var entry = tabAt(event.target);
    if (entry && event.button === 1) {
      event.preventDefault();
      closeTab(entry);
    }
  });
  elements.tabStrip.addEventListener("keydown", function (event) {
    var entry = tabAt(event.target);
    if (!entry) {
      return;
    }
    var position = books.indexOf(entry);
    var moves = { ArrowRight: 1, ArrowLeft: -1 };
    if (Object.prototype.hasOwnProperty.call(moves, event.key)) {
      event.preventDefault();
      var step = moves[event.key] * (document.dir === "rtl" ? -1 : 1);
      activateBook(books[(position + step + books.length) % books.length]);
      focusSelectedTab();
    } else if (event.key === "Home" || event.key === "End") {
      event.preventDefault();
      activateBook(books[event.key === "Home" ? 0 : books.length - 1]);
      focusSelectedTab();
    } else if (event.key === "Delete") {
      event.preventDefault();
      closeTab(entry);
      focusSelectedTab();
    }
  });

  function focusSelectedTab() {
    var selected = elements.tabStrip.querySelector('[aria-selected="true"]');
    if (selected && !elements.tabStrip.hidden) {
      selected.focus();
    }
  }

  function errorText(code) {
    var known = ["drm", "not-a-book", "compression-ratio", "book-too-large", "too-large",
      "too-many-entries", "read-failed", "empty-spine"];
    return known.indexOf(code) >= 0 ? t("error." + code) : t("error.damaged");
  }

  // A book that cannot be opened: the error page when no book is open, or a
  // message over the books that are.
  var lastError = null;

  function showBookError(message) {
    lastError = message;
    var fileName = String(message.fileName || "");
    var reason = errorText(String(message.code || ""));
    if (books.length) {
      showStatus(t("error.notOpened", { name: fileName }) + " " + reason, "error");
      reportRendered("book");
      return;
    }
    elements.readerPane.hidden = true;
    root.removeAttribute("data-has-document");
    elements.statePane.hidden = false;
    elements.statePane.dataset.state = "fallback";
    elements.stateEyebrow.textContent = fileName;
    elements.stateTitle.textContent = t("error.title");
    elements.stateMessage.textContent = reason;
    elements.stateOpenButton.textContent = t("error.openAnother");
    elements.fileName.textContent = "LeanBook";
    elements.fileMeta.textContent = t("app.tagline");
    post({ type: "documentTitle", title: "" });
    root.dataset.renderState = "error";
    reportRendered("error");
    resolveChapterWaiters();
  }

  function requestOpen() {
    post({ type: "open" });
  }

  elements.openButton.addEventListener("click", requestOpen);
  elements.stateOpenButton.addEventListener("click", requestOpen);

  // The empty page, before any book is open.
  function showEmpty() {
    elements.statePane.hidden = false;
    root.dataset.renderState = "empty";
    reportRendered("empty");
  }

  // A resized window keeps the reader's place.
  window.addEventListener("resize", function () {
    holdPlace();
    sizeFrame();
  });

  // Focus the reader gives the book itself shows no ring; Tab to it does.
  function focusBook() {
    elements.docScroller.classList.add("quiet-focus");
    elements.docScroller.focus({ preventScroll: true });
  }

  elements.docScroller.addEventListener("blur", function () {
    elements.docScroller.classList.remove("quiet-focus");
  });

  // Keyboard shortcuts. The settings panel lists exactly this table, and the
  // key handler runs exactly this table, so the list never names a key that
  // does nothing (tests/reader/shortcuts.test.mjs).

  // Keys that move through the book act when the book has the focus: the
  // chapter, the reading area, or nothing at all.
  function isBookKey(event) {
    var target = event.target;
    if (!book || event.ctrlKey || event.altKey || event.metaKey) {
      return false;
    }
    if (target && target.ownerDocument && target.ownerDocument !== document) {
      return true;
    }
    return target === elements.docScroller || target === document.body || target === root || !target;
  }

  function bookKey(key, shift) {
    return function (event) {
      return event.key === key && !!event.shiftKey === !!shift && isBookKey(event);
    };
  }

  // F6 moves between the parts of the window: the toolbar, the tabs, the
  // contents and the book.
  function regionTargets() {
    var targets = [elements.themeButton];
    var selectedTab = elements.tabStrip.querySelector('[aria-selected="true"]');
    if (!elements.tabStrip.hidden && selectedTab) {
      targets.push(selectedTab);
    }
    if (book) {
      if (elements.contents.hasAttribute("data-collapsed")) {
        targets.push(elements.contentsToggle);
      } else {
        targets.push(elements.findResults.hidden
          ? (pane === "bookmarks" ? elements.bookmarksList.querySelector('.bookmark-go[tabindex="0"]')
            : elements.contentsList.querySelector('a[tabindex="0"]')) || elements.findInput
          : elements.findList.querySelector('.find-hit[tabindex="0"]') || elements.findInput);
      }
      targets.push(elements.docScroller);
    } else if (!elements.statePane.hidden) {
      targets.push(elements.stateOpenButton);
    }
    return targets.filter(Boolean);
  }

  function regionOf(element) {
    if (!element || element === document.body || element === elements.chapterFrame) {
      return element === elements.chapterFrame ? 3 : -1;
    }
    if (elements.chrome.contains(element)) {
      return elements.tabStrip.contains(element) ? 1 : 0;
    }
    if (elements.contents.contains(element)) {
      return 2;
    }
    return elements.docScroller.contains(element) || elements.statePane.contains(element) ? 3 : -1;
  }

  function moveRegion(step) {
    var targets = regionTargets();
    var active = document.activeElement;
    var region = regionOf(active);
    var position = -1;
    targets.forEach(function (target, index) {
      if (regionOf(target) === region) {
        position = index;
      }
    });
    var next = targets[(position + step + targets.length) % targets.length];
    if (position < 0 && step < 0) {
      next = targets[targets.length - 1];
    }
    if (next === elements.docScroller) {
      focusBook();
      elements.docScroller.classList.remove("quiet-focus");
    } else if (next) {
      next.focus();
    }
  }

  var SHORTCUTS = [
    { keys: "Ctrl+O", label: "shortcut.open", group: "shortcut.group.general",
      matches: function (event) { return event.ctrlKey && !event.shiftKey && !event.altKey && event.code === "KeyO"; },
      run: requestOpen },
    { keys: "Ctrl+Shift+T", label: "shortcut.theme", group: "shortcut.group.general",
      matches: function (event) { return event.ctrlKey && event.shiftKey && !event.altKey && event.code === "KeyT"; },
      run: cycleTheme },
    { keys: "Ctrl+/", label: "shortcut.settings", group: "shortcut.group.general",
      matches: function (event) { return event.ctrlKey && !event.altKey && (event.key === "/" || event.code === "Slash"); },
      run: function () { toggleSettings(false); } },
    { keys: "F6", label: "shortcut.nextRegion", group: "shortcut.group.general",
      matches: function (event) { return event.key === "F6" && !event.shiftKey && !event.ctrlKey && !event.altKey; },
      run: function () { moveRegion(1); } },
    { keys: "Shift+F6", label: "shortcut.previousRegion", group: "shortcut.group.general",
      matches: function (event) { return event.key === "F6" && event.shiftKey && !event.ctrlKey && !event.altKey; },
      run: function () { moveRegion(-1); } },
    { keys: "Esc", label: "shortcut.closePanel", group: "shortcut.group.general",
      matches: function (event) { return event.key === "Escape" && !elements.settingsPanel.hidden; },
      run: function () { closeSettings(true); } },
    { keys: "Alt+Page Down", label: "shortcut.nextChapter", group: "shortcut.group.reading",
      matches: function (event) { return event.altKey && !event.ctrlKey && event.key === "PageDown"; },
      run: nextChapter },
    { keys: "Alt+Page Up", label: "shortcut.previousChapter", group: "shortcut.group.reading",
      matches: function (event) { return event.altKey && !event.ctrlKey && event.key === "PageUp"; },
      run: previousChapter },
    { keys: "Alt+Left", label: "shortcut.back", group: "shortcut.group.reading",
      matches: function (event) { return event.altKey && !event.ctrlKey && !event.shiftKey && event.key === "ArrowLeft"; },
      run: goBack },
    { keys: "Ctrl+D", label: "bookmarks.add", group: "shortcut.group.reading",
      matches: function (event) { return event.ctrlKey && !event.shiftKey && !event.altKey && event.code === "KeyD"; },
      run: addBookmark },
    { keys: "Page Down", label: "shortcut.nextPage", group: "shortcut.group.pages",
      matches: bookKey("PageDown"), run: nextPage },
    { keys: "Space", label: "shortcut.nextPage", group: "shortcut.group.pages",
      matches: bookKey(" "), run: nextPage },
    { keys: "Page Up", label: "shortcut.previousPage", group: "shortcut.group.pages",
      matches: bookKey("PageUp"), run: previousPage },
    { keys: "Shift+Space", label: "shortcut.previousPage", group: "shortcut.group.pages",
      matches: bookKey(" ", true), run: previousPage },
    { keys: "Down", label: "shortcut.lineDown", group: "shortcut.group.pages",
      matches: bookKey("ArrowDown"), run: function () { lineStep(1); } },
    { keys: "Up", label: "shortcut.lineUp", group: "shortcut.group.pages",
      matches: bookKey("ArrowUp"), run: function () { lineStep(-1); } },
    { keys: "Right", label: "shortcut.pageRight", group: "shortcut.group.pages",
      matches: function (event) { return bookKey("ArrowRight")(event) && (isPaged() || book.vertical); },
      run: function () { sidewaysStep(true); } },
    { keys: "Left", label: "shortcut.pageLeft", group: "shortcut.group.pages",
      matches: function (event) { return bookKey("ArrowLeft")(event) && (isPaged() || book.vertical); },
      run: function () { sidewaysStep(false); } },
    { keys: "Home", label: "shortcut.chapterStart", group: "shortcut.group.pages",
      matches: bookKey("Home"), run: function () { chapterEdge(false); } },
    { keys: "End", label: "shortcut.chapterEnd", group: "shortcut.group.pages",
      matches: bookKey("End"), run: function () { chapterEdge(true); } },
    { keys: "Ctrl+F", label: "shortcut.find", group: "shortcut.group.find",
      matches: function (event) { return event.ctrlKey && !event.shiftKey && !event.altKey && event.code === "KeyF"; },
      run: focusFind },
    { keys: "F3", label: "shortcut.nextResult", group: "shortcut.group.find",
      matches: function (event) { return event.key === "F3" && !event.shiftKey && !event.ctrlKey && !event.altKey; },
      run: function () { stepResult(1); } },
    { keys: "Shift+F3", label: "shortcut.previousResult", group: "shortcut.group.find",
      matches: function (event) { return event.key === "F3" && event.shiftKey && !event.ctrlKey && !event.altKey; },
      run: function () { stepResult(-1); } },
    { keys: "Ctrl++", label: "shortcut.largerText", group: "shortcut.group.text",
      matches: function (event) { return event.ctrlKey && !event.altKey && (event.key === "+" || event.key === "=" || event.code === "NumpadAdd"); },
      run: function () { stepTextSize(1); } },
    { keys: "Ctrl+-", label: "shortcut.smallerText", group: "shortcut.group.text",
      matches: function (event) { return event.ctrlKey && !event.altKey && (event.key === "-" || event.code === "NumpadSubtract"); },
      run: function () { stepTextSize(-1); } },
    { keys: "Ctrl+0", label: "shortcut.resetText", group: "shortcut.group.text",
      matches: function (event) { return event.ctrlKey && !event.altKey && !event.shiftKey && (event.code === "Digit0" || event.code === "Numpad0"); },
      run: function () { stepTextSize(0); } },
    { keys: "Ctrl+Tab", label: "shortcut.nextTab", group: "shortcut.group.tabs",
      matches: function (event) { return event.ctrlKey && !event.shiftKey && !event.altKey && event.key === "Tab"; },
      run: function () { cycleTab(1); } },
    { keys: "Ctrl+Shift+Tab", label: "shortcut.previousTab", group: "shortcut.group.tabs",
      matches: function (event) { return event.ctrlKey && event.shiftKey && !event.altKey && event.key === "Tab"; },
      run: function () { cycleTab(-1); } },
    { keys: "Ctrl+W", label: "shortcut.closeTab", group: "shortcut.group.tabs",
      matches: function (event) { return event.ctrlKey && !event.shiftKey && !event.altKey && event.code === "KeyW"; },
      run: function () { if (book) { closeTab(book); } } },
    { keys: "Ctrl+1 to Ctrl+8", label: "shortcut.tabByPosition", group: "shortcut.group.tabs",
      matches: function (event) { return event.ctrlKey && !event.shiftKey && !event.altKey && /^Digit[1-8]$/.test(event.code); },
      run: function (event) { tabByPosition(Number(event.code.slice(5)) - 1); } },
    { keys: "Ctrl+9", label: "shortcut.lastTab", group: "shortcut.group.tabs",
      matches: function (event) { return event.ctrlKey && !event.shiftKey && !event.altKey && event.code === "Digit9"; },
      run: function () { tabByPosition(books.length - 1); } }
  ];

  function runShortcut(event) {
    for (var index = 0; index < SHORTCUTS.length; index += 1) {
      if (SHORTCUTS[index].matches(event)) {
        event.preventDefault();
        SHORTCUTS[index].run(event);
        return true;
      }
    }
    return false;
  }

  function renderShortcutList() {
    var fragment = document.createDocumentFragment();
    var currentGroup = "";
    var list = null;
    SHORTCUTS.forEach(function (entry) {
      if (entry.group !== currentGroup) {
        currentGroup = entry.group;
        var heading = document.createElement("h4");
        heading.textContent = t(entry.group);
        list = document.createElement("dl");
        fragment.appendChild(heading);
        fragment.appendChild(list);
      }
      var row = document.createElement("div");
      row.className = "shortcut-row";
      var keys = document.createElement("dt");
      var kbd = document.createElement("kbd");
      kbd.textContent = entry.keys;
      keys.appendChild(kbd);
      var label = document.createElement("dd");
      label.textContent = t(entry.label);
      row.appendChild(keys);
      row.appendChild(label);
      list.appendChild(row);
    });
    elements.shortcutList.replaceChildren(fragment);
  }

  document.addEventListener("keydown", runShortcut);

  // Settings panel: beside the book, below the toolbar, not modal.

  function updateSettingsPanel() {
    elements.settingsPanel.querySelectorAll('input[name="settings-theme"]').forEach(function (input) {
      input.checked = input.value === currentTheme;
    });
    elements.settingsPanel.querySelectorAll('input[name="settings-language"]').forEach(function (input) {
      input.checked = input.value === languageChoice;
    });
  }

  function placeSettingsPanel() {
    var chrome = document.getElementById("chrome");
    root.style.setProperty("--chrome-bottom", Math.round(chrome.getBoundingClientRect().bottom) + "px");
  }

  function openSettings(fromButton) {
    if (elements.settingsPanel.hidden) {
      settingsReturnFocus = fromButton ? elements.settingsButton : document.activeElement;
      renderShortcutList();
      updateSettingsPanel();
      placeSettingsPanel();
      elements.settingsPanel.hidden = false;
      root.setAttribute("data-settings-open", "");
      elements.settingsButton.setAttribute("aria-expanded", "true");
    }
    var checked = elements.settingsPanel.querySelector('input[name="settings-theme"]:checked');
    (checked || elements.settingsClose).focus({ preventScroll: true });
  }

  function closeSettings(restoreFocus) {
    if (elements.settingsPanel.hidden) {
      return;
    }
    elements.settingsPanel.hidden = true;
    root.removeAttribute("data-settings-open");
    elements.settingsButton.setAttribute("aria-expanded", "false");
    var target = settingsReturnFocus && settingsReturnFocus.isConnected &&
      settingsReturnFocus !== document.body && settingsReturnFocus !== root
      ? settingsReturnFocus
      : elements.settingsButton;
    settingsReturnFocus = null;
    if (restoreFocus) {
      target.focus({ preventScroll: true });
    }
  }

  function toggleSettings(fromButton) {
    if (elements.settingsPanel.hidden) {
      openSettings(fromButton);
    } else {
      closeSettings(true);
    }
  }

  elements.settingsButton.addEventListener("click", function () {
    toggleSettings(true);
  });
  elements.settingsClose.addEventListener("click", function () {
    closeSettings(true);
  });
  elements.settingsPanel.addEventListener("change", function (event) {
    if (event.target.name === "settings-theme") {
      chooseTheme(event.target.value);
    } else if (event.target.name === "settings-language") {
      chooseLanguage(event.target.value);
    }
  });
  elements.themeButton.addEventListener("click", cycleTheme);

  // The interface language, changed in place: every string the page shows
  // is set again, and the open books stay open.
  var hostVersion = "";

  function applyLanguage(code) {
    language = Text.languages.indexOf(code) >= 0 ? code : "en";
    translatePage();
    applyTheme(currentTheme);
    updateReadingControls();
    if (hostVersion) {
      elements.settingsVersion.textContent = t("settings.version", { version: hostVersion });
    }
    setContentsShown(!elements.contents.hasAttribute("data-collapsed"));
    if (book) {
      renderContents();
      renderBookmarks();
      updateChapterControls();
      renderTabs();
      elements.chapterFrame.title = chapterName(book.spineIndex);
      if (finding.message) {
        showFindResults(finding.message, true);
      }
    } else if (!elements.statePane.hidden && elements.statePane.dataset.state === "fallback" && lastError) {
      showBookError(lastError);
    } else if (!elements.statePane.hidden) {
      showStateText();
    }
    if (!elements.settingsPanel.hidden) {
      renderShortcutList();
    }
    updateSettingsPanel();
  }

  function chooseLanguage(choice) {
    languageChoice = choice;
    applyLanguage(Text.resolveLanguage(choice, systemTag));
    post({ type: "setLanguage", language: choice });
  }

  // Messages from the host

  function handleHostMessage(message) {
    if (!message || typeof message !== "object") {
      return;
    }
    switch (message.type) {
      case "host":
        hostVersion = String(message.version || "");
        elements.settingsVersion.hidden = !hostVersion;
        if (["system"].concat(Text.languages).indexOf(message.language) >= 0) {
          languageChoice = message.language;
          systemTag = String(message.systemLanguage || "");
          applyLanguage(Text.resolveLanguage(languageChoice, systemTag));
        } else {
          applyLanguage(language);
        }
        break;
      case "theme":
        applyTheme(message.theme);
        break;
      case "empty":
        showEmpty();
        break;
      case "book":
        showBook(message);
        break;
      case "bookError":
        showBookError(message);
        break;
      case "status":
        showStatus(String(message.message || ""), message.tone);
        break;
      case "reading":
        applyReading(message);
        break;
      case "findResults":
        showFindResults(message);
        break;
      case "placesCleared":
        showStatus(t("places.cleared"), "info");
        break;
      case "bookmarks":
        onBookmarks(message);
        break;
      case "bookmarksCleared":
        onBookmarksCleared(message);
        break;
      case "testActions":
        testActions = String(message.actions || "");
        break;
      default:
        break;
    }
  }

  if (webView2Bridge) {
    webView2Bridge.addEventListener("message", function (event) {
      handleHostMessage(event.data);
    });
  }
  window.addEventListener("leanbook-message", function (event) {
    handleHostMessage(event.detail);
  });

  // Start: the language the host chose is in the URL, so the first paint is
  // already translated.
  var requested = new URLSearchParams(window.location.search).get("lang");
  language = Text.languages.indexOf(requested) >= 0 ? requested : "en";
  translatePage();
  applyTheme("system");
  post({ type: "ready" });
}());
