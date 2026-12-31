// Tests for remark-repo-markdown.js. Run with `npm test` in website/.
// The blog branch (linkPagesByRoute) has no release note using it yet, so the
// site build alone would not notice if it broke.

import assert from 'node:assert/strict';
import path from 'node:path';
import {test} from 'node:test';
import {fileURLToPath} from 'node:url';

import sitePages from '../site-pages.js';
import remarkRepoMarkdown from './remark-repo-markdown.js';

const repoRoot = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..');
const repoUrl = 'https://github.com/genestealer/everblu-meters-esp8266-improved';
const settings = {repoRoot, repoUrl, branch: 'main', pages: sitePages};
const blogSettings = {...settings, linkPagesByRoute: true};
const releaseNote = {path: path.join(repoRoot, 'release_notes', 'RELEASE_NOTES_v3.8.0.md')};

function rewrite(url, options) {
  const link = {type: 'link', url, children: []};
  const tree = {type: 'root', children: [{type: 'paragraph', children: [link]}]};
  remarkRepoMarkdown(options)(tree, releaseNote);
  return link.url;
}

test('a release note link to a site page gets the page address on the site', () => {
  assert.equal(
    rewrite('../docs/getting-started/esphome.md#9-take-the-first-reading', blogSettings),
    '/docs/getting-started/esphome#9-take-the-first-reading',
  );
  assert.equal(rewrite('../docs/README.md', blogSettings), '/docs');
  assert.equal(rewrite('../ESPHOME/README.md', blogSettings), '/ESPHOME');
});

test('a docs page link to a site page is left for Docusaurus to resolve', () => {
  assert.equal(
    rewrite('../docs/getting-started/esphome.md', settings),
    '../docs/getting-started/esphome.md',
  );
});

test('a link to a repository file that is not on the site goes to GitHub', () => {
  // The root README is not a site page: the site's home page is src/pages/index.js.
  assert.equal(rewrite('../README.md', blogSettings), `${repoUrl}/blob/main/README.md`);
  assert.equal(
    rewrite('../CHANGELOG.md#v380---2026-12-30', blogSettings),
    `${repoUrl}/blob/main/CHANGELOG.md#v380---2026-12-30`,
  );
  assert.equal(rewrite('../ESPHOME/packages', blogSettings), `${repoUrl}/tree/main/ESPHOME/packages`);
});

test('anchors, absolute paths and other schemes are left alone', () => {
  assert.equal(rewrite('#upgrade-notes', blogSettings), '#upgrade-notes');
  assert.equal(rewrite('/docs', blogSettings), '/docs');
  assert.equal(rewrite('https://esphome.io/', blogSettings), 'https://esphome.io/');
  assert.equal(rewrite('mailto:someone@example.com', blogSettings), 'mailto:someone@example.com');
});

test('a link to a missing file stops the build', () => {
  assert.throws(
    () => rewrite('../docs/no-such-page.md', blogSettings),
    /Broken link in release_notes\/RELEASE_NOTES_v3\.8\.0\.md/,
  );
});
