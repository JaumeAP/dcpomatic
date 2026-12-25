---
name: carl-style
description: Carl Hetherington's code style, layout, signature, copyright and pull request rules for DCP-o-matic and libdcp, with a script that formats only the lines of a branch. MANDATORY before writing or changing any C++ in this repository or its worktrees (Plus, standard, beta), before every commit or push of such code, and before opening, closing, reopening, updating or commenting on a pull request of cth103/dcpomatic or cth103/libdcp.
---

# Carl's rules

These are followed strictly, in the Plus as in the pull requests for Carl. If something has to differ, tell the user and ask first. The full text of the rules on both lines, copyright, open pull requests and signature is in the "Rules" of `CLAUDE.md`; this file says how to work with them.

## 1. Before writing

1. Find how Carl does the same thing nearby (`git grep` in `upstream/main` or `upstream/v2.19.x`, never in our own code) and do that: the same helper, the same exception, the same names.
1. Files: `dcp::File`, `dcp::ArrayData` and `dcp::filesystem`, not streams; `dcp::filesystem::fix_long_path()` around the path given to anything they do not wrap. libdcp's `weakly_canonical()` does not resolve links.
1. Errors: `OpenFileError(path, file.open_error(), OpenFileError::READ)`, `ReadFileError(path, errno)` and the others of `src/lib/exceptions.h`.
1. XML: `cxml::Document`.
1. `_()` only around text shown in the windows; command line text is plain English.
1. `boost::filesystem::path` written out, with no `fs` alias at file level.

## 2. Layout

1. Tabs of 8; no limit on the length of a line; no spaces at the end of one.
1. The return type of a function on its own line, then `name(arguments)`, then `{` on its own line; two blank lines between functions.
1. `if (`, `for (auto const& x: list)`, `} else {`, `T const&`, `Foo* x`, `function<void (int)>`.
1. Constructor initialisers one per line, with the comma first: `	: _a(a)` and `	, _b(b)`.
1. `public:` in the first column; `case` level with `switch`.
1. Braces: `f({a, b})` and `vector<int>{1, 2}`, but `= { a, b }`, `return { a }` and `for (auto x: { a, b })`; never `{{`: `{ {a, b} }`.
1. In libdcp, look at the file: older ones have `name (arguments)`, and a change there follows the file.

## 3. Format

Run it on every branch before committing, against the line it is made for:

```
python3 -I /Users/Claude/projects/dcpomatic/.claude/skills/carl-style/scripts/format.py <checkout> <upstream/main | upstream/v2.19.x> [--apply]
```

It uses `carl.clang-format` and touches only the lines that the branch adds. Never run `clang-format` on whole files. Read its diff before committing; build afterwards. It does not check what section 1 says.

## 4. Before every push

1. `git log --format='%an <%ae> %cn <%ce>%n%B' <base>..HEAD`: only the author of `CLAUDE.md`, and no mention of an AI tool, footer, co-author or session link.
1. New files for Carl have the line `Copyright (C) <year> Carl Hetherington <cth@carlh.net>`.
1. The related tests pass on the standard and on the beta (skill `dcpomatic-test`).

## 5. Pull requests at Carl's

Take as little of his time as possible.

1. Nothing that he sees unless it is needed and the user has approved it: no comment, no push to the branch of a pull request open on `cth103/*` (the branches are on the fork), no change of its title or description, no marking it ready, closing or reopening it, and no new pull request there. Few, short comments.
1. Draft while it is being worked on; when finished, mark it ready and say so in a comment. He asked for this on #106.
1. Once it is ready, add no commits unless he asks or there is a real bug. Collect small changes instead of pushing them one by one. This comes before the lines of `CLAUDE.md` that send every change to the Plus and to its pull request: the Plus gets it now, the pull request when these rules allow.
1. Never force-push or rebase a branch whose pull request is open: add commits, or merge. He may have started reading it.
1. Do not close a pull request he may be reading. Before closing one, check his comments, his reviews and his branches (next section). If one was closed while he was studying it, reopen it with one short explanation, unless its content is already merged or in another open pull request.
1. Open no new pull request until he has answered some of the open ones.
1. Before opening a pull request, check that none of our open pull requests on `cth103/dcpomatic` has a comment or review from him that we have not answered. If one has, answer it first (with the user's approval of the text) and only then open the new one.
1. Every pull request to `cth103/dcpomatic` ends with the sentence that assigns the copyright (`CLAUDE.md`).
1. Say only what was really run, and on which line.
1. Explain as simply as possible: short sentences, plain words, the fewest lines that say what changed, what was tested and the result. Do not complicate it with long explanations, extra detail or jargon he does not need. The build report of section 8 is the only exception: it goes last, just before the copyright sentence, as short as its items allow.

## 6. What he is working on

1. His GitHub mirror has only `main` and the version branches. His working branches are on `https://git.carlh.net/git/dcpomatic.git`.
1. He sometimes imports a pull request there under its own branch name and edits it before merging (`atmos-reference-carl` for #60, `video-mxf-decoder-ignore` for #65).
1. That server is slow and drops connections: list with `git ls-remote` in the background, fetch only the branches needed, and never read a failed fetch as "there are no branches". Work that he has not published cannot be seen.

## 7. The Plus

1. A pull request that is open with him belongs in the Plus. When he takes it, it leaves the pending list.

## 8. Build report in every pull request

Every code pull request to `cth103/dcpomatic` or `cth103/libdcp` says, in its description, exactly how it was built and tested. Nothing is approximated: take each value from the tools (`sw_vers`, `xcodebuild -version`, `clang --version`, `date`, the `git rev-parse` of each checkout) when each build and each test run starts and ends. Before every pull request, and before every update of its description, read them again: if the commit or a version has changed since that run, build and test again, or give the values recorded then as those of that run. Never attach a new value to an old result. The status of each build and test run (passed, failed, the counts, the exit line and the name of the log) is taken from the log or the output file of that run when the description is written, never from memory or from an earlier message. Name scripts, logs, folders and the SDK by their last name only (`run-tests.sh`, `MacOSX11.0.sdk`), never with a path of this Mac: those paths name an AI tool, which the signature rule of `CLAUDE.md` forbids.

1. Commit: the full hash of each branch tested, and its base (`upstream/main` `d702ff5b0` or `upstream/v2.19.x` `21fddc102`, as they were when tested).
1. Standard and beta: each line on its own, with the exact environment script (`env.sh` or `env-v2.19.sh`), the build and test commands, and the local date and time (`date`) at which each build and each test run started and ended.
1. Machine: model and chip (`sysctl -n machdep.cpu.brand_string`, `hw.model`), macOS version and build, Xcode version and build, Apple clang version.
1. macOS 11.0 emulation: the SDK, `-arch arm64`, `MACOSX_DEPLOYMENT_TARGET=11.0`, `-mmacosx-version-min=11.0`, `-stdlib=libc++`, and the prefix of the libraries (Carl's `osx-environment`, `arm64/11.0`; for the beta also the overlay `prefix-v2.19`, with FFmpeg 8 and libdcp 1.11.2). State where it differs from cdist's `OSXSingleTarget` flags (the official build, which the cdist configuration `cdist.conf` sets to SDK `11.0`, arm deployment `11.0`).
1. Linux: only if run. Give the runner (GitHub Actions `ubuntu-24.04`, container `ubuntu:24.04`), the run number and the commit. A Docker container on our Mac is not used unless it has been run; say so when it has not.
1. Each of these sections ends with a short summary line of what passed and what did not.
1. Times are written in the description as local time with the time zone, never as an estimate.
1. Verification: list only what was actually run, each with its date and its result: the code reviews (bugs and quality, with their findings and how each was fixed), the sanitizers (AddressSanitizer, UndefinedBehaviorSanitizer, ThreadSanitizer: the build flags and the cases run), and the mutations (the change removed or reverted and the test that then fails). Write "none" for any kind that was not run. Then a short note: the code was verified in these ways, and nothing else.
1. Each new test is shown to fail without the change and to pass with it, on each line, with the result of both runs.
