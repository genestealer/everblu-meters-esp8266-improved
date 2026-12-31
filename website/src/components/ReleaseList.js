// The blog's front page: a list of releases with their dates and summaries,
// instead of the default page that shows every post in full.

import React from 'react';
import Link from '@docusaurus/Link';
import BlogLayout from '@theme/BlogLayout';
import {PageMetadata} from '@docusaurus/theme-common';

const dateFormat = new Intl.DateTimeFormat('en-GB', {
  day: 'numeric',
  month: 'long',
  year: 'numeric',
  timeZone: 'UTC',
});

export default function ReleaseList({metadata, items, sidebar}) {
  return (
    <>
      <PageMetadata title={metadata.blogTitle} description={metadata.blogDescription} />
      <BlogLayout sidebar={sidebar}>
        <h1>{metadata.blogTitle}</h1>
        <p>{metadata.blogDescription}</p>
        <ul className="release-list">
          {items.map(({content}) => {
            const post = content.metadata;
            return (
              <li key={post.permalink}>
                <h2>
                  <Link to={post.permalink}>{post.title}</Link>
                </h2>
                <time dateTime={post.date}>{dateFormat.format(new Date(post.date))}</time>
                <p>{post.description}</p>
              </li>
            );
          })}
        </ul>
      </BlogLayout>
    </>
  );
}
