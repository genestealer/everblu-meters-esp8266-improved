// The docs plugin reads pages from the repository root (see site-pages.js), so
// its Markdown loader rule covers every .md file in the repository, including
// release_notes/, which the blog plugin reads. Webpack would run both loaders
// on the release notes and fail. This plugin keeps the docs loader out of the
// folders given in `exclude`.

import path from 'node:path';

export default function scopeDocsLoader(context, {docsRoot, exclude}) {
  const docsRootDir = path.resolve(docsRoot) + path.sep;
  const excluded = exclude.map((dir) => path.resolve(dir) + path.sep);
  return {
    name: 'scope-docs-loader',
    configureWebpack(config) {
      const rules = config.module.rules.filter(
        (rule) => Array.isArray(rule.include) && rule.include.includes(docsRootDir),
      );
      if (rules.length !== 1) {
        throw new Error(`scope-docs-loader: expected one docs loader rule, found ${rules.length}.`);
      }
      rules[0].exclude = excluded;
      return {};
    },
  };
}
