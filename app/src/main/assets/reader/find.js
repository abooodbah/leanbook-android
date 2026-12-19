// Find across the book, the reader's half (docs/SPEC.md section 10). The
// core finds every match in every chapter (src/core/Find.h). The reader then
// finds the chosen match again in the chapter it shows, by its number, so
// both must fold and join text by the same rules:
//
// - A chapter's text is its body's text nodes in order, leaving out text
//   directly inside style, script and title elements.
// - Each character is folded by fold(). White space becomes one space, and
//   a run of white space counts as one space. Characters folded to 0 are
//   left out.
// - Matches do not overlap.
//
// tests/fixtures/find-cases.txt holds folding cases both sides must pass.
// Pure functions, usable in the page (window.LeanBookFind) and in Node.
(function (root, factory) {
  var api = factory();
  if (typeof module === "object" && module.exports) {
    module.exports = api;
  } else {
    root.LeanBookFind = api;
  }
}(this, function () {
  "use strict";

  var SPACES = [0x09, 0x0A, 0x0C, 0x0D, 0x20, 0xA0, 0x1680, 0x2028, 0x2029, 0x202F, 0x205F, 0x3000];
  var LEFT_OUT = [0xAD, 0x200B, 0x2060, 0xFEFF];
  var SINGLE_QUOTES = [0x2018, 0x2019, 0x201B, 0x2032, 0x02BC];
  var DOUBLE_QUOTES = [0x201C, 0x201D, 0x201F, 0x2033];

  // One code point as Find compares it: the same table as FoldForFind in
  // src/core/Find.cpp.
  function fold(c) {
    if (SPACES.indexOf(c) >= 0 || (c >= 0x2000 && c <= 0x200A)) {
      return 0x20;
    }
    if (LEFT_OUT.indexOf(c) >= 0) {
      return 0;
    }
    if (SINGLE_QUOTES.indexOf(c) >= 0) {
      return 0x27;
    }
    if (DOUBLE_QUOTES.indexOf(c) >= 0) {
      return 0x22;
    }
    switch (c) {
      case 0x178: return 0xFF;
      case 0x386: return 0x3AC;
      case 0x38C: return 0x3CC;
      case 0x3C2: return 0x3C3;
      default: break;
    }
    if ((c >= 0x41 && c <= 0x5A) || (c >= 0xC0 && c <= 0xDE && c !== 0xD7)) {
      return c + 32;
    }
    if ((c >= 0x100 && c <= 0x12F) || (c >= 0x132 && c <= 0x137) || (c >= 0x14A && c <= 0x177)) {
      return c % 2 === 0 ? c + 1 : c;
    }
    if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) {
      return c % 2 === 1 ? c + 1 : c;
    }
    if (c >= 0x388 && c <= 0x38A) {
      return c + 37;
    }
    if (c === 0x38E || c === 0x38F) {
      return c + 63;
    }
    if (c >= 0x391 && c <= 0x3A9 && c !== 0x3A2) {
      return c + 32;
    }
    if (c >= 0x400 && c <= 0x40F) {
      return c + 80;
    }
    if (c >= 0x410 && c <= 0x42F) {
      return c + 32;
    }
    return c;
  }

  // Folded text, and for each of its UTF-16 units the text node and the
  // span in that node it came from.
  function Folded() {
    this.text = "";
    this.from = [];
    this.lastSpace = false;
  }

  Folded.prototype.add = function (text, node) {
    var parts = [];
    for (var index = 0; index < text.length;) {
      var code = text.codePointAt(index);
      var size = code > 0xFFFF ? 2 : 1;
      var folded = fold(code);
      if (folded !== 0 && !(folded === 0x20 && this.lastSpace)) {
        var character = String.fromCodePoint(folded);
        parts.push(character);
        for (var unit = 0; unit < character.length; unit += 1) {
          this.from.push({ node: node, start: index, end: index + size });
        }
        this.lastSpace = folded === 0x20;
      }
      index += size;
    }
    this.text += parts.join("");
  };

  // A query as Find compares it, with no space at either end.
  function foldQuery(query) {
    var folded = new Folded();
    folded.add(String(query || ""), null);
    return folded.text.replace(/^ /, "").replace(/ $/, "");
  }

  // The range of match number `ordinal` (from 0) of `query` in the text
  // nodes, or null.
  function locate(nodes, query, ordinal) {
    var wanted = foldQuery(query);
    if (!wanted || !(ordinal >= 0)) {
      return null;
    }
    var folded = new Folded();
    nodes.forEach(function (node) {
      folded.add(node.data, node);
    });
    var position = folded.text.indexOf(wanted);
    for (var count = 0; position >= 0 && count < ordinal; count += 1) {
      position = folded.text.indexOf(wanted, position + wanted.length);
    }
    if (position < 0) {
      return null;
    }
    var start = folded.from[position];
    var end = folded.from[position + wanted.length - 1];
    var range = start.node.ownerDocument.createRange();
    range.setStart(start.node, start.start);
    range.setEnd(end.node, end.end);
    return range;
  }

  // How many matches the text nodes hold, for tests.
  function count(nodes, query) {
    var wanted = foldQuery(query);
    if (!wanted) {
      return 0;
    }
    var folded = new Folded();
    nodes.forEach(function (node) {
      folded.add(node.data, node);
    });
    var total = 0;
    for (var position = folded.text.indexOf(wanted); position >= 0;
      position = folded.text.indexOf(wanted, position + wanted.length)) {
      total += 1;
    }
    return total;
  }

  return {
    fold: fold,
    foldQuery: foldQuery,
    locate: locate,
    count: count
  };
}));
