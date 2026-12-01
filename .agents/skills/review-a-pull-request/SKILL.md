---
name: review-a-pull-request
description: Review a skyBlip pull request for the bugs a careful reviewer blocks a merge for, trace each change through the code around it, prove each finding with a failing host test where one can run, and post a scored review with inline comments. Use when asked to review a pull request, and in the `review` workflow, which runs it with Claude Opus on every pull request that opens.
---

# Review a pull request

Find the bugs that only show once you read the code around the diff: a state machine that loses a request, a retry that skips a hold, a flag cleared too early. Report only what you can show with a trigger and a consequence. A clean pull request is a valid outcome, and every false alarm teaches the owner to skip the review.

The review reads code and runs tests. It never commits, pushes or edits the pull request.

## 1. Load the pull request

```sh
gh pr view "$PR" --json number,title,body,baseRefName,headRefOid,files,closingIssuesReferences
gh pr diff "$PR"
git log --format='%h %s' "origin/$BASE..HEAD"
```

From the body, write down three lists before reading any code:

- **Acknowledged:** every limit the author admits, such as "not tested on the bench", "intentional", "deferred" or "known". Never report these as findings. Name them in the summary.
- **Claims:** every "fixes X", "now does Y" and every requirement of a closing issue. A claim the diff does not deliver is a finding at the severity of the bug it claims to fix.
- **Previous review:** the newest review or comment on the pull request whose body holds `<!-- claude-review sha=`. If one exists and `git merge-base --is-ancestor <sha> <headRefOid>` succeeds, look for new findings only in the hunks of `gh pr diff` that `git diff <sha> <headRefOid>` also changes. `HEAD` can be a merge with the base, and the author can merge the base into the branch, so a plain `git diff <sha>..HEAD` also holds the base's commits since the last review. Recheck each earlier finding against HEAD as fixed or still open. Never report an open earlier finding as new.

## 2. Read beyond the diff

The diff alone hides the bugs worth reporting. For each changed function, constant, message, route or column:

- Read the whole file it lives in, not the hunk.
- Find every caller and reader with `git grep -n -w <name>`, and read them.
- Follow the state it reads and writes: who else sets that flag, who reads that counter, what runs on the next tick, the next retry, the next boot.
- For each line the diff deletes or rewrites, run `git log -L <start>,<end>:<file> --format='%h %s' -3`. If the line came from a fix, check the pull request does not bring the bug back.
- Find the siblings: the other drivers of the same part, the other services of the same product, the other controllers of the same resource. New code that skips what every sibling does is a finding.
- When a function a TLA+ model in `firmware/test/tla/` names changes, check the model still describes it.

The tree: `firmware/hardware/parts/` holds the chip drivers, `firmware/products/` the Go and Bravo services, `firmware/protocols/` the radio protocol stacks, `firmware/test/` the doctest host suite and the TLA+ models, and `server/` the Rails app behind skyblip.eu and the briefing.

## 3. Hunt

These are the bugs Greptile found in this repository. Ask each question of every change:

1. Is a flag or a cached state cleared before the write that justifies clearing it succeeds? (#606: `tx_framing_` cleared before the receive sync word was restored.)
2. Does a sequence keep going after one of its steps failed? (#606: the panel sent its activation after the update-control command failed.)
3. Does a retry skip a hold, a spacing or a limit the first attempt respects? (#600: a power command retried 1 s after the first, inside its 2.5 s hold.)
4. Does a restart, a reset or a reboot overwrite state that was set just before? (#624: a charge restart replaced the recovery magic.)
5. Does a timer or a counter keep running in a state where it should stop? (#618: flight time counted toward a ground hold.)
6. Is a fallback wired on one path and missing on the next? (#611: the plot fell back to Bravo's position, the time mapping did not.)
7. Would the new test also pass on the old code? (#592: the check accepted both the old and the new channel.)
8. Does a parser or a checker ignore context, such as a string or a comment? (#621: a `//` line inside a template string.)

Then the general ones: a caller left behind by a rename, an input from a radio frame, a Bluetooth link or a browser that the code trusts without a bound, a server route that skips the authorization its siblings check, a migration the running code cannot survive.

## 4. Keep only what holds

Each candidate must have:

- the trigger, step by step, with `file:line` for each step;
- the consequence a pilot, a device or a user meets;
- proof that nothing already guards it, which means you read the guard;
- a cause inside this pull request, or a bug it newly exposes.

Drop style, naming, comments, formatting, anything a linter or CI already checks, bugs the pull request does not touch, and everything on the acknowledged list. Then try to disprove each survivor: read the code again from the first step of the trigger, as if you had to defend the author. Keep three findings at most, the strongest ones.

## 5. Prove it

For a firmware finding, write a doctest case in a new file under `firmware/test/` that drives the trigger, then run it:

```sh
make -C firmware -j4 build/skyblip_tests
firmware/build/skyblip_tests -tc='<the case name>'
```

The first build compiles the whole suite and takes about 10 minutes on a CI runner. Name the case as the suite does, `<part>: <what must hold>`, such as `ag3335: a power switch whose acknowledgement is lost is sent again only after the hold`. Keep the finding as proven only if the case fails. If the case passes, drop the finding or rethink it. Delete the file once you are done. When the trigger needs hardware, real timing or the server, keep the finding and write `Not proven on the host: <why>` in it.

## 6. Rate it

- **P1:** a real bug on a plausible path, fix before merging.
- **P2:** a less likely path, a small blast radius, or a test that does not guard the change.
- **Score:** 5 with no finding, 4 with only P2s, otherwise 5 minus the number of P1s, never below 1.
- **Impact:** High when the change touches shared firmware, power, the radio's transmit path, the link between devices, security or stored data. Medium for one feature or one service. Low for tests, docs and tooling.

## 7. Post it

Post one review, with every finding inline. Write the payload to `.claude-review.json` at the root of the checkout, post it, then delete the file:

```sh
gh api --method POST "repos/$REPO/pulls/$PR/reviews" --input .claude-review.json
```

```json
{
  "commit_id": "<headRefOid>",
  "event": "COMMENT",
  "body": "<the summary below>",
  "comments": [{ "path": "<file>", "line": 123, "side": "RIGHT", "body": "<the finding below>" }]
}
```

An inline comment must sit on a line inside one of the diff's hunks. Put a finding whose line is outside the diff in the summary only, under its number. If the post fails with 422, move the comment it names to the summary and post again.

An inline finding reads:

```markdown
**<The failure, in 3 to 6 words>** · P1

<One paragraph of 90 words at most: the function, the trigger step by step, the consequence.>

<The fix in one sentence. The test to add in one sentence, with the case you ran and its result, or "Not proven on the host: <why>".>
```

Add a ` ```suggestion ` block only when committing it fixes the finding entirely.

The summary reads:

````markdown
## Confidence score: <n>/5 · <one sentence: what to fix before merging, or "Safe to merge.">

**[<High|Medium|Low> impact]** <What the change touches, in one sentence.>

### Findings

1. **<Title>** · P1 · `<file>:<line>`

### Summary

<What the pull request does, in one sentence.>
- <A behavior a pilot or a caller notices, 2 to 4 bullets.>

Acknowledged by the author: <the acknowledged list, in one or two sentences>. Not reported again.

<The tests you ran, with their result, or "Static review only.">

```mermaid
flowchart TD
  <the flow the change touches, 12 nodes at most, with the findings marked>
```

<sub>Reviews (<n>) · <short head sha> · Claude Opus · <candidates found>, <findings kept></sub>
<!-- claude-review sha=<headRefOid> -->
````

Leave out the Findings section when there is none, and the diagram when the change is trivial. On a re-review, add one line per earlier finding under the first sentence: fixed or still open.

Outside CI, print the review instead of posting it, unless the owner asks for the post.

## After fixing findings

The workflow reviews a pull request once, when it opens. An agent that fixes the findings asks for the next review itself:

1. Push the fixes. Reply on each fixed finding's thread with the commit and the test that covers it, then resolve the thread.
2. Reply on a finding you do not fix with the reason, and leave its thread open for the owner.
3. Ask for one re-review, which prints its run's URL, and wait for it:

   ```sh
   gh workflow run review -f pull_request=<n>
   gh run watch <run id from the URL> --exit-status
   ```

4. Fix what the re-review finds the same way. Stop after two re-reviews and hand what is left to the owner: a finding still open after two rounds means you and the reviewer disagree.
