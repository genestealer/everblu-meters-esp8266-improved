// Turns the release notes in release_notes/ into the website's blog, read in
// place. Each post is dated from its "## [vX.Y.Z] - YYYY-MM-DD" heading in
// CHANGELOG.md, gets a short address (/blog/v3.8.0) and a title without the
// "Release Notes - " prefix the files use for GitHub releases. Notes for a
// version with no dated CHANGELOG heading (not released yet) are left out.

import fs from 'node:fs';
import path from 'node:path';

const VERSION_RE = /RELEASE_NOTES_v(\d+)\.(\d+)\.(\d+)\.md$/;
const CHANGELOG_RE = /^## \[(v\d+\.\d+\.\d+)\] - (\d{4}-\d{2}-\d{2})/gm;
const TITLE_PREFIX_RE = /^(Release Notes|Breaking Changes)\s*-\s*/i;
const ALERT_RE = /^\[!(NOTE|TIP|IMPORTANT|WARNING|CAUTION)\]$/;

export function readReleaseDates(changelogPath) {
  const text = fs.readFileSync(changelogPath, 'utf8');
  return new Map([...text.matchAll(CHANGELOG_RE)].map((m) => [m[1], m[2]]));
}

// Docusaurus takes the summary from the first line of text, which is only
// "[!WARNING]" when the notes open with a GitHub alert. Use the alert's text.
function firstSentence(file) {
  for (const raw of fs.readFileSync(file, 'utf8').split(/\r?\n/)) {
    const line = raw.replace(/^>\s?/, '').trim();
    if (line && !line.startsWith('#') && !ALERT_RE.test(line)) {
      return line.replace(/\*\*|`/g, '').replace(/\[([^\]]+)\]\([^)]*\)/g, '$1');
    }
  }
  return '';
}

export function processReleasePosts({changelogPath, releaseNotesDir, blogBaseUrl}) {
  return async ({blogPosts}) => {
    const dates = readReleaseDates(changelogPath);
    const released = [];
    const versionParts = new Map();
    for (const post of blogPosts) {
      const {metadata} = post;
      const match = VERSION_RE.exec(metadata.source);
      const version = match && `v${match[1]}.${match[2]}.${match[3]}`;
      const date = version && dates.get(version);
      if (!date) {
        continue;
      }
      metadata.date = new Date(`${date}T00:00:00Z`);
      metadata.title = metadata.title.replace(TITLE_PREFIX_RE, '');
      metadata.slug = `/${version}`;
      metadata.permalink = `${blogBaseUrl}/${version}`;
      if (ALERT_RE.test(metadata.description.trim())) {
        metadata.description = firstSentence(path.join(releaseNotesDir, path.basename(metadata.source)));
      }
      versionParts.set(post, match.slice(1, 4).map(Number));
      released.push(post);
    }
    // Newest first; several releases can share a date, so the version decides.
    return released.sort((a, b) => {
      const [x, y] = [versionParts.get(a), versionParts.get(b)];
      return b.metadata.date - a.metadata.date || y[0] - x[0] || y[1] - x[1] || y[2] - x[2];
    });
  };
}
