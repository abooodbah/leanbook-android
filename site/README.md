# LeanBook for Android site

A static page for GitHub Pages: `index.html`, `styles.css`, and the files
in `assets/`. There is no build step, no script, no cookie, and no font or
style from another host. It links to the 0.1.0 release on GitHub, not to a
file, so the sums and the notes are next to the download.

The page is not deployed yet. Deploying it needs GitHub Pages turned on in
the repository's settings, which is the owner's choice.

## Preview

```sh
python3 -m http.server 8080 --directory site
```

Then open `http://localhost:8080/`.

## Validate

```sh
node site/validate.mjs
```

It checks the page structure, the link to the 0.1.0 release, the links
the page must keep, same-page and local links, image
sizes and alt text, that nothing is loaded from another host, and the
writing rules. CI runs it on every pull request. It does not replace a look
in a browser at phone and desktop widths.

## Images

`tools/store-graphics/make.py` writes them:

- `assets/leanbook-phone-light.png`, `-dark.png`, `-arabic.png` and
  `-japanese.png` are the Play listing screenshots in `store/screenshots/`,
  scaled to 540x960 and reduced to 256 colours.
- `assets/social-preview.png` is `store/feature-graphic.png` (1024x500).
- `assets/leanbook-icon.png` is `store/icon-512.png` scaled to 192x192.
