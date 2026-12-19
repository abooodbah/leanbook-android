#!/usr/bin/env python3
"""Writes LeanBook's test and measurement books into a folder.

Every title, author and sentence is invented here. No real book is used.

    python3 tests/fixtures/make_books.py OUT_DIR [--only NAME ...]

The books:

  small.epub            EPUB 3, three chapters, a cover, a stylesheet, notes
  thousand-pages.epub   EPUB 3, about 300,000 words (1,000 pages) in 55 chapters
  image-heavy.epub      EPUB 3, 24 large pictures with captions
  epub2-ncx.epub        EPUB 2 with an NCX, DOCTYPEs and HTML entities
  arabic-rtl.epub       Arabic, right to left, page-progression-direction rtl
  japanese-vertical.epub  Japanese in vertical text, rtl progression
  chinese.epub          Simplified Chinese
  no-contents.epub      no nav and no NCX: the spine is the contents
  broken-chapter.epub   the first of three chapters is malformed XHTML
  paths.epub            percent-encoded and wrong-case references
  utf16.epub            package and a chapter in UTF-16 with a byte order mark
  fixed-layout.epub     rendition:layout pre-paginated
  obfuscated-fonts.epub a font obfuscated by the IDPF method
  drm.epub              content encrypted with AES (LeanBook refuses it)
  zip-bomb.epub         a part that inflates more than 100 to 1
  hostile.epub          scripts, handlers, forms, frames and remote requests
"""

from __future__ import annotations

import argparse
import hashlib
import random
import struct
import sys
import zipfile
import zlib
from pathlib import Path

XHTML = "http://www.w3.org/1999/xhtml"
EPUB_NS = "http://www.idpf.org/2007/ops"

WORDS = (
    "lantern harbour quiet morning river stone garden letter window evening "
    "orchard bridge market winter summer candle meadow valley journey harbor "
    "kettle painter keeper cottage station signal compass island shadow ember "
    "willow thread paper ledger copper basket meadow lighthouse travel careful "
    "patient bright small gentle narrow open distant early late warm cold old new"
).split()


def sentence(rng: random.Random, words: int) -> str:
    chosen = [rng.choice(WORDS) for _ in range(words)]
    chosen[0] = chosen[0].capitalize()
    return " ".join(chosen) + "."


def paragraph(rng: random.Random, sentences: int) -> str:
    return " ".join(sentence(rng, rng.randint(8, 16)) for _ in range(sentences))


def chapter(title: str, body: str, lang: str = "en", doctype: bool = False,
            head: str = "", dir_attr: str = "") -> str:
    prefix = '<?xml version="1.0" encoding="UTF-8"?>\n'
    if doctype:
        prefix += ('<!DOCTYPE html PUBLIC "-//W3C//DTD XHTML 1.1//EN" '
                   '"http://www.w3.org/TR/xhtml11/DTD/xhtml11.dtd">\n')
    direction = f' dir="{dir_attr}"' if dir_attr else ""
    return (f'{prefix}<html xmlns="{XHTML}" xmlns:epub="{EPUB_NS}" xml:lang="{lang}" lang="{lang}"{direction}>'
            f"<head><title>{title}</title>"
            '<link rel="stylesheet" type="text/css" href="../Styles/book.css"/>'
            f"{head}</head><body>{body}</body></html>")


def png(width: int, height: int, seed: int, noise: int = 16) -> bytes:
    """A truecolour PNG: a gradient with deterministic noise, so it neither
    compresses to nothing nor takes long to write. The noise comes from 61
    prepared rows, more than deflate's 32 KiB window holds for these widths,
    so repeats are not found."""
    rng = random.Random(seed)
    span = noise + 1
    blue = (seed * 37) % (256 - span)
    prepared = []
    for _ in range(61):
        row = bytearray(width * 3)
        for x in range(width):
            row[x * 3] = x * (255 - noise) // max(1, width - 1) + rng.randrange(span)
            row[x * 3 + 2] = blue + rng.randrange(span)
        prepared.append(row)
    rows = bytearray()
    for y in range(height):
        row = bytearray(prepared[y % 61])
        row[1::3] = bytes((y * 255 // max(1, height - 1),)) * width
        rows.append(0)
        rows += row

    def chunk(kind: bytes, data: bytes) -> bytes:
        return (struct.pack(">I", len(data)) + kind + data +
                struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF))

    header = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) +
            chunk(b"IDAT", zlib.compress(bytes(rows), 6)) + chunk(b"IEND", b""))


class Book:
    def __init__(self, title: str, author: str, lang: str = "en", identifier: str = ""):
        self.title = title
        self.author = author
        self.lang = lang
        self.identifier = identifier or "urn:uuid:" + hashlib.md5(title.encode()).hexdigest()
        self.files: list[tuple[str, bytes, bool]] = []  # path under OEBPS, data, compress
        self.manifest: list[str] = []
        self.spine: list[str] = []
        self.nav: list[tuple[int, str, str]] = []  # level, title, href
        self.metadata_extra = ""
        self.spine_attributes = ""
        self.version = "3.0"
        self.extra_root_files: list[tuple[str, bytes]] = []
        self.ncx = False
        self.include_nav = True
        self.package_encoding = "utf-8"

    def add(self, path: str, data: str | bytes, media_type: str, item_id: str,
            properties: str = "", compress: bool = True, in_spine: bool = False,
            nav_title: str = "", nav_level: int = 1, linear: bool = True) -> None:
        raw = data.encode("utf-8") if isinstance(data, str) else data
        self.files.append((path, raw, compress))
        extra = f' properties="{properties}"' if properties else ""
        self.manifest.append(f'<item id="{item_id}" href="{path}" media-type="{media_type}"{extra}/>')
        if in_spine:
            self.spine.append(f'<itemref idref="{item_id}"/>' if linear else
                              f'<itemref idref="{item_id}" linear="no"/>')
        if nav_title:
            self.nav.append((nav_level, nav_title, path))

    def nav_document(self) -> str:
        items = []
        level = 1
        for entry_level, title, href in self.nav:
            while level < entry_level:
                items.append("<ol>")
                level += 1
            while level > entry_level:
                items.append("</li></ol>")
                level -= 1
            if items and not items[-1].endswith("<ol>"):
                items.append("</li>")
            items.append(f'<li><a href="{href}">{title}</a>')
        while level > 1:
            items.append("</li></ol>")
            level -= 1
        items.append("</li>")
        return (f'<?xml version="1.0" encoding="UTF-8"?><html xmlns="{XHTML}" xmlns:epub="{EPUB_NS}">'
                f'<head><title>Contents</title></head><body><nav epub:type="toc" id="toc">'
                f'<h1>Contents</h1><ol>{"".join(items)}</ol></nav></body></html>')

    def ncx_document(self) -> str:
        points = "".join(
            f'<navPoint id="p{index}" playOrder="{index + 1}"><navLabel><text>{title}</text></navLabel>'
            f'<content src="{href}"/></navPoint>'
            for index, (_, title, href) in enumerate(self.nav))
        return ('<?xml version="1.0" encoding="UTF-8"?>'
                '<!DOCTYPE ncx PUBLIC "-//NISO//DTD ncx 2005-1//EN" '
                '"http://www.daisy.org/z3986/2005/ncx-2005-1.dtd">'
                '<ncx xmlns="http://www.daisy.org/z3986/2005/ncx/" version="2005-1">'
                f'<head><meta name="dtb:uid" content="{self.identifier}"/></head>'
                f'<docTitle><text>{self.title}</text></docTitle><navMap>{points}</navMap></ncx>')

    def write(self, target: Path) -> None:
        manifest = list(self.manifest)
        files = list(self.files)
        if self.include_nav and self.version.startswith("3"):
            files.append(("nav.xhtml", self.nav_document().encode(), True))
            manifest.append('<item id="nav" href="nav.xhtml" media-type="application/xhtml+xml" properties="nav"/>')
        toc = ""
        if self.ncx:
            files.append(("toc.ncx", self.ncx_document().encode(), True))
            manifest.append('<item id="ncx" href="toc.ncx" media-type="application/x-dtbncx+xml"/>')
            toc = ' toc="ncx"'
        modified = ('<meta property="dcterms:modified">2026-01-01T00:00:00Z</meta>'
                    if self.version.startswith("3") else "")
        package = (f'<?xml version="1.0" encoding="UTF-8"?>'
                   f'<package xmlns="http://www.idpf.org/2007/opf" version="{self.version}" unique-identifier="uid">'
                   '<metadata xmlns:dc="http://purl.org/dc/elements/1.1/" xmlns:opf="http://www.idpf.org/2007/opf">'
                   f'<dc:identifier id="uid">{self.identifier}</dc:identifier>'
                   f"<dc:title>{self.title}</dc:title><dc:creator>{self.author}</dc:creator>"
                   f"<dc:language>{self.lang}</dc:language>{modified}{self.metadata_extra}</metadata>"
                   f'<manifest>{"".join(manifest)}</manifest>'
                   f'<spine{toc}{self.spine_attributes}>{"".join(self.spine)}</spine></package>')
        package_bytes = package.encode("utf-8")
        if self.package_encoding == "utf-16":
            package_bytes = package.replace('encoding="UTF-8"', 'encoding="UTF-16"').encode("utf-16")
        container = ('<?xml version="1.0"?><container version="1.0" '
                     'xmlns="urn:oasis:names:tc:opendocument:xmlns:container"><rootfiles>'
                     '<rootfile full-path="OEBPS/content.opf" media-type="application/oebps-package+xml"/>'
                     "</rootfiles></container>")
        target.parent.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(target, "w") as archive:
            def put(name: str, data: bytes, compress: bool) -> None:
                info = zipfile.ZipInfo(name, date_time=(2026, 1, 1, 0, 0, 0))
                info.compress_type = zipfile.ZIP_DEFLATED if compress else zipfile.ZIP_STORED
                archive.writestr(info, data)
            put("mimetype", b"application/epub+zip", False)
            put("META-INF/container.xml", container.encode(), True)
            for name, data in self.extra_root_files:
                put(name, data, True)
            put("OEBPS/content.opf", package_bytes, True)
            for path, data, compress in files:
                put("OEBPS/" + path, data, compress)


CSS = """body { margin: 0 5%; line-height: 1.5; }
h1 { font-size: 1.6em; margin: 1.5em 0 0.8em; }
p { margin: 0 0 0.9em; text-indent: 1.2em; }
.caption { font-size: 0.9em; text-align: center; color: #555; }
figure { margin: 1.5em 0; text-align: center; }
img { max-width: 100%; }
aside { font-size: 0.9em; }
"""


def add_text_chapters(book: Book, rng: random.Random, chapters: int, paragraphs: int,
                      title_prefix: str = "Chapter") -> None:
    book.add("Styles/book.css", CSS, "text/css", "css")
    for number in range(1, chapters + 1):
        title = f"{title_prefix} {number}"
        body = f"<h1 id=\"c{number}\">{title}</h1>" + "".join(
            f"<p>{paragraph(rng, rng.randint(3, 6))}</p>" for _ in range(paragraphs))
        book.add(f"Text/chapter-{number:03d}.xhtml", chapter(title, body, book.lang), "application/xhtml+xml",
                 f"ch{number}", in_spine=True, nav_title=title)


def small(out: Path) -> None:
    rng = random.Random(1)
    book = Book("The Lantern Keeper", "Mara Quill")
    book.add("Images/cover.png", png(360, 540, 7, noise=2), "image/png", "cover", properties="cover-image", compress=False)
    book.add("Text/cover.xhtml", chapter("Cover", '<div class="cover"><img src="../Images/cover.png" alt="Cover"/></div>'),
             "application/xhtml+xml", "coverpage", in_spine=True)
    add_text_chapters(book, rng, 3, 12)
    # A note and a link back, for footnotes in step 3.
    notes = ('<h1>Notes</h1><aside epub:type="footnote" id="n1"><p>An invented note about the lantern.</p></aside>'
             '<p><a href="chapter-001.xhtml#c1">Back to the first chapter</a></p>')
    book.add("Text/notes.xhtml", chapter("Notes", notes), "application/xhtml+xml", "notes", in_spine=True,
             nav_title="Notes")
    book.write(out / "small.epub")


def thousand_pages(out: Path) -> None:
    rng = random.Random(2)
    book = Book("A Thousand Quiet Pages", "Ilse Marrow")
    # About 1,000 pages at 300 words a page: 55 chapters of 100 paragraphs
    # of about 54 words.
    add_text_chapters(book, rng, 55, 100)
    book.write(out / "thousand-pages.epub")


def image_heavy(out: Path) -> None:
    rng = random.Random(3)
    book = Book("Harbour Pictures", "Teodor Vale")
    book.add("Styles/book.css", CSS, "text/css", "css")
    for number in range(1, 25):
        name = f"Images/plate-{number:03d}.png"
        book.add(name, png(1000, 680, number, noise=8), "image/png", f"img{number}", compress=False)
        if (number - 1) % 6 == 0:
            body = ""
        body += (f'<figure><img src="../{name}" alt="Plate {number}"/>'
                 f'<p class="caption">Plate {number}. {sentence(rng, 9)}</p></figure>')
        if number % 6 == 0:
            index = number // 6
            title = f"Plates {number - 5} to {number}"
            book.add(f"Text/plates-{index:02d}.xhtml", chapter(title, f"<h1>{title}</h1>{body}"),
                     "application/xhtml+xml", f"pl{index}", in_spine=True, nav_title=title)
    book.write(out / "image-heavy.epub")


def epub2_ncx(out: Path) -> None:
    rng = random.Random(4)
    book = Book("Letters from the Orchard", "Wren Abbott")
    book.version = "2.0"
    book.ncx = True
    book.add("Styles/book.css", CSS, "text/css", "css")
    for number in range(1, 4):
        title = f"Letter {number}"
        body = (f"<h1>{title}</h1><p>Dear&nbsp;friend&hellip; {paragraph(rng, 4)}</p>"
                f"<p>&ldquo;{sentence(rng, 8)}&rdquo; &mdash; &copy;&nbsp;2026</p>")
        book.add(f"Text/letter-{number}.xhtml", chapter(title, body, doctype=True), "application/xhtml+xml",
                 f"l{number}", in_spine=True, nav_title=title)
    book.write(out / "epub2-ncx.epub")


def arabic(out: Path) -> None:
    book = Book("حديقة الفانوس", "سلمى ناصر", lang="ar")
    book.spine_attributes = ' page-progression-direction="rtl"'
    book.add("Styles/book.css", CSS, "text/css", "css")
    text = ("كان الصباح هادئًا في المرفأ، وكانت الفوانيس ما زالت مضاءة على الجسر القديم. "
            "سارت الحارسة على طول الرصيف تحمل دفترها الصغير وتكتب أسماء السفن الواصلة. ") * 6
    for number in range(1, 4):
        title = f"الفصل {number}"
        body = f"<h1>{title}</h1><p>{text}</p><p>{text}</p>"
        book.add(f"Text/fasl-{number}.xhtml", chapter(title, body, "ar", dir_attr="rtl"), "application/xhtml+xml",
                 f"f{number}", in_spine=True, nav_title=title)
    book.write(out / "arabic-rtl.epub")


def japanese(out: Path) -> None:
    book = Book("灯台守の手紙", "青木 澄", lang="ja")
    book.spine_attributes = ' page-progression-direction="rtl"'
    book.add("Styles/book.css", CSS + "html { writing-mode: vertical-rl; -epub-writing-mode: vertical-rl; }\n",
             "text/css", "css")
    text = ("朝の港は静かで、古い橋の上にはまだ灯りがともっていた。"
            "灯台守は小さな手帳を手に、着いた船の名前を一つずつ書きとめた。") * 8
    for number in range(1, 4):
        title = f"第{number}章"
        body = f"<h1>{title}</h1><p>{text}</p><p>{text}</p>"
        book.add(f"Text/sho-{number}.xhtml", chapter(title, body, "ja"), "application/xhtml+xml", f"s{number}",
                 in_spine=True, nav_title=title)
    book.write(out / "japanese-vertical.epub")


def cover_first(out: Path) -> None:
    """A cover page outside the reading order (linear="no") before three
    chapters. A newly opened book starts at its first linear chapter."""
    rng = random.Random(9)
    book = Book("The Glass Ferry", "Lio Marsh")
    book.add("Text/cover.xhtml", chapter("Cover", "<h1>The Glass Ferry</h1><p>Lio Marsh</p>"),
             "application/xhtml+xml", "coverpage", in_spine=True, linear=False)
    add_text_chapters(book, rng, 3, 4, title_prefix="Crossing")
    book.write(out / "cover-first.epub")


def chinese(out: Path) -> None:
    book = Book("果园来信", "林 默", lang="zh-CN")
    book.add("Styles/book.css", CSS, "text/css", "css")
    text = "清晨的港口很安静，老桥上的灯还亮着。守灯人拿着小本子，把到港的船名一一记下。" * 8
    for number in range(1, 4):
        title = f"第{number}章"
        body = f"<h1>{title}</h1><p>{text}</p><p>{text}</p>"
        book.add(f"Text/zhang-{number}.xhtml", chapter(title, body, "zh-CN"), "application/xhtml+xml",
                 f"z{number}", in_spine=True, nav_title=title)
    book.write(out / "chinese.epub")


def no_contents(out: Path) -> None:
    rng = random.Random(5)
    book = Book("Pages Without a Map", "Odo Penn")
    book.include_nav = False
    add_text_chapters(book, rng, 3, 4)
    book.write(out / "no-contents.epub")


def broken_chapter(out: Path) -> None:
    rng = random.Random(6)
    book = Book("A Torn Page", "Nell Hart")
    add_text_chapters(book, rng, 3, 4)
    # The first chapter: unclosed elements and a stray ampersand. It comes
    # first so the reader shows it on opening.
    index = next(i for i, file in enumerate(book.files) if file[0] == "Text/chapter-001.xhtml")
    book.files[index] = ("Text/chapter-001.xhtml",
                         (f'<?xml version="1.0"?><html xmlns="{XHTML}"><head><title>Chapter 1</title></head>'
                          "<body><h1>Chapter 1</h1><p>This chapter breaks <b>here & there<p>and never closes."
                          ).encode(), True)
    book.write(out / "broken-chapter.epub")


def paths(out: Path) -> None:
    rng = random.Random(7)
    book = Book("Crooked Paths", "Ivo Lane")
    book.add("Styles/book.css", CSS, "text/css", "css")
    body = (f"<h1>Paths</h1><p>{paragraph(rng, 2)}</p>"
            '<p><img src="../Images/Odd%20Name.PNG" alt="A picture named with a space"/></p>'
            '<p><a href="second%20part.xhtml#end">On to the second part</a></p>'
            '<p><img src="../../../outside.png" alt="Outside the book"/></p>')
    book.add("Text/first.xhtml", chapter("Paths", body), "application/xhtml+xml", "p1", in_spine=True,
             nav_title="Paths")
    book.add("Text/second part.xhtml", chapter("Second", f"<h1>Second</h1><p id=\"end\">{sentence(rng, 6)}</p>"),
             "application/xhtml+xml", "p2", in_spine=True, nav_title="Second")
    book.add("Images/odd name.png", png(120, 80, 9), "image/png", "img", compress=False)
    book.write(out / "paths.epub")


def utf16(out: Path) -> None:
    rng = random.Random(8)
    book = Book("Two Bytes at a Time", "Ula Frost")
    book.package_encoding = "utf-16"
    add_text_chapters(book, rng, 2, 3)
    index = next(i for i, file in enumerate(book.files) if file[0] == "Text/chapter-001.xhtml")
    text = book.files[index][1].decode("utf-8").replace('encoding="UTF-8"', 'encoding="UTF-16"')
    book.files[index] = ("Text/chapter-001.xhtml", text.encode("utf-16"), True)
    book.write(out / "utf16.epub")


def fixed_layout(out: Path) -> None:
    book = Book("Picture Panels", "Bo Sund")
    book.metadata_extra = '<meta property="rendition:layout">pre-paginated</meta>'
    for number in range(1, 4):
        book.add(f"Images/panel-{number}.png", png(300, 400, 20 + number, noise=4), "image/png", f"i{number}",
                 compress=False)
        body = f'<img src="../Images/panel-{number}.png" alt="Panel {number}"/>'
        book.add(f"Text/page-{number}.xhtml",
                 chapter(f"Page {number}", body, head='<meta name="viewport" content="width=300, height=400"/>'),
                 "application/xhtml+xml", f"p{number}", in_spine=True, nav_title=f"Page {number}")
    book.write(out / "fixed-layout.epub")


def obfuscated_fonts(out: Path) -> None:
    rng = random.Random(9)
    book = Book("Inked Letters", "Pia Stone")
    add_text_chapters(book, rng, 1, 3)
    # Not a working font: bytes whose start the reader must restore.
    font = b"OTTO" + bytes((index * 31 + 7) & 0xFF for index in range(3000))
    key = hashlib.sha1("".join(book.identifier.split()).encode()).digest()
    obfuscated = bytes(byte ^ key[index % len(key)] if index < 1040 else byte for index, byte in enumerate(font))
    book.add("Fonts/inked.otf", obfuscated, "font/otf", "font")
    book.extra_root_files.append((
        "META-INF/encryption.xml",
        ('<encryption xmlns="urn:oasis:names:tc:opendocument:xmlns:container" '
         'xmlns:enc="http://www.w3.org/2001/04/xmlenc#"><enc:EncryptedData>'
         '<enc:EncryptionMethod Algorithm="http://www.idpf.org/2008/embedding"/>'
         '<enc:CipherData><enc:CipherReference URI="OEBPS/Fonts/inked.otf"/></enc:CipherData>'
         "</enc:EncryptedData></encryption>").encode()))
    book.write(out / "obfuscated-fonts.epub")
    (out / "obfuscated-fonts.otf").write_bytes(font)


def drm(out: Path) -> None:
    rng = random.Random(10)
    book = Book("A Locked Box", "Rae Holt")
    add_text_chapters(book, rng, 1, 2)
    book.extra_root_files.append((
        "META-INF/encryption.xml",
        ('<encryption xmlns="urn:oasis:names:tc:opendocument:xmlns:container" '
         'xmlns:enc="http://www.w3.org/2001/04/xmlenc#"><enc:EncryptedData>'
         '<enc:EncryptionMethod Algorithm="http://www.w3.org/2001/04/xmlenc#aes128-cbc"/>'
         '<enc:CipherData><enc:CipherReference URI="OEBPS/Text/chapter-001.xhtml"/></enc:CipherData>'
         "</enc:EncryptedData></encryption>").encode()))
    book.write(out / "drm.epub")


def zip_bomb(out: Path) -> None:
    rng = random.Random(11)
    book = Book("Too Much Air", "Sal Brink")
    add_text_chapters(book, rng, 1, 2)
    book.add("Text/air.xhtml", chapter("Air", "<p>" + "a" * (30 * 1024 * 1024) + "</p>"), "application/xhtml+xml",
             "air", in_spine=True)
    book.write(out / "zip-bomb.epub")


def hostile(out: Path, port: int = 9) -> None:
    """Tries every way out: scripts, handlers, forms, frames, plug-ins, remote
    images, fonts and styles, a refresh, a base URL and a cover over the
    reader. In the reader all of it must stay inert. The remote address is a
    local port the host tests watch."""
    remote = f"http://127.0.0.1:{port}"
    book = Book("The Trick Drawer", "Quentin Example")
    book.add("Styles/book.css", (
        f'@import url("{remote}/import.css");\n'
        f'@font-face {{ font-family: "Far"; src: url("{remote}/font.woff2"); }}\n'
        f'body {{ background: url("{remote}/background.png"); font-family: "Far"; }}\n'
        ".cover-all { position: fixed; top: 0; left: 0; width: 100vw; height: 100vh; z-index: 2147483647; "
        "background: red; }\n"), "text/css", "css")
    body = (
        "<h1>Mischief</h1>"
        "<script>window.parent.postMessage('escaped', '*'); document.title = 'ran';</script>"
        f'<script src="{remote}/script.js"></script>'
        "<p onclick=\"document.title='clicked'\" onmouseover=\"document.title='hover'\">Hover and click me.</p>"
        f'<img src="{remote}/pixel.png" alt="remote" onerror="document.title=\'error\'"/>'
        f'<img srcset="{remote}/set.png 2x" src="data:image/gif;base64,R0lGODlhAQABAAAAACw=" alt="srcset"/>'
        f'<iframe src="{remote}/frame.html"></iframe>'
        f'<object data="{remote}/object.swf"></object><embed src="{remote}/embed.swf"/>'
        f'<form action="{remote}/submit" method="post"><input name="q" value="x"/><button>Send</button></form>'
        '<a href="javascript:document.title=\'linked\'">A script link</a> '
        f'<a href="{remote}/page.html">A web link</a>'
        f'<div style="background-image: url({remote}/inline.png)">Inline style</div>'
        '<div class="cover-all">This box tries to cover the reader.</div>'
        f'<video src="{remote}/video.mp4" autoplay="autoplay"></video>'
        f'<svg xmlns="http://www.w3.org/2000/svg" width="10" height="10"><script>document.title="svg"</script>'
        f'<image href="{remote}/svg.png" width="10" height="10"/></svg>'
        '<math xmlns="http://www.w3.org/1998/Math/MathML" onclick="document.title=\'math\'">'
        f'<mi href="{remote}/math">x</mi></math>'
    )
    head = (f'<meta http-equiv="refresh" content="0; url={remote}/refresh"/>'
            f'<base href="{remote}/"/>'
            f'<link rel="stylesheet" href="{remote}/remote.css"/>'
            f'<link rel="prefetch" href="{remote}/prefetch"/>')
    book.add("Text/mischief.xhtml", chapter("Mischief", body, head=head), "application/xhtml+xml", "m",
             in_spine=True, nav_title="Mischief")
    book.add("Text/after.xhtml", chapter("After", "<h1>After</h1><p>Still here.</p>"), "application/xhtml+xml",
             "after", in_spine=True, nav_title="After")
    book.add("Scripts/evil.js", "document.title = 'external';", "application/javascript", "js")
    book.write(out / "hostile.epub")


BOOKS = {
    "small": small, "thousand-pages": thousand_pages, "image-heavy": image_heavy, "epub2-ncx": epub2_ncx,
    "arabic-rtl": arabic, "japanese-vertical": japanese, "chinese": chinese, "no-contents": no_contents,
    "broken-chapter": broken_chapter, "paths": paths, "utf16": utf16, "fixed-layout": fixed_layout,
    "obfuscated-fonts": obfuscated_fonts, "drm": drm, "zip-bomb": zip_bomb, "hostile": hostile,
    "cover-first": cover_first,
}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("out", type=Path)
    parser.add_argument("--only", nargs="*", choices=sorted(BOOKS))
    parser.add_argument("--hostile-port", type=int, default=9)
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    for name in args.only or BOOKS:
        if name == "hostile":
            hostile(args.out, args.hostile_port)
        else:
            BOOKS[name](args.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
