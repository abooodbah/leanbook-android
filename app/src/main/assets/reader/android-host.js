// Connects the desktop reader page (reader.js, unchanged) to the Android app.
//
// reader.js posts JSON text through window.webkit.messageHandlers.leanbook,
// as on the desktop's Linux host, and hears the host through the
// "leanbook-message" event. Here both directions travel over a MessagePort
// that the app hands to the page once it has loaded. Messages posted before
// that wait in a queue. This file also gives the page what a phone needs:
// one book at a time, the contents in a sheet, back, and the system's dark
// setting (docs/SPEC.md section 5).
(function () {
  "use strict";

  var port = null;
  var queue = [];

  // reader.js uses Element.replaceChildren, which WebView has from version
  // 86. Older WebView builds, as on a phone with Android 8 never updated,
  // get this equivalent.
  if (!Element.prototype.replaceChildren) {
    Element.prototype.replaceChildren = function () {
      while (this.firstChild) {
        this.removeChild(this.firstChild);
      }
      this.append.apply(this, arguments);
    };
  }

  // Back: while the page asks the reader to go back, a chapter it shows
  // with the cause "back" means the reader had somewhere to go.
  var watchingBack = false;
  var wentBack = false;

  function post(text) {
    if (watchingBack && text.indexOf('"cause":"back"') >= 0) {
      try {
        var sent = JSON.parse(text);
        if (sent && sent.type === "chapter" && sent.cause === "back") {
          wentBack = true;
        }
      } catch (_error) {
        // Not JSON: not the reader's.
      }
    }
    if (port) {
      port.postMessage(text);
    } else {
      queue.push(text);
    }
  }

  function send(message) {
    post(JSON.stringify(message));
  }

  window.webkit = Object.freeze({
    messageHandlers: Object.freeze({
      leanbook: Object.freeze({
        postMessage: function (text) {
          post(String(text));
        }
      })
    })
  });

  // The system's light and dark setting as the app sees it. The page's
  // prefers-color-scheme follows the system only when the page is created,
  // and the app keeps the page when the system switches. So the query the
  // reader asks is answered from the app's word, and the page shows the
  // matching Light or Dark colours (data-theme) while the reader's theme
  // stays System.
  var SCHEME_QUERY = "(prefers-color-scheme: dark)";
  var realMatchMedia = window.matchMedia ? window.matchMedia.bind(window) : null;
  var pageDark = realMatchMedia ? realMatchMedia(SCHEME_QUERY) : null;
  var systemDark = null;
  var schemeListeners = [];
  var scheme = {
    media: SCHEME_QUERY,
    onchange: null,
    addEventListener: function (type, listener) {
      if (type === "change" && typeof listener === "function") {
        schemeListeners.push(listener);
      }
    },
    removeEventListener: function (type, listener) {
      schemeListeners = schemeListeners.filter(function (item) {
        return item !== listener;
      });
    },
    addListener: function (listener) {
      scheme.addEventListener("change", listener);
    },
    removeListener: function (listener) {
      scheme.removeEventListener("change", listener);
    }
  };
  Object.defineProperty(scheme, "matches", {
    get: function () {
      return systemDark === null ? Boolean(pageDark && pageDark.matches) : systemDark;
    }
  });
  if (realMatchMedia) {
    window.matchMedia = function (query) {
      return String(query).replace(/\s+/g, " ").trim() === SCHEME_QUERY ? scheme : realMatchMedia(query);
    };
  }

  function followSystem() {
    var swatch = document.getElementById("themeSwatch");
    var root = document.documentElement;
    if (systemDark === null || !swatch || swatch.dataset.swatch !== "system" || !pageDark) {
      return;
    }
    var wanted = pageDark.matches === systemDark ? null : (systemDark ? "dark" : "light");
    if (root.getAttribute("data-theme") !== wanted) {
      if (wanted) {
        root.setAttribute("data-theme", wanted);
      } else {
        root.removeAttribute("data-theme");
      }
    }
  }

  function setSystemDark(dark) {
    var changed = systemDark !== dark;
    systemDark = dark;
    followSystem();
    if (changed) {
      var event = { matches: dark, media: SCHEME_QUERY };
      schemeListeners.slice().forEach(function (listener) {
        listener.call(scheme, event);
      });
      if (typeof scheme.onchange === "function") {
        scheme.onchange.call(scheme, event);
      }
    }
  }

  // One book at a time: once the reader shows a new book, the other books
  // close, as the reader closes a tab (it saves the place first).
  function closeOtherBooks() {
    var strip = document.getElementById("tabStrip");
    for (var guard = 0; strip && guard < 100; guard += 1) {
      var other = strip.querySelector('.tab[aria-selected="false"] .tab-close');
      if (!other) {
        break;
      }
      other.click();
    }
  }

  function receive(event) {
    if (typeof event.data !== "string") {
      return;
    }
    var message = null;
    try {
      message = JSON.parse(event.data);
    } catch (_error) {
      return;
    }
    if (message && typeof message === "object") {
      deliver(message);
    }
  }

  function deliver(message) {
    if (message.type === "systemScheme") {
      setSystemDark(message.dark === true);
    } else if (message.type === "androidBack") {
      send({ type: "backDone", handled: goBack() });
    } else {
      window.dispatchEvent(new CustomEvent("leanbook-message", { detail: message }));
      if (message.type === "book") {
        closeOtherBooks();
      }
    }
  }

  // The start of a book without a wait for the port, which comes only once
  // the page has loaded. The page asks for android-start.js last, and the
  // app answers it with the messages it otherwise sends after "ready", or
  // with null when the book is not open yet. The reader has just posted
  // "ready", which waits in the queue; "started" takes its place, so that
  // the app does not send the same again. Then the page asks for its port.
  window.leanBookStart = function (messages) {
    delete window.leanBookStart;
    var ready = queue.findIndex(function (text) {
      return JSON.parse(text).type === "ready";
    });
    if (port || ready < 0 || !Array.isArray(messages)) {
      return;
    }
    queue[ready] = JSON.stringify({ type: "started" });
    messages.forEach(deliver);
    var connect = document.createElement("script");
    connect.src = "/android-connect.js";
    document.head.appendChild(connect);
  };

  // The app posts exactly one port, when the page asks for it or right after
  // the page loads, and a later message cannot replace it. Chapters run no
  // scripts (the core's policy and the frame's sandbox), so nothing else
  // can post here.
  window.addEventListener("message", function (event) {
    if (port || event.data !== "leanbook-port" || !event.ports ||
        event.ports.length !== 1) {
      return;
    }
    port = event.ports[0];
    port.onmessage = receive;
    queue.splice(0).forEach(function (text) {
      port.postMessage(text);
    });
  });

  // Back closes an open sheet first; then the reader goes back after a link,
  // a footnote, a contents entry or a Find result, as a mouse's back button
  // makes it do on the desktop. With nothing to go back to, the app leaves.
  function goBack() {
    var panel = document.getElementById("settingsPanel");
    var close = document.getElementById("settingsClose");
    if (panel && close && !panel.hidden) {
      close.click();
      return true;
    }
    if (sheets.open) {
      closeSheet(true);
      return true;
    }
    watchingBack = true;
    wentBack = false;
    try {
      document.dispatchEvent(new MouseEvent("mouseup", { button: 3, bubbles: true, cancelable: true }));
    } finally {
      watchingBack = false;
    }
    return wentBack;
  }

  // Sheets

  var SVG = "http://www.w3.org/2000/svg";

  function icon(paths) {
    var svg = document.createElementNS(SVG, "svg");
    svg.setAttribute("viewBox", "0 0 16 16");
    svg.setAttribute("aria-hidden", "true");
    paths.forEach(function (d) {
      var path = document.createElementNS(SVG, "path");
      path.setAttribute("d", d);
      svg.appendChild(path);
    });
    return svg;
  }

  var sheets = { open: null, returnFocus: null };

  function closeSheet(restoreFocus) {
    var sheet = sheets.open;
    if (!sheet) {
      return;
    }
    sheets.open = null;
    sheet.element.hidden = true;
    sheet.scrim.hidden = true;
    sheet.button.setAttribute("aria-expanded", "false");
    delete document.documentElement.dataset.sheet;
    var target = sheets.returnFocus;
    sheets.returnFocus = null;
    if (restoreFocus && target && target.isConnected) {
      target.focus({ preventScroll: true });
    }
  }

  function openSheet(sheet) {
    if (sheets.open === sheet) {
      return;
    }
    closeSheet(false);
    sheets.open = sheet;
    sheets.returnFocus = sheet.button;
    sheet.element.hidden = false;
    sheet.scrim.hidden = false;
    sheet.button.setAttribute("aria-expanded", "true");
    document.documentElement.dataset.sheet = sheet.name;
    sheet.opened();
  }

  function makeSheet(name, button, opened) {
    var scrim = document.createElement("div");
    scrim.className = "android-scrim";
    scrim.hidden = true;
    var element = document.createElement("section");
    element.className = "android-sheet";
    element.id = name + "Sheet";
    element.hidden = true;
    element.setAttribute("role", "dialog");
    element.setAttribute("aria-modal", "true");
    var head = document.createElement("div");
    head.className = "android-sheet-head";
    var heading = document.createElement("h2");
    heading.id = name + "SheetTitle";
    element.setAttribute("aria-labelledby", heading.id);
    var close = document.createElement("button");
    close.type = "button";
    close.className = "android-sheet-close";
    close.appendChild(icon(["M4 4l8 8M12 4l-8 8"]));
    head.appendChild(heading);
    head.appendChild(close);
    element.appendChild(head);
    document.body.appendChild(scrim);
    document.body.appendChild(element);
    var sheet = {
      name: name,
      element: element,
      scrim: scrim,
      heading: heading,
      close: close,
      button: button,
      opened: opened
    };
    scrim.addEventListener("click", function () {
      closeSheet(true);
    });
    close.addEventListener("click", function () {
      closeSheet(true);
    });
    button.setAttribute("aria-haspopup", "dialog");
    button.setAttribute("aria-expanded", "false");
    button.setAttribute("aria-controls", element.id);
    button.addEventListener("click", function () {
      if (sheets.open === sheet) {
        closeSheet(true);
      } else {
        openSheet(sheet);
      }
    });
    return sheet;
  }

  // The desktop's words for this file's sheet and button, in the page's
  // language, set again each time the reader changes the language (it
  // writes lang on the root).
  function desktopText(key) {
    var text = window.LeanBookText;
    return text ? text.text(document.documentElement.lang || "en", key) : key;
  }

  var contentsSheet = null;

  function relabel() {
    if (!contentsSheet) {
      return;
    }
    var title = desktopText("contents.title");
    contentsSheet.heading.textContent = title;
    contentsSheet.button.setAttribute("aria-label", title);
    contentsSheet.button.title = title;
    contentsSheet.close.setAttribute("aria-label", desktopText("contents.hide"));
  }

  // Scrolls the contents list so the current entry sits a third of the way
  // down, as the reader does in its pane.
  function showCurrentEntry(list) {
    var link = list.querySelector('a[aria-current="location"]');
    if (!link) {
      return null;
    }
    var top = link.offsetTop - list.offsetTop;
    if (top < list.scrollTop || top + link.offsetHeight > list.scrollTop + list.clientHeight) {
      list.scrollTop = Math.max(0, top - list.clientHeight / 3);
    }
    return link;
  }

  // Below 760 px the desktop page hides its contents pane, with Find. On a
  // phone the Contents button opens the same pane in a sheet from the
  // bottom edge, so the reader's mark on the current chapter, its Find and
  // its list and the bookmarks work there as in the pane. A tapped entry,
  // Find result or bookmark closes the sheet; the reader has already moved (its handlers run first).
  function setUpContentsSheet(toolbar, phone) {
    var contents = document.getElementById("contents");
    var list = document.getElementById("contentsList");
    var findList = document.getElementById("findList");
    var bookmarks = document.getElementById("bookmarksList");
    var showBookmarks = document.getElementById("showBookmarks");
    if (!contents || !list) {
      return null;
    }
    var home = contents.parentNode;
    var next = contents.nextSibling;
    var button = document.createElement("button");
    button.id = "contentsButton";
    button.type = "button";
    button.className = "android-fab";
    button.appendChild(icon(["M2 4h12M2 8h12M2 12h8"]));
    document.body.appendChild(button);
    var sheet = makeSheet("contents", button, function () {
      // The pane may have been collapsed on a wide screen; the sheet shows it.
      var toggle = document.getElementById("contentsToggle");
      if (contents.hasAttribute("data-collapsed") && toggle) {
        toggle.click();
      }
      var link = showBookmarks && showBookmarks.getAttribute("aria-pressed") === "true"
        ? showBookmarks
        : showCurrentEntry(list);
      (link || sheet.close).focus({ preventScroll: true });
    });
    contentsSheet = sheet;
    function closeAfterChoice(event) {
      var target = event.target && event.target.closest ? event.target.closest("a, button") : null;
      if (sheets.open === sheet && target && target.id !== "contentsToggle") {
        closeSheet(false);
      }
    }
    list.addEventListener("click", closeAfterChoice);
    if (findList) {
      findList.addEventListener("click", closeAfterChoice);
    }
    // A bookmark goes there and closes the sheet; its Remove button does not.
    if (bookmarks) {
      bookmarks.addEventListener("click", function (event) {
        if (event.target.closest(".bookmark-go")) {
          closeAfterChoice(event);
        }
      });
    }
    function place() {
      if (phone.matches) {
        sheet.element.appendChild(contents);
      } else {
        if (sheets.open === sheet) {
          closeSheet(false);
        }
        home.insertBefore(contents, next && next.parentNode === home ? next : null);
      }
    }
    place();
    relabel();
    keepButtonClear(button, list);
    return place;
  }

  // The floating button sits 16 px above the bottom of the page. While the
  // chapter buttons' row is on the screen (always in the paged view and in
  // vertical text, whose scrolling view scrolls sideways; in the scrolling
  // view when the end of a section is in view) the button is a child of the
  // row and sits 16 px above it, by android.css, so that it never covers a
  // row button. Otherwise it is a child of the page, fixed 16 px from the
  // bottom, and the scrolling view ends clear of it. It shows only when the
  // contents have entries, and (by android.css) not while a sheet or the
  // settings are open.
  function keepButtonClear(button, list) {
    var pane = document.getElementById("readerPane");
    var nav = document.getElementById("chapterNav");
    var rowInView = false;
    function place() {
      var onRow = pane && nav && !pane.hidden &&
        (pane.dataset.view === "paged" || pane.hasAttribute("data-vertical") || rowInView);
      var parent = onRow ? nav : document.body;
      if (button.parentNode !== parent) {
        parent.appendChild(button);
      }
    }
    function entries() {
      button.hidden = !list.querySelector("a");
    }
    place();
    entries();
    if (window.IntersectionObserver && nav) {
      new IntersectionObserver(function (changes) {
        rowInView = changes[changes.length - 1].isIntersecting;
        place();
      }).observe(nav);
    }
    if (window.MutationObserver) {
      new MutationObserver(entries).observe(list, { childList: true });
      if (pane) {
        new MutationObserver(place).observe(pane, { attributes: true, attributeFilter: ["data-view", "data-vertical", "hidden"] });
      }
    }
  }

  // Escape closes an open sheet, and Tab goes round the sheet's controls
  // only: the page behind it is dimmed and out of reach, as for a finger.
  var FOCUSABLE = "a[href], button:not([disabled]), input:not([disabled]), [tabindex]:not([tabindex='-1'])";

  document.addEventListener("keydown", function (event) {
    var sheet = sheets.open;
    if (!sheet) {
      return;
    }
    if (event.key === "Escape") {
      event.preventDefault();
      event.stopPropagation();
      closeSheet(true);
    } else if (event.key === "Tab" && !event.altKey && !event.ctrlKey && !event.metaKey) {
      var targets = Array.prototype.filter.call(sheet.element.querySelectorAll(FOCUSABLE), function (node) {
        return node.getClientRects().length > 0;
      });
      if (!targets.length) {
        return;
      }
      var index = targets.indexOf(document.activeElement);
      var target = event.shiftKey
        ? targets[index <= 0 ? targets.length - 1 : index - 1]
        : targets[index < 0 || index === targets.length - 1 ? 0 : index + 1];
      event.preventDefault();
      event.stopPropagation();
      target.focus();
    }
  }, true);

  // The paged view on a phone (docs/SPEC.md section 5): a swipe to the side
  // or a tap in the outer fifth of the screen turns the page. The turn is
  // the desktop's Left or Right arrow key, so pages run the way the book
  // reads: a right-to-left book and vertical text turn the other way.
  var SWIPE_PX = 48;
  var TAP_EDGE = 0.2;
  var NOT_A_TAP = "a, button, input, select, textarea, label, summary, audio, video, [role='button']";

  function pagedView() {
    var pane = document.getElementById("readerPane");
    var settings = document.getElementById("settingsPanel");
    return !!pane && !pane.hidden && pane.dataset.view === "paged" && !sheets.open && (!settings || settings.hidden);
  }

  function turnPage(toRight) {
    document.body.dispatchEvent(new KeyboardEvent("keydown", {
      key: toRight ? "ArrowRight" : "ArrowLeft",
      bubbles: true,
      cancelable: true
    }));
  }

  // Touches in one document: the chapter's, or the page's around it.
  // `offset` gives the document's left edge on the screen. Taps count in
  // the chapter only: the desktop already turns the page for a click in
  // the page's margin.
  function watchTouches(doc, offset, taps) {
    var start = null;
    doc.addEventListener("touchstart", function (event) {
      var touch = event.touches.length === 1 ? event.touches[0] : null;
      // Times from the events themselves, not from when the handler runs:
      // on a slow phone a busy frame can hold the handlers back.
      start = touch ? { x: touch.screenX, y: touch.screenY, time: event.timeStamp } : null;
    }, { passive: true, capture: true });
    // A sideways move is the page turning, not the chapter scrolling.
    doc.addEventListener("touchmove", function (event) {
      if (!start || event.touches.length !== 1 || !pagedView()) {
        return;
      }
      var touch = event.touches[0];
      if (Math.abs(touch.screenX - start.x) > Math.abs(touch.screenY - start.y) && event.cancelable) {
        event.preventDefault();
      }
    }, { passive: false, capture: true });
    doc.addEventListener("touchend", function (event) {
      var from = start;
      start = null;
      var touch = event.changedTouches.length ? event.changedTouches[0] : null;
      if (!from || !touch || !pagedView()) {
        return;
      }
      var dx = touch.screenX - from.x;
      var dy = touch.screenY - from.y;
      if (Math.abs(dx) >= SWIPE_PX && Math.abs(dx) > 1.5 * Math.abs(dy) && event.timeStamp - from.time < 1000) {
        // A swipe to the left brings in the page on the right.
        turnPage(dx < 0);
      }
    }, { passive: true, capture: true });
    if (!taps) {
      return;
    }
    doc.addEventListener("click", function (event) {
      if (!pagedView() || event.defaultPrevented || event.button !== 0) {
        return;
      }
      var target = event.target;
      if (target && target.closest && target.closest(NOT_A_TAP)) {
        return;
      }
      var selection = doc.getSelection ? doc.getSelection() : null;
      if (selection && !selection.isCollapsed) {
        return;
      }
      var x = offset() + event.clientX;
      var width = window.innerWidth;
      if (x >= width * (1 - TAP_EDGE)) {
        turnPage(true);
      } else if (x <= width * TAP_EDGE) {
        turnPage(false);
      }
    });
  }

  function setUpPageTurns() {
    var frame = document.getElementById("chapterFrame");
    var scroller = document.getElementById("docScroller");
    if (!frame || !scroller) {
      return;
    }
    var watched = null;
    frame.addEventListener("load", function () {
      var doc = frame.contentDocument;
      if (doc && doc !== watched && doc.URL.indexOf("/book/") > 0) {
        watched = doc;
        watchTouches(doc, function () {
          return frame.getBoundingClientRect().left;
        }, true);
      }
    });
    // Around the chapter: swipes in the margins of the page.
    watchTouches(scroller, function () {
      return 0;
    }, false);
  }

  document.addEventListener("DOMContentLoaded", function () {
    setUpPageTurns();
    var root = document.documentElement;
    var swatch = document.getElementById("themeSwatch");
    if (window.MutationObserver) {
      // After the reader applies a theme (it removes data-theme for System).
      if (swatch) {
        new MutationObserver(followSystem).observe(root, { attributes: true, attributeFilter: ["data-theme"] });
        new MutationObserver(followSystem).observe(swatch, { attributes: true, attributeFilter: ["data-swatch"] });
      }
      new MutationObserver(relabel).observe(root, { attributes: true, attributeFilter: ["lang"] });
    }
    if (pageDark && pageDark.addEventListener) {
      pageDark.addEventListener("change", followSystem);
    }
    var toolbar = document.querySelector(".toolbar");
    if (!toolbar || !realMatchMedia) {
      return;
    }
    var phone = realMatchMedia("(max-width: 760px)");
    var place = setUpContentsSheet(toolbar, phone);
    if (place) {
      if (phone.addEventListener) {
        phone.addEventListener("change", place);
      } else if (phone.addListener) {
        phone.addListener(place);
      }
    }
  });
}());
