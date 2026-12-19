#!/usr/bin/env node
// Checks the LeanBook for Android site with Node.js built-ins only, in the
// style of the site checks of the other Lean apps (docs/ORIGIN.md):
//
//   node site/validate.mjs
//
// It checks the page structure, the link to the 0.1.0 release, the links
// the page must keep, local assets, image sizes and alt text, that nothing
// loads from another host, and the writing rules.
import { readFile, readdir, stat } from "node:fs/promises";
import { dirname, extname, relative, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const APP = "leanbook";
const NAME = "LeanBook";
const BASE = `https://abooodbah.github.io/${APP}-android/`;
const REPO = `https://github.com/abooodbah/${APP}-android`;
const DESKTOP = `https://github.com/abooodbah/${APP}`;

const siteRoot = dirname(fileURLToPath(import.meta.url));
const failures = [];
const fail = (message) => failures.push(message);
function requireMatch(value, pattern, message) {
  if (!pattern.test(value)) fail(message);
}
const escape = (text) => text.replace(/[.*+?^${}()|[\]\\/]/g, "\\$&");

const html = await readFile(resolve(siteRoot, "index.html"), "utf8").catch(() => "");
const css = await readFile(resolve(siteRoot, "styles.css"), "utf8").catch(() => "");

// --- Required files ----------------------------------------------------------

const required = [
  ".nojekyll",
  "index.html",
  "styles.css",
  "robots.txt",
  "sitemap.xml",
  "site.webmanifest",
  `assets/${APP}-icon.png`,
  `assets/${APP}-phone-light.png`,
  `assets/${APP}-phone-dark.png`,
  `assets/${APP}-phone-arabic.png`,
  `assets/${APP}-phone-japanese.png`,
  "assets/social-preview.png",
];
for (const file of required) {
  try {
    if (!(await stat(resolve(siteRoot, file))).isFile()) fail(`required path is not a file: ${file}`);
  } catch {
    fail(`missing required site file: ${file}`);
  }
}

// --- Document structure -------------------------------------------------------

requireMatch(html, /^<!doctype html>/i, "index.html must start with an HTML5 doctype");
requireMatch(html, /<html\s+lang="en">/i, "the document language must be declared");
requireMatch(html, /<meta\s+charset="utf-8">/i, "the character set must be declared");
requireMatch(html, /<meta\s+name="viewport"\s+content="width=device-width, initial-scale=1">/i,
  "the viewport must be declared");
requireMatch(html, new RegExp(`<title>${NAME} for Android[^<]*</title>`), `the title must start with ${NAME} for Android`);
requireMatch(html, /<meta\s+name="description"\s+content="[^"]{50,160}">/i,
  "a description of 50 to 160 characters is required");
requireMatch(html, new RegExp(`<link\\s+rel="canonical"\\s+href="${escape(BASE)}">`), "the canonical URL is required");
requireMatch(html, /<meta\s+property="og:image"\s+content="[^"]+social-preview\.png">/i,
  "the social preview image is required");
const h1 = html.match(/<h1>([^<]*)<\/h1>/g) ?? [];
if (h1.length !== 1) fail(`the page needs exactly one h1, found ${h1.length}`);
requireMatch(html, /<main\b[^>]*id="main"/, "the main landmark needs id=\"main\"");
requireMatch(html, /<a class="skip-link" href="#main">/, "a skip link to the main content is required");

// --- The download -------------------------------------------------------------
//
// Version 0.1.0 is on GitHub's releases page, with its sums. The page links
// to that release, not to a file, so the sums and the notes are next to the
// download. LeanBook is not on Google Play.

const RELEASE = `${REPO}/releases/tag/v0.1.0`;
if (!html.includes(`href="${RELEASE}"`)) fail(`the page must link to the 0.1.0 release: ${RELEASE}`);
if (/href="[^"]*\.(?:apk|aab)"/i.test(html)) fail("the page must link to the release, not straight to a file");
if (/play\.google\.com/i.test(html)) fail("the page must not link to Google Play: LeanBook is not there");
requireMatch(html, /<p class="status">[^<]*0\.1\.0[^<]*<\/p>/, "the page must name the version it offers");
requireMatch(html, /\.sha256/, "the page must say how to check the download");

// --- Links the page must keep -----------------------------------------------

const mustLink = [
  [REPO, "the source repository"],
  [`${REPO}/blob/main/docs/SPEC.md`, "the specification"],
  [`${REPO}/blob/main/THIRD_PARTY_NOTICES.md`, "the third-party notices"],
  [DESKTOP, "desktop LeanBook"],
];
for (const [url, what] of mustLink) {
  if (!html.includes(`href="${url}"`)) fail(`the page must link to ${what}: ${url}`);
}

const ids = new Set([...html.matchAll(/\sid="([^"]+)"/g)].map((m) => m[1]));
for (const match of html.matchAll(/href="#([^"]*)"/g)) {
  if (match[1] && !ids.has(match[1])) fail(`same-page link to a missing id: #${match[1]}`);
}

async function checkLocal(reference, from) {
  if (/^(?:[a-z]+:|#|\/\/)/i.test(reference)) return;
  const path = resolve(siteRoot, reference.split(/[?#]/)[0] || "index.html");
  if (!path.startsWith(siteRoot)) {
    fail(`${from} points outside the site: ${reference}`);
    return;
  }
  try {
    await stat(path);
  } catch {
    fail(`${from} points to a missing file: ${reference}`);
  }
}
for (const match of html.matchAll(/(?:href|src)="([^"]+)"/g)) await checkLocal(match[1], "index.html");
for (const match of css.matchAll(/url\("?([^")]+)"?\)/g)) await checkLocal(match[1], "styles.css");
let manifest = {};
try {
  manifest = JSON.parse(await readFile(resolve(siteRoot, "site.webmanifest"), "utf8"));
} catch {
  fail("site.webmanifest must be JSON");
}
for (const icon of manifest.icons ?? []) await checkLocal(icon.src, "site.webmanifest");
if (manifest.name !== `${NAME} for Android`) fail(`site.webmanifest must name ${NAME} for Android`);

// Plain links only: the page loads nothing from any of these hosts.
const allowedHosts = new Set(["https://github.com", "https://abooodbah.github.io"]);
for (const match of html.matchAll(/(?:href|src|content)="(https?:\/\/[^"/]+)/g)) {
  if (!allowedHosts.has(match[1])) fail(`unexpected external host: ${match[1]}`);
}
if (/<script\b/i.test(html)) fail("the page must not contain any script");
if (/<(?:iframe|object|embed)\b/i.test(html)) fail("the page must not embed other pages");
if (/\son[a-z]+="/i.test(html)) fail("the page must not use inline event handlers");
for (const match of html.matchAll(/<link\b[^>]*rel="(?:stylesheet|preload|preconnect|dns-prefetch)"[^>]*>/gi)) {
  if (/href="https?:/i.test(match[0])) fail(`the page must not load anything from another host: ${match[0]}`);
}
for (const match of html.matchAll(/\ssrc="(https?:[^"]+)"/gi)) {
  fail(`the page must not load anything from another host: ${match[1]}`);
}
if (/@import/i.test(css) || /url\(\s*["']?https?:/i.test(css)) {
  fail("styles.css must not load anything from another host");
}
if (/@font-face/i.test(css)) fail("styles.css must use system fonts only");

// --- Images -------------------------------------------------------------------

async function pngSize(file) {
  const png = await readFile(resolve(siteRoot, file));
  return [png.readUInt32BE(16), png.readUInt32BE(20)];
}
for (const match of html.matchAll(/<img\b([^>]*)>/gi)) {
  const attributes = match[1];
  const alt = attributes.match(/\salt="([^"]*)"/);
  const src = attributes.match(/\ssrc="([^"]+)"/)?.[1] ?? "(no src)";
  if (!alt) {
    fail(`image has no alt attribute: ${src}`);
    continue;
  }
  const decorative = /-icon\.png$/.test(src);
  if (!decorative && alt[1].trim().length < 40) fail(`image needs descriptive alt text: ${src}`);
  const declared = [attributes.match(/\swidth="(\d+)"/)?.[1], attributes.match(/\sheight="(\d+)"/)?.[1]].map(Number);
  if (!declared[0] || !declared[1]) {
    fail(`image needs width and height attributes: ${src}`);
    continue;
  }
  if (src.endsWith(".png")) {
    try {
      const [width, height] = await pngSize(src);
      // The icon is drawn smaller than its file in the header and footer;
      // it only has to keep its shape.
      const mismatch = decorative
        ? declared[0] * height !== declared[1] * width
        : declared[0] !== width || declared[1] !== height;
      if (mismatch) {
        fail(`${src} is ${width}x${height} but the page declares ${declared[0]}x${declared[1]}`);
      }
    } catch (error) {
      fail(`${src} could not be inspected: ${error.message}`);
    }
  }
}
try {
  const [w, h] = await pngSize("assets/social-preview.png");
  if (w !== 1024 || h !== 500) fail("assets/social-preview.png must be the 1024x500 feature graphic");
  const [iw, ih] = await pngSize(`assets/${APP}-icon.png`);
  if (iw !== 192 || ih !== 192) fail(`assets/${APP}-icon.png must be 192x192`);
} catch {
  // Reported above as a missing required file.
}
let total = 0;
// What a phone downloads: the icon and the screenshots. The social preview
// is only fetched by link previews.
for (const file of ["icon", "phone-light", "phone-dark", "phone-arabic", "phone-japanese"]) {
  total += (await stat(resolve(siteRoot, "assets", `${APP}-${file}.png`)).catch(() => ({ size: 0 }))).size;
}
if (total > 400 * 1024) fail(`the page images are ${Math.round(total / 1024)} KB; keep them under 400 KB for phones`);

// --- Search engine files -----------------------------------------------------------

const robots = await readFile(resolve(siteRoot, "robots.txt"), "utf8").catch(() => "");
requireMatch(robots, new RegExp(`^Sitemap: ${escape(BASE)}sitemap\\.xml$`, "m"), "robots.txt must name the sitemap");
const sitemap = await readFile(resolve(siteRoot, "sitemap.xml"), "utf8").catch(() => "");
requireMatch(sitemap, new RegExp(`<loc>${escape(BASE)}</loc>`), "sitemap.xml must list the site URL");
requireMatch(sitemap, /<lastmod>\d{4}-\d{2}-\d{2}<\/lastmod>/, "sitemap.xml must give a lastmod date");

// --- Accessibility and responsive CSS --------------------------------------------------

requireMatch(css, /:focus-visible\s*\{[^}]*outline:/s, "visible focus styles are required");
requireMatch(css, /prefers-reduced-motion:\s*reduce/i, "reduced-motion support is required");
requireMatch(css, /prefers-color-scheme:\s*dark/i, "dark appearance support is required");
requireMatch(css, /@media\s*\(max-width:\s*52rem\)/i, "phone layout rules are required");
requireMatch(css, /body\s*\{[^}]*background:/s, "body needs an explicit background");

// --- Writing rules over every text file in site/ ---------------------------------------

// Built from parts so this file does not contain the phrases it bans.
const join = (...parts) => parts.join("");
const banned = [
  join("ultra", "-lightweight"), join("blazing", " fast"), join("zero", " dependency"),
  join("zero", "-dependency"), join("completely", " secure"), join("no network", " access"),
  join("seam", "less"), join("power", "ful"), join("revolution", "ary"), join("effort", "less"),
  join("cutting", "-edge"), join("world", "-class"), join("best", "-in-class"),
  "lorem ipsum", "TODO", "TBD",
];
const attribution = [join("Co-Authored", "-By"), join("Claude", "-Session"), join("Generated", " with"),
  join("Generated", " by"), join("claude", ".ai"), join("claude", ".com"), join("anthro", "pic")];
const textTypes = new Set([".html", ".css", ".mjs", ".md", ".txt", ".xml", ".webmanifest", ".svg"]);
async function walk(directory) {
  const files = [];
  for (const entry of await readdir(directory, { withFileTypes: true })) {
    const path = resolve(directory, entry.name);
    if (entry.isDirectory()) files.push(...(await walk(path)));
    else files.push(path);
  }
  return files;
}
for (const path of await walk(siteRoot)) {
  if (!textTypes.has(extname(path))) continue;
  const name = relative(siteRoot, path);
  const text = await readFile(path, "utf8");
  if (text.includes("\u2014")) fail(`${name} contains an em dash`);
  if (name === "validate.mjs") continue;
  const lower = text.toLowerCase();
  for (const phrase of banned) {
    const hit = phrase === phrase.toUpperCase() ? text.includes(phrase) : lower.includes(phrase.toLowerCase());
    if (hit) fail(`${name} uses the banned phrase "${phrase}"`);
  }
  for (const marker of attribution) {
    if (lower.includes(marker.toLowerCase())) fail(`${name} contains attribution (${marker})`);
  }
  if (/\bsecure\b/i.test(text)) fail(`${name} claims "secure"; state what the code does instead`);
}

if (failures.length > 0) {
  console.error(`${NAME} for Android site validation failed:`);
  for (const failure of failures) console.error(`- ${failure}`);
  process.exitCode = 1;
} else {
  console.log(`${NAME} for Android site validation passed (structure, the download, links, assets, and wording).`);
}
