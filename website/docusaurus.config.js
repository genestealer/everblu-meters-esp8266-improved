// @ts-check
// Docusaurus configuration for the documentation website.
// Build: npm ci, then npm run build (see README.md in this folder).

import path from 'node:path';
import {fileURLToPath} from 'node:url';
import {themes as prismThemes} from 'prism-react-renderer';
import sitePages from './site-pages.js';
import remarkRepoMarkdown from './plugins/remark-repo-markdown.js';
import scopeDocsLoader from './plugins/scope-docs-loader.js';
import {processReleasePosts} from './plugins/release-blog.js';

const siteDir = path.dirname(fileURLToPath(import.meta.url));
const repoRoot = path.resolve(siteDir, '..');
const repoUrl = 'https://github.com/genestealer/everblu-meters-esp8266-improved';
const baseUrl = '/everblu-meters-esp8266-improved/';

// Links to repository files that are not on the site go to the released code.
const linkSettings = {repoRoot, repoUrl, branch: 'main', pages: sitePages};
const docsRemarkPlugins = [[remarkRepoMarkdown, linkSettings]];
const blogRemarkPlugins = [[remarkRepoMarkdown, {...linkSettings, linkPagesByRoute: true}]];

// After either Get Started guide, "Next" leads on to the wake hours rather
// than to the other build's guide, which is next in the sidebar.
const pageSettings = {
  'docs/getting-started/esphome.md': {pagination_next: 'docs/getting-started/wake-hours'},
  'docs/getting-started/mqtt.md': {pagination_next: 'docs/getting-started/wake-hours'},
};

/** @type {import('@docusaurus/types').Config} */
const config = {
  title: 'EverBlu Cyble meter reader',
  tagline:
    'Read your Itron EverBlu Cyble water or gas meter by radio and see the readings in Home Assistant.',
  favicon: 'img/logo.svg',

  url: 'https://genestealer.github.io',
  baseUrl,
  organizationName: 'genestealer',
  projectName: 'everblu-meters-esp8266-improved',
  trailingSlash: false,

  onBrokenLinks: 'throw',
  onBrokenAnchors: 'throw',
  onDuplicateRoutes: 'throw',

  markdown: {
    // .md files are read as CommonMark, as GitHub does, so the pages need no
    // MDX escaping and HTML comments and <details> blocks keep working.
    format: 'detect',
    // Page settings that would otherwise need front matter, which GitHub shows
    // as a table at the top of the page.
    parseFrontMatter: async (params) => {
      const result = await params.defaultParseFrontMatter(params);
      const page = path.relative(repoRoot, params.filePath).split(path.sep).join('/');
      Object.assign(result.frontMatter, pageSettings[page]);
      return result;
    },
    hooks: {
      onBrokenMarkdownLinks: 'throw',
      onBrokenMarkdownImages: 'throw',
    },
  },

  i18n: {
    defaultLocale: 'en-GB',
    locales: ['en-GB'],
  },

  future: {
    // No Git lookups: blog dates come from CHANGELOG.md (plugins/release-blog.js)
    // and the pages show no "last updated" date.
    experimental_vcs: 'disabled',
  },

  presets: [
    [
      'classic',
      /** @type {import('@docusaurus/preset-classic').Options} */
      ({
        docs: {
          // The pages stay where they are in the repository: see site-pages.js.
          path: '..',
          include: sitePages,
          routeBasePath: '/',
          sidebarPath: './sidebars.js',
          editUrl: ({docPath}) => `${repoUrl}/edit/develop/${docPath}`,
          beforeDefaultRemarkPlugins: docsRemarkPlugins,
        },
        blog: {
          path: '../release_notes',
          include: ['RELEASE_NOTES_v*.md'],
          routeBasePath: 'blog',
          blogTitle: 'Releases',
          blogDescription: 'What changed in each version of the meter reader.',
          blogSidebarTitle: 'All releases',
          blogSidebarCount: 'ALL',
          postsPerPage: 'ALL',
          blogListComponent: '@site/src/components/ReleaseList',
          showReadingTime: false,
          onUntruncatedBlogPosts: 'ignore',
          onInlineAuthors: 'ignore',
          processBlogPosts: processReleasePosts({
            changelogPath: path.join(repoRoot, 'CHANGELOG.md'),
            releaseNotesDir: path.join(repoRoot, 'release_notes'),
            blogBaseUrl: `${baseUrl}blog`,
          }),
          feedOptions: {
            type: ['rss', 'atom'],
            title: 'EverBlu Cyble meter reader releases',
            copyright: 'MIT licence, see LICENSE.md in the repository',
          },
          beforeDefaultRemarkPlugins: blogRemarkPlugins,
        },
        theme: {
          customCss: './src/css/custom.css',
        },
      }),
    ],
  ],

  plugins: [
    [
      scopeDocsLoader,
      {docsRoot: repoRoot, exclude: [path.join(repoRoot, 'release_notes')]},
    ],
  ],

  themes: [
    [
      '@easyops-cn/docusaurus-search-local',
      /** @type {import('@easyops-cn/docusaurus-search-local').PluginOptions} */
      ({
        // The search index is built into the site: no outside service.
        hashed: true,
        language: ['en'],
        docsRouteBasePath: '/',
        docsDir: ['../docs', '../ESPHOME'],
        blogDir: ['../release_notes'],
        indexBlog: true,
        indexPages: false,
        explicitSearchResultPath: true,
      }),
    ],
  ],

  themeConfig:
    /** @type {import('@docusaurus/preset-classic').ThemeConfig} */
    ({
      colorMode: {
        respectPrefersColorScheme: true,
      },
      docs: {
        sidebar: {
          hideable: true,
        },
      },
      navbar: {
        title: 'EverBlu meter reader',
        logo: {
          alt: 'EverBlu meter reader logo',
          src: 'img/logo.svg',
        },
        items: [
          {to: '/docs/getting-started/esphome', label: 'Get started', position: 'left'},
          {type: 'docSidebar', sidebarId: 'guide', label: 'Docs', position: 'left'},
          {to: '/docs/getting-started/faq', label: 'FAQ', position: 'left'},
          {to: '/blog', label: 'Blog', position: 'left'},
          {href: repoUrl, label: 'GitHub', position: 'right'},
        ],
      },
      footer: {
        style: 'dark',
        links: [
          {
            title: 'Get started',
            items: [
              {label: 'Will it work with my meter?', to: '/docs/getting-started/meters'},
              {label: 'Get started with ESPHome', to: '/docs/getting-started/esphome'},
              {label: 'Get started with MQTT', to: '/docs/getting-started/mqtt'},
            ],
          },
          {
            title: 'Help',
            items: [
              {label: 'FAQ', to: '/docs/getting-started/faq'},
              {label: 'Troubleshooting', to: '/docs/TROUBLESHOOTING'},
              {label: 'Questions (Discussions)', href: `${repoUrl}/discussions`},
              {label: 'Report a bug (Issues)', href: `${repoUrl}/issues`},
            ],
          },
          {
            title: 'More',
            items: [
              {label: 'Blog', to: '/blog'},
              {label: 'Changelog', href: `${repoUrl}/blob/main/CHANGELOG.md`},
              {label: 'Source code on GitHub', href: repoUrl},
            ],
          },
        ],
        copyright: `MIT licence for this project's own code: see <a href="${repoUrl}/blob/main/LICENSE.md">LICENSE.md</a> and <a href="${repoUrl}/blob/main/THIRD_PARTY_NOTICES.md">THIRD_PARTY_NOTICES.md</a>. Built with Docusaurus.`,
      },
      prism: {
        theme: prismThemes.github,
        darkTheme: prismThemes.dracula,
        additionalLanguages: ['bash', 'powershell', 'yaml', 'ini', 'cpp'],
      },
    }),
};

export default config;
