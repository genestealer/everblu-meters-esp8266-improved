// Makes the repository's GitHub-flavoured Markdown pages work on the website
// without changing how they look on GitHub:
//
// - GitHub alerts (> [!NOTE], > [!WARNING] and so on) become Docusaurus
//   admonitions.
// - Photo and screenshot placeholders (a quote starting with
//   **[Photo to add]** or **[Screenshot to add]**) are hidden. Once the picture
//   exists, replace the placeholder with the image in the page.
// - Relative links to repository files that are not on the website point to
//   the file on GitHub instead. A link to a file that does not exist stops the
//   build. With linkPagesByRoute (the blog), links to site pages get the
//   page's address on the site.
//
// It runs before Docusaurus's own Markdown plugins (beforeDefaultRemarkPlugins).

import fs from 'node:fs';
import path from 'node:path';

const ALERTS = {
  NOTE: {name: 'note'},
  TIP: {name: 'tip'},
  IMPORTANT: {name: 'info', title: 'Important'},
  WARNING: {name: 'warning'},
  CAUTION: {name: 'danger', title: 'Caution'},
};
const ALERT_RE = /^\[!(NOTE|TIP|IMPORTANT|WARNING|CAUTION)\][ \t]*(?:\r?\n|$)/;
const PLACEHOLDER_RE = /^\[(Photo|Screenshot) to add\]$/;
const SCHEME_RE = /^[a-z][a-z0-9+.-]*:/i;

const comparable =
  process.platform === 'win32' ? (p) => p.toLowerCase() : (p) => p;

function textOf(node) {
  if (typeof node.value === 'string') {
    return node.value;
  }
  return (node.children ?? []).map(textOf).join('');
}

function isPlaceholder(node) {
  const lead = node.children?.[0]?.children?.[0];
  return (
    node.children[0].type === 'paragraph' &&
    lead?.type === 'strong' &&
    PLACEHOLDER_RE.test(textOf(lead).trim())
  );
}

function convertAlert(node) {
  const first = node.children[0];
  const lead = first?.type === 'paragraph' ? first.children[0] : undefined;
  const match = lead?.type === 'text' ? ALERT_RE.exec(lead.value) : null;
  if (!match) {
    return;
  }
  lead.value = lead.value.slice(match[0].length);
  if (lead.value === '') {
    first.children.shift();
  }
  if (first.children.length === 0) {
    node.children.shift();
  }
  const {name, title} = ALERTS[match[1]];
  node.type = 'containerDirective';
  node.name = name;
  node.attributes = {};
  if (title) {
    node.children.unshift({
      type: 'paragraph',
      data: {directiveLabel: true},
      children: [{type: 'text', value: title}],
    });
  }
}

function rewriteLink(node, file, options) {
  const {url} = node;
  if (!url || SCHEME_RE.test(url) || url.startsWith('#') || url.startsWith('/')) {
    return;
  }
  const cut = url.search(/[?#]/);
  const target = cut === -1 ? url : url.slice(0, cut);
  const suffix = cut === -1 ? '' : url.slice(cut);
  const absolute = path.resolve(path.dirname(file.path), decodeURIComponent(target));
  const page = options.pages.get(comparable(absolute));
  if (page) {
    // Docusaurus resolves links between docs pages itself, but not from a blog
    // post to a docs page, so those get the page's address on the site.
    if (options.linkPagesByRoute) {
      node.url = `/${page.replace(/\.md$/i, '').replace(/(^|\/)(README|index)$/i, '')}${suffix}`;
    }
    return;
  }
  const relative = path.relative(options.repoRoot, absolute).split(path.sep).join('/');
  const where = path.relative(options.repoRoot, file.path).split(path.sep).join('/');
  if (relative.startsWith('..') || !fs.existsSync(absolute)) {
    throw new Error(`Broken link in ${where}: "${url}" points to a file that does not exist.`);
  }
  const kind = fs.statSync(absolute).isDirectory() ? 'tree' : 'blob';
  const encoded = relative.split('/').map(encodeURIComponent).join('/');
  node.url = `${options.repoUrl}/${kind}/${options.branch}/${encoded}${suffix}`;
}

function walk(parent, visit) {
  const children = parent.children;
  if (!children) {
    return;
  }
  for (let i = 0; i < children.length; i += 1) {
    if (visit(children[i]) === 'remove') {
      children.splice(i, 1);
      i -= 1;
    } else {
      walk(children[i], visit);
    }
  }
}

export default function remarkRepoMarkdown(options) {
  const settings = {
    ...options,
    pages: new Map(
      options.pages.map((page) => [comparable(path.resolve(options.repoRoot, page)), page]),
    ),
  };
  return (tree, file) => {
    walk(tree, (node) => {
      if (node.type === 'blockquote' && node.children.length > 0) {
        if (isPlaceholder(node)) {
          return 'remove';
        }
        convertAlert(node);
      } else if (node.type === 'link' || node.type === 'definition') {
        rewriteLink(node, file, settings);
      }
      return undefined;
    });
  };
}
