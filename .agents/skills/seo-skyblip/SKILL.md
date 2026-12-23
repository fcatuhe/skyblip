---
name: seo-skyblip
description: Measure and improve skyblip.eu organic search visibility across en, fr, de, it, es, nl, sv and pl using Google Search Console (gogcli), skyBlip analytics and Semrush, turn findings into small verified PRs, and check after 14 to 28 days that clicks, impressions or rankings moved. Use for the weekly SEO review or when asked to audit search rankings, queries, sitemaps or metadata.
---

# SEO for skyBlip

skyblip.eu publishes eight locales (`en`, `fr`, `de`, `it`, `es`, `nl`, `sv`, `pl`) from `server/content/pages/`. Every page must pass `PublishedPageAssertions` (`<title>` at most 60 characters including `skyBlip`, `<meta name="description">` at most 155 characters, valid `og:image`, canonical, hreflang and non-generic link text) and stay in sync with `server/public/sitemap.xml` and `server/public/sitemap.xml.gz`.

## Read the numbers

Read Google Search Console first. It covers all countries (France, Germany, Belgium, Switzerland, Italy, Spain, Netherlands, Sweden, Poland, UK) with real queries, clicks, impressions, CTR and average position, and costs no Semrush quota.

### 1. Google Search Console via `gogcli`

Always pass `-a fcatuhe@gmail.com --client personal --readonly --no-input --plain` (or `--json`). Property URL: `sc-domain:skyblip.eu`. Replace `FROM` and `TO` with ISO dates (`YYYY-MM-DD`) covering the last 28 days and the 28 days before that for comparisons.

```bash
# Non-brand queries with pages and countries
gog gsc query sc-domain:skyblip.eu -a fcatuhe@gmail.com --client personal --readonly --no-input --plain \
  --from FROM --to TO --dimensions QUERY,PAGE,COUNTRY --filter "query:notContains:blip" --max 200

# Country totals (France, Germany, Belgium, Switzerland, Italy, Spain, Netherlands, Sweden, Poland)
gog gsc query sc-domain:skyblip.eu -a fcatuhe@gmail.com --client personal --readonly --no-input --plain \
  --from FROM --to TO --dimensions COUNTRY --max 50

# Top pages across all queries
gog gsc query sc-domain:skyblip.eu -a fcatuhe@gmail.com --client personal --readonly --no-input --plain \
  --from FROM --to TO --dimensions PAGE --max 100

# Sitemap status and errors
gog gsc sitemaps list sc-domain:skyblip.eu -a fcatuhe@gmail.com --client personal --readonly --no-input --plain

# Index inspection for a key or newly added URL
gog gsc inspect sc-domain:skyblip.eu https://skyblip.eu/de/ads-l -a fcatuhe@gmail.com --client personal --readonly --no-input --plain
```

### 2. Site search analytics via skyBlip MCP

Call `get_analytics` on the `skyblip` MCP server with `channel: "search"` for `days: 7` and `days: 30` (default `non_user` segment), and compare against overall `get_analytics` (`days: 30`) and `list_outbound_clicks` (`days: 30`). Look at search entry pages with high bounce rate or short duration, and which countries reach `/buy` or `/briefing`.

### 3. Semrush via Paseo browser (optional, free plan)

When a Paseo browser host is connected and logged into Semrush, inspect the `skyblip.eu` project without exhausting the 10 requests/day free plan:

- **0 quota:** Position Tracking (`Germany (Google) - German`, 10 tracked keywords, 20 competitors) and Site Audit (crawl errors, broken links, canonical/hreflang issues).
- **At most 3 analytics requests per weekly run:** use Keyword Magic Tool or competitor Organic Rankings only to validate a concrete topic or country (`DE`, `FR`, `BE`, `IT`). Leave the rest of the daily quota untouched.
- If the browser host is offline, Semrush is logged out, or a CAPTCHA appears, note it in the report and continue with Search Console and `skyblip` MCP data. Never log in or bypass a CAPTCHA.

## Look for, in this order

1. **Indexing and crawl regressions.** Sitemap errors in `gog gsc sitemaps list`, unindexed priority pages in `gog gsc inspect`, or new Site Audit errors (broken internal links, duplicate titles, missing canonicals or hreflang). Ignore Semrush's `Invalid robots.txt format` warning on `Content-Signal` and Propshaft unminified JS/CSS notices.
2. **Striking-distance non-brand queries (positions 4 to 20).** Queries in Search Console with impressions where a localized page ranks on page 1 or 2 (`ads-l`, `flarm`, `powerflarm`, `skydemon`, `sdvfr`, `easyvfr`, `xcsoar`, `ads-b`, `lilygo t-echo`). Improve the matching page's `<title>`, `<h1>`, description, or opening answer, or strengthen internal links from high-traffic pages (`/`, `/de`, `/fr`, `/go`).
3. **Wrong-language ranking.** A French, German, Italian, Spanish, Dutch, Swedish or Polish query matching an English URL when a localized page exists or is missing. Fix internal links, hreflang, or translate the missing hub page.
4. **High impressions with low CTR or high search bounce rate.** Pages ranking in the top 10 with low CTR in Search Console, or search entry pages left within seconds in `get_analytics`. Make the title and description match the pilot's intent without keyword stuffing.
5. **Internal linking and structured data.** Pages with strong traffic (`/`, `/de`, `/fr`, `/go`, `/try`) that do not link clearly to high-intent non-brand pages (`/compare`, `/navigation-apps`, `/ads-l`, `/bravo`, `/buy`), or FAQ/Product schema opportunities.
6. **Authority and backlink gaps (report only).** When a topic is blocked by low domain authority rather than on-page copy, list concrete outreach opportunities (navigation-app compatibility lists, aviation clubs, federations, forums) in the report for François.

## Turn a finding into a change

Write down: the baseline metric (query/page, country, impressions, clicks, position or search bounce rate over 28 days), the hypothesis, the change across the relevant locales, and the metric expected to move.

Make the smallest clean change in its own worktree, update `updated_on` on edited pages, regenerate the sitemap (`bin/rails content:sitemap:generate`), and run `bin/ci` from `server/` under `flock -o /tmp/skyblip-ci.lock`. Include a `Measure:` line in the PR body naming the exact Search Console query, page, or Position Tracking keyword to check 14 to 28 days after deploy.

## Check it after the deploy

Wait **14 to 28 days** after an `auto-seo` PR merges to `main` before judging it. Compare the 14-day or 28-day window after deploy against the same window before deploy in `gog gsc query` (and Semrush Position Tracking if tracked). Post the before/after numbers on the PR. If clicks, impressions, or position dropped or failed to move, say so plainly and propose the next hypothesis or revert.

## Never

- Never edit the same page's `<title>` or `<h1>` twice within 28 days. Let Google re-crawl and settle before changing it again.
- Never change a published URL slug without adding a 301 redirect in `server/config/routes.rb`.
- Never stuff keywords, invent claims the hardware or firmware does not support, or make a title exceed 60 characters or a description exceed 155 characters.
- Never submit sitemaps or mutate Google Search Console state (`--readonly` only) unless François asks.
- Never auto-post comments, forum threads, or outreach emails on external sites.
- Never include a visitor token, city, region, or pilot personal data in a PR, issue, or report.
