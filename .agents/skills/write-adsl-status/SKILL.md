---
name: write-adsl-status
description: Write the monthly article update on where ADS-L stands, in English then French, German, Italian, Spanish, Swedish, Dutch and Polish, from the forums Hangar follows, the ADS-L working group's news, regulators and makers. Use when asked for an ADS-L status update, an ADS-L news post, or what moved on ADS-L this month.
---

# Write the ADS-L status update

Each update is one article per month, named for the month, that says where the standard, the regulators, the makers and skyBlip stand. The first, `server/content/pages/articles/adsl-status-2026-12.html.erb`, is the model: copy its markup, its table and its sources list.

## Gather

1. Read the month's forum threads with Hangar's MCP server: `list_topics`, then `search_posts` for `ADS-L`, `Issue 3`, `UAT` and the makers' names. The SoftRF_community group is where the people who draft ADS-L answer.
2. Read again, with today's date, each page the previous update cites: EASA's ADS-L and FAQ pages, the Swiss FOCA's FASST-CH pages, and the makers' ADS-L pages (FLARM, PilotAware, SafeSky, Skytraxx, XC Tracer). Note what changed.
3. Read `server/content/pages/easa/ads-l/questions.html.erb` for which questions to EASA were sent and answered, and the releases since the last update.

Keep only facts you can cite. A fact that moved since the last update goes in the update. A fact that did not move stays out, except in the table.

## Write

Name the file `articles/adsl-status-YYYY-MM.html.erb`, with `published_on` and the kicker date on the day you publish. Give the translations these slugs and titles, each title 50 characters at most and each description 155 at most:

| Language | Slug | Title |
|---|---|---|
| English | `articles/adsl-status-YYYY-MM`, the file name | Where ADS-L stands in December 2026 |
| French | `articles/etat-de-l-ads-l-YYYY-MM` | Où en est l'ADS-L en décembre 2026 |
| German | `articles/ads-l-stand-YYYY-MM` | Wo ADS-L im Dezember 2026 steht |
| Spanish | `articles/estado-de-ads-l-YYYY-MM` | El estado de ADS-L en diciembre de 2026 |
| Italian | `articles/stato-di-ads-l-YYYY-MM` | A che punto è ADS-L a dicembre 2026 |
| Swedish | `articles/adsl-status-YYYY-MM` | Var ADS-L står i december 2026 |
| Dutch | `articles/adsl-status-YYYY-MM` | Waar ADS-L staat in december 2026 |
| Polish | `articles/stan-adsl-YYYY-MM` | Gdzie jest ADS-L w grudniu 2026 |

Keep the sections in this order, with these kickers, so a reader can compare one month with the next:

1. **The lede.** The month in three sentences, opening on what moved.
2. **Since the last update.** A link to the previous update and a list of what changed. Leave it out of the first update only.
3. **The question of the month.** Optional. The question pilots asked most on the forums, and the answer. Attribute the question to pilots in general. Never name a pilot who doubts ADS-L.
4. **The standard.** Where the next issue stands: what is drafted, who reviews it and when it is due.
5. **Regulators.** EASA, then each country that moved, such as Switzerland's FASST-CH.
6. **Makers.** The table of what each system does with ADS-L, one row per system pilots fly with today, skyBlip Go last. Update every cell that changed. Add a row for a system that starts sending ADS-L.
7. **skyBlip.** Our registry range, our questions to EASA and their answers, our declaration of conformity and the releases that touch ADS-L.
8. **What it means for you.** What a pilot should do this month.
9. **Sources.** Each page with the date you read it.

Treat every system the same way, whether FLARM, PilotAware, FANET, SafeSky, transponders or open-source devices. Each has users who paid for it, and the update speaks of them as existing users. Explanations that do not change from month to month belong in the December 2026 update, in "UAT and ADS-L" and "Why it takes time". Later updates link there.

## Publish

1. Write the English, show it to François, then translate it, following the register of the other articles in each language.
2. In `server/app/views/shared/_qa_groups.html.erb`, replace the previous update's slug with the new one. Older updates stay reachable from the "Since the last update" links.
3. Run `bin/rails content:sitemap:generate`, fix the article count in `test/integration/content/pages_test.rb` if it changed, then run `bin/ci`.
4. Open a pull request with the `pull-request` skill, from a branch named `content-articles-adsl-status-YYYY-MM`.
