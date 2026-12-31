# Documentation website

The source of <https://genestealer.github.io/everblu-meters-esp8266-improved/>, built with [Docusaurus](https://docusaurus.io/).

The site has no copies of the pages. It reads the Markdown files where they are in the repository, so each page reads the same on GitHub and on the site:

- [site-pages.js](site-pages.js) lists the pages on the site. [sidebars.js](sidebars.js) puts them in the sidebar. To add a page, add it to both.
- The blog is `release_notes/`. Each `RELEASE_NOTES_vX.Y.Z.md` becomes a post once `CHANGELOG.md` has a dated `## [vX.Y.Z] - YYYY-MM-DD` heading for that version.
- [src/pages/index.js](src/pages/index.js) is the home page.

## Writing pages for the site

Write the pages as normal GitHub Markdown. The site reads `.md` files as CommonMark, as GitHub does, so HTML comments and `<details>` blocks work. [plugins/remark-repo-markdown.js](plugins/remark-repo-markdown.js) also:

- shows GitHub alerts (`> [!NOTE]`, `> [!WARNING]` and so on) as coloured boxes
- hides photo and screenshot placeholders: a quote that starts with `**[Photo to add]**` or `**[Screenshot to add]**`. When the picture exists, replace the placeholder with the image
- sends links to files that are not on the site (code, YAML examples, technical docs) to the file on GitHub, on `main`
- in the release notes, sends links to pages that are on the site to the page on the site

A link to a missing file stops the build, as does a link to a missing heading on a site page. Links to headings in files on GitHub are not checked.

## Build it

Needs the Node.js version in [.nvmrc](.nvmrc) (or any version from 20.19 up).

```sh
cd website
npm ci
npm test           # tests for the link-rewriting plugin
npm run build      # the site goes in website/build
npm run serve      # look at the built site on http://localhost:3000/everblu-meters-esp8266-improved/
```

`npm start` runs a live preview that reloads as you edit.

On Windows in a Google Drive folder, `npm ci` can be slow or fail on file locks. Copy the repository to a folder outside Drive and build there.

## Publishing

`.github/workflows/docs-site.yml` builds the site on pull requests into `develop` or `main` (not drafts) and publishes it to GitHub Pages on every push to `main`, so the site always matches the released version.

Dependencies are pinned in `package.json` and `package-lock.json`. Update them by hand: change the versions, run `npm install`, build and check the site, then commit both files. The `overrides` block pins patched versions of build-time packages that Docusaurus pulls in. Remove an entry once Docusaurus itself requires a fixed version. `domutils` and `html-minifier-terser` still have advisories: no fixed `domutils` works with Docusaurus's `css-select` and `html-minifier-terser` has no fixed release. Both only process this repository's own pages during the build.
