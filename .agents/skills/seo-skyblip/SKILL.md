---
name: seo-skyblip
description: Measure and improve skyblip.eu organic search (SEO) and generative search (GEO) visibility across en, fr, de, it, es, nl, sv and pl using Google Search Console (gogcli), Bing Webmaster Tools (Search Performance, AI Performance and Recommendations), skyBlip analytics and Semrush, turn findings into small verified PRs, and check after 14 to 28 days that clicks, impressions, rankings or AI citations moved. Use for the weekly SEO/GEO review or when asked to audit search rankings, queries, AI citations, grounding queries, sitemaps or metadata.
---

# SEO and GEO for skyBlip

skyblip.eu publishes eight locales (`en`, `fr`, `de`, `it`, `es`, `nl`, `sv`, `pl`) from `server/content/pages/`. Every page must pass `PublishedPageAssertions` (`<title>` at most 60 characters including `skyBlip`, `<meta name="description">` at most 155 characters, valid `og:image`, canonical, hreflang, `/.well-known/ard.json` link, JSON-LD `WebPage` node and non-generic link text) and stay in sync with `server/public/sitemap.xml`, `server/public/sitemap.xml.gz`, `server/public/robots.txt`, localized `/llms.txt` and `/llms-full.txt`.

## Read the numbers

Read Google Search Console first because it covers all countries (France, Germany, Belgium, Switzerland, Italy, Spain, Netherlands, Sweden, Poland, UK) via CLI with no quota cost. Follow with Bing Webmaster Tools for Bing-indexed search engines (Bing, DuckDuckGo, Qwant, Ecosia) and first-party GEO metrics (Copilot and partner AI citations), then skyBlip analytics and Semrush.

### 1. Google Search Console via `gogcli`

Always pass `-a fcatuhe@gmail.com --client personal --readonly --no-input --plain` (or `--json`). Property URL: `sc-domain:skyblip.eu`. Replace `FROM` and `TO` with ISO dates (`YYYY-MM-DD`) covering the last 28 days and the 28 days before that for comparisons. When tallying non-brand totals, also exclude brand typos such as `skyblib` and `sky blib`.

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

### 2. Bing Webmaster Tools (SEO and GEO) via `agent-browser`

Bing Webmaster Tools covers Bing plus Bing-backed search engines (DuckDuckGo, Qwant, Ecosia) and is the only search console with first-party GEO reporting. Microsoft does not expose AI Performance in its public REST API, so read Bing Webmaster Tools through `agent-browser` on the shared logged-in profile (`~/.agents/skills/agent-browser/SKILL.md`), using your own pinned tab and closing it when done. Always pass `?siteUrl=https://skyblip.eu/` because Bing Webmaster Tools defaults to another verified site (`patoumatic.fr`) when opened without `siteUrl`:

```bash
CDP=$(~/.agents/skills/agent-browser/cdp.sh)
agent-browser --session seo-bing --cdp "$CDP" --pin-tab open "https://www.bing.com/webmasters/aiperformance?siteUrl=https://skyblip.eu/"
# Read reports with snapshot / get text, then always close your tab:
~/.agents/skills/agent-browser/leave.sh seo-bing
```

Inspect these verified URLs in read-only mode:

- **AI Performance (GEO):** `https://www.bing.com/webmasters/aiperformance?siteUrl=https://skyblip.eu/`. Read Total Citations, Avg. Cited Pages and the daily trend, then check both tabs (`Grounding Queries` and `Pages`). At low volume `Grounding Queries` can show `No data available` while `Pages` still lists cited URLs.
- **Search Performance:** `https://www.bing.com/webmasters/searchperf?siteUrl=https://skyblip.eu/`. Read Total Clicks, Total Impressions, Avg. CTR and the `Keywords`, `Pages`, `Device` and `Country` tabs.
- **Recommendations (SEO/GEO reports):** `https://www.bing.com/webmasters/seoreports?siteUrl=https://skyblip.eu/`. Check crawl, metadata, IndexNow and linking issues. Ignore `NOINDEX` notices on `/briefing*`, `/et-voila` and `/llms*.txt`, which are intentionally `noindex`.
- **Sitemaps:** `https://www.bing.com/webmasters/sitemaps?siteUrl=https://skyblip.eu/`. Verify `sitemap.xml` and `sitemap.xml.gz` show `Success` with 0 errors and current URL counts.
- **Backlinks:** `https://www.bing.com/webmasters/backlinks?siteUrl=https://skyblip.eu/`. Check `Domains`, `Pages` and `Anchor texts` for authority gaps and outreach leads (report only).
- **Site Scan:** `https://www.bing.com/webmasters/sitescan?siteUrl=https://skyblip.eu/`. Review the latest scan if one has been run (do not start a new scan unless François asks).

If `BING_WEBMASTER_API_KEY` is configured in the environment, you can supplement traditional SEO pulls with read-only GET calls to `https://ssl.bing.com/webmaster/api.svc/json/<Method>?siteUrl=https://skyblip.eu/&apikey=$BING_WEBMASTER_API_KEY` (`GetQueryStats`, `GetPageStats`, `GetRankAndTrafficStats`, `GetCrawlStats`, `GetLinkCounts`). Filter the rolling buckets client-side and still use `agent-browser` for AI Performance and Recommendations.

If `https://www.bing.com/webmasters` redirects to `/webmasters/about` (signed out) or a CAPTCHA appears, note it in the report and continue with Google Search Console, skyBlip MCP and Semrush. Never sign in or bypass a CAPTCHA.

### 3. Site search and referral analytics via skyBlip MCP

Call `get_analytics` on the `skyblip` MCP server with `channel: "search"` for `days: 7` and `days: 30` (default `non_user` segment), `channel: "referral"` for `days: 30`, overall `get_analytics` (`days: 30`) and `list_outbound_clicks` (`days: 30`). Check search entry pages with high bounce rate or short duration, Bing-backed search referrers (`www.bing.com`, `duckduckgo.com`, `www.qwant.com`, `www.ecosia.org`), AI referrers (`chatgpt.com`, `perplexity.ai`, `copilot.microsoft.com`, `claude.ai`) and which countries reach `/buy` or `/briefing`.

### 4. Semrush via `agent-browser` (optional, free plan)

Use `agent-browser` on the shared logged-in profile (a fresh `--session` with `--pin-tab`, closed with `leave.sh`) to inspect the `skyblip.eu` project (`32259898`) without exhausting the 10 requests/day free plan:

- **Position Tracking (0 quota):** `https://www.semrush.com/tracking/overview/32259898_6016029.html?domain_1=skyblip.eu` (`Germany (Google) - German`, 10 tracked keywords, 20 competitors).
- **Site Audit (0 quota):** `https://www.semrush.com/siteaudit/campaign/32259898/review/issues` (check `Errors`, `Warnings`, `Notices` and the `AI Search` tab).
- **At most 3 analytics requests per weekly run:** use Keyword Magic Tool or competitor Organic Rankings only to validate a concrete topic or country (`DE`, `FR`, `BE`, `IT`, `NL`, `SE`, `PL`). Leave the rest of the daily quota untouched.
- If Semrush is logged out or a CAPTCHA appears, note it in the report and continue with Search Console, Bing Webmaster Tools and `skyblip` MCP data. Never log in or bypass a CAPTCHA.

## Look for, in this order

1. **Indexing and crawl regressions.** Sitemap errors in `gog gsc sitemaps list` or Bing `sitemaps`, unindexed priority pages in `gog gsc inspect`, Bing `seoreports` or `sitescan` errors, or new Semrush Site Audit errors (broken links, duplicate titles, missing canonicals or hreflang). Ignore Semrush's `Robots.txt file has format errors` on `Content-Signal`, Propshaft unminified JS/CSS notices and Bing's `NOINDEX` warning on `/briefing*`, `/et-voila` and `/llms*.txt`.
2. **Striking-distance non-brand queries (positions 4 to 20).** Queries in Google Search Console, Bing Search Performance or Semrush Position Tracking with impressions where a localized page ranks on page 1 or 2 (`ads-l`, `flarm`, `powerflarm`, `skydemon`, `sdvfr`, `easyvfr`, `xcsoar`, `ads-b`, `lilygo t-echo`). Improve the matching page's `<title>`, `<h1>`, description or opening answer, or strengthen internal links from high-traffic pages (`/`, `/de`, `/fr`, `/go`).
3. **GEO citations and grounding-query gaps.** In Bing Webmaster Tools AI Performance (`Pages` and `Grounding Queries`), look for locales or key technical hubs (`/ads-l`, `/bravo`, `/tango`, `/compare`, `/navigation-apps`, pilot guides) with zero citations, grounding queries citing the wrong locale, dropping citations or cited pages whose opening paragraph buries the direct factual answer. Keep opening answers concise and verifiable, and keep `/llms.txt`, `/llms-full.txt`, `/.well-known/ard.json`, `robots.txt` (`Content-Signal`) and JSON-LD `@graph` accurate when content changes.
4. **Wrong-language ranking.** A French, German, Italian, Spanish, Dutch, Swedish or Polish query matching an English URL in Google, Bing, Semrush Position Tracking or AI Performance when a localized page exists or is missing. Fix internal links, hreflang or translate the missing hub page.
5. **High impressions with low CTR or high search bounce rate.** Pages ranking in the top 10 with low CTR in Google or Bing Search Performance, or search entry pages left within seconds in `get_analytics`. Make the title and description match the pilot's intent without keyword stuffing.
6. **Internal linking and structured data.** Pages with strong traffic (`/`, `/de`, `/fr`, `/go`, `/try`, `/install`) that do not link clearly to high-intent non-brand pages (`/compare`, `/navigation-apps`, `/ads-l`, `/bravo`, `/buy`, pilot guides), or FAQ/Product schema opportunities.
7. **Authority and backlink gaps (report only).** When a topic is blocked by low domain authority rather than on-page copy (confirmed in Bing Backlinks or Semrush), list concrete outreach opportunities (navigation-app compatibility lists, aviation clubs, federations, forums) in the report for François.

## Turn a finding into a change

Write down the baseline metric (query or grounding query, page, country, impressions, clicks, position, AI citations or search bounce rate over 28 days), the hypothesis, the change across the relevant locales and the metric expected to move.

Make the smallest clean change in its own worktree, update `updated_on` on edited pages, regenerate the sitemap (`bin/rails content:sitemap:generate`) and run `bin/ci` from `server/` under `flock -o /tmp/skyblip-ci.lock`. Include a `Measure:` line in the PR body naming the exact Google Search Console query, Bing query or AI Performance page/grounding query, page or Position Tracking keyword to check 14 to 28 days after deploy.

## Check it after the deploy

Wait **14 to 28 days** after an `auto-seo` PR merges to `main` before judging it. Compare the 14-day or 28-day window after deploy against the same window before deploy in `gog gsc query`, Bing Webmaster Tools (`searchperf` and `aiperformance`) and Semrush Position Tracking if tracked. Post the before/after numbers on the PR. If clicks, impressions, position or AI citations dropped or failed to move, say so plainly and propose the next hypothesis or revert.

## Never

- Never edit the same page's `<title>` or `<h1>` twice within 28 days. Let search engines re-crawl and settle before changing it again.
- Never change a published URL slug without adding a 301 redirect in `server/config/routes.rb`.
- Never stuff keywords, invent claims the hardware or firmware does not support, or make a title exceed 60 characters or a description exceed 155 characters.
- Never submit sitemaps, request indexing, start Site Scans or mutate Google Search Console (`--readonly` only) or Bing Webmaster Tools state unless François asks.
- Never log into Bing Webmaster Tools or Semrush yourself, ask for credentials or bypass a CAPTCHA. Always close your `agent-browser` tab with `~/.agents/skills/agent-browser/leave.sh <session>`.
- Never auto-post comments, forum threads or outreach emails on external sites.
- Never include a visitor token, city, region or pilot personal data in a PR, issue or report.
