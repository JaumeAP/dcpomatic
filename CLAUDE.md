# Building DCP-o-matic on this Mac

This file holds what every session needs. Read `.claude/build-history.md` only before one of these: remaking a prefix, an overlay or the Plus bundle; working on a pull request open at Carl's or its port; changing or using the KDM CLI commands; a test that fails for no clear reason; or needing the date, commit or result behind a rule here.

## Layout

`$C` is `/Users/Claude/Documents/Claude/dcpomatic-carl` and `$S` is `/Users/Claude/Documents/Claude/dcpomatic-std`.

| Line | Source | Environment | Build folder | `test/data` |
| --- | --- | --- | --- | --- |
| Plus: the fork's `main`, based on the beta | worktree `$C/plus-on-beta` | `$C/env-plus-beta.sh` | `$C/plus-on-beta-build` | `6ba2f21` |
| Beta: `upstream/v2.19.x`, Carl's active line | worktree `$C/check` (scratch, used by `check-pr`) | `$C/env-v2.19.sh` | `$C/check-build` | `6ba2f21` |
| Standard: `upstream/main`, copied literally as `origin/carl` | worktree `$S/carl` | `$C/env.sh` | `$S/carl-build` | `3ca0f15` |

1. If the build folder does not exist, configure first. Check `git log -1` in the worktree before building: it may be on another branch or commit. `check-pr` resets `$C/check` with `--hard`: keep no work there.
1. `env-plus.sh` builds only the old Plus on `upstream/main` (`ca72e35ea`), kept as history.
1. Libraries: the prefix `/Users/Claude/osx-environment/arm64/11.0` (Carl's `osx-environment`) and the SDK `/Users/Claude/SDK/MacOSX11.0.sdk`. The beta adds the overlay `$C/prefix-v2.19` (FFmpeg 8, libdcp 1.11.2, nlohmann json), and the Plus adds `$C/prefix-plus-beta` (the fork's libdcp) on top. Use the overlays only through their `env*.sh`.
1. `$C/scripts-reference/` is for reference only: do not run it. The untracked `osx-environment/` in the root of the main checkout is of unknown origin and is not used.
1. The Plus is the beta plus every pull request open with Carl. The Atmos server, the DeckLink output and the Atmos or IAB label (`immersive_audio_is_dolby`) are only in the Pro (`JaumeAP/dcpomatic-pro`, not public).

## Rules

1. Secrets: waf stores the whole environment in `.lock-waf_darwin_build`, and `~/.zshenv` exports the Keychain secrets to every shell. Always source an `env*.sh` before configuring: it unsets them. Never open a `.lock-waf*` file, an `.env*` file or an environment dump (a hook and `permissions.deny` refuse it); use `grep -c` or `grep -l`.
1. Every code pull request made for the standard must also apply to the beta (skill `check-pr`) and be tested on both before it is merged; say the result on each in the pull request and in the reply. Only when no single change fits both lines, make a port branch (`<branch>-v2.19.x`), test it on the beta and say why. The Plus is tested on top of that. Pull requests that only change CLAUDE.md or documentation need no test.
1. Carl applies a pull request to `main` and rebases `v2.19.x` onto `main`, so make it on `main` unless it needs code only `v2.19.x` has; then it is only for the beta, and says so. A change to code that is in a pull request open at Carl's goes to its branch, to its port if it has one, and to the Plus: update that pull request, do not open a new one (`carl-style` says when to push).
1. Copyright, only for pull requests to upstream `cth103/dcpomatic`, not for the fork's own, the Plus or anything else here: the contribution is assigned to Carl Hetherington only if and when he accepts it, and only the part he accepts. The copyright line of every new file in it names him, and its description ends with a sentence like: "The copyright of the code in this pull request (outside `src/lib/grok`) is assigned to Carl Hetherington, as he asked in #60, to the extent that he accepts it."
1. Follow Carl's code style strictly, in the Plus as in the pull requests for him. The skill `carl-style` is mandatory: load it before writing any C++, and run its `scripts/format.py` on the branch before every commit. The essentials: do as his code nearby does; tabs; `dcp::File` and `dcp::filesystem`; no `fs` alias at file level; `_()` only around text shown in the windows. If something has to differ, say so to the user and ask first.
1. Pull requests open at Carl's: a draft while it is being worked on; when finished, and with the user's approval, mark it ready and say so to him in a comment. Never force-push or rebase the branch of an open one: add commits. If a branch cannot be updated without rewriting it, ask the user first. `carl-style` has the rest, including what needs the user's approval.
1. Signature, checked before every push and every pull request: the only author and committer is `Jaume Puig <67775269+JaumeAP@users.noreply.github.com>`. No commit message, pull request text or comment mentions an AI tool (no co-author, footer or session link, also when a tool suggests one), and no file but this one and those in `.claude/` does (never in a branch for Carl).
1. Every library comes from the prefix or its overlays, built from source. There is no Homebrew: build tools come from `~/.local/bin` and Xcode.
1. Everything targets macOS 11.0: `vtool -show-build <file>` must say `minos 11.0`, and `otool -L <file>` must show no `homebrew`, `Downloads` or bare names, and no library that does not exist. The hook `.claude/hooks/check_binaries.py` checks it after `waf build`, `waf install` and `run-tests.sh`, in the build of the checkout that the command names (`cd` or `DCPOMATIC_REPO=`). It does not see a build run in the background until the next test run: check that one by hand if no test follows.
1. In the Plus, `otool -L` on `unit-tests` must show `$C/prefix-plus-beta/lib/libdcp-1.0.dylib`. With another libdcp, three sign language cases fail with `Programming error at libdcp-1.11.2/src/sound_asset_writer.cc:101`.
1. `<build folder>/src/Resources/{tags,xsd,ratings}` must be real copies, never symlinks (`waf clean` deletes through links).
1. Never edit `$S/carl` or the branch `carl`: they are a literal copy of Carl's `main`. The hook `.claude/hooks/guard.py` refuses edits with the file tools in both, but does not see a change made from the shell.
1. Sources of the dependencies built by hand go in `$C/sources/<name>[-<version>]/`, except `ffcmp-src` and `libdcp-src`, in `/Users/Claude/Downloads/`. They are untrusted: run only the build of that package from them. The official `osx-environment` keeps its own `Archives/` and `Build/`.
1. Always try a plain `git clone` of `https://git.carlh.net/git/<name>.git` before concluding a Carl dependency is unavailable. Do not fetch cgit pages or the AUR.
1. Test the GUI with an empty `HOME` unless the user asks for the real configuration (`~/Library/Preferences/com.dcpomatic/2/2.18/`): the GUI rewrites `config.xml` at start. The Plus bundle on the Desktop reads the real one.
1. Claude cannot see the GUI window over SSH (no screenshot, no accessibility permission): tell the user to look.
1. Do not use CommandLineTools `lldb` (it hangs). `xcode-select` points to `/Applications/Xcode.app`; its `lldb` is untested here.
1. The prefix's OpenJPEG is Carl's branch `dcpomatic-2.5.4`, not upstream `master` (which fails `bandwidth_test`), and must be built with `-ffp-contract=off`. The prefix's FFmpeg needs `--enable-libx264 --enable-libdav1d`.
1. Never run the KDM CLI against the real `cinemas.sqlite3` without a backup, and give `--cinemas-file` an absolute path.
1. Never run `git submodule` in a worktree: worktrees share `.git/config`, and it rewrites the main checkout's `test/data` URL. In a new worktree `test/data` is empty, and git commands in it act on the worktree itself: first `git clone --no-checkout /Users/Claude/projects/dcpomatic/test/data <worktree>/test/data`; for `6ba2f21`, also `git -C <worktree>/test/data fetch /Users/Claude/projects/dcpomatic/test/data 6ba2f2106eb489c419a5e058da2bbac7c083e434`; then check out there the commit in the table.

## Commands

Set `C` and `S` as in "Layout" in the same shell command that uses them: they do not last from one call to the next. Always join `source <environment>` to what follows with `&&`, so that nothing runs with the secrets still set. Run everything from the worktree that holds the code you are testing, never from the main checkout, with the environment of its line. A branch being worked on gets its own worktree and its own build folder outside it, such as `$C/<name>-build`; the ones in the table are for the lines as they are.

1. Configure, also after changing the compiler, ccache or the flags: `source <environment> && python3 waf configure --c++17 -o <build folder>` (`--disable-tests` leaves out `unit-tests`).
1. Build: `source <environment> && python3 waf build -j8`.
1. Before running the CLI or the GUI by hand from a new build folder, copy the resources, or it stops with `Could not open tags file`: `mkdir -p <build folder>/src/Resources; cp -R <libdcp prefix>/share/libdcp/{tags,xsd,ratings} <build folder>/src/Resources/`. The libdcp prefix is `$C/prefix-v2.19` for the Plus and the beta, and the shared prefix for the standard. The test runner makes its own copy for the tests only; the CLI and the GUI still need this one.
1. Run: `DCPOMATIC_GRAPHICS=$PWD/graphics <build folder>/src/tools/dcpomatic2` (GUI) or `<build folder>/src/tools/dcpomatic2_cli`.
1. Official build with Carl's `cdist` (arm64, 11.0): `[ENVIRONMENT=2.20] bash $S/cdist-work/run-cdist.sh <branch or commit in Carl's repository>` (`main` by default; `ENVIRONMENT=2.20` for `v2.19.x`; extra arguments such as `package` go after it). It is not the build the rest of this file describes, and it does not complete today: read the item on `run-cdist.sh` in `.claude/build-history.md` before using it. The script always returns 0: the result is its last line, `cdist exit=N`.
1. Unit tests: skill `dcpomatic-test`: `source <environment> && DCPOMATIC_REPO=<that worktree> bash /Users/Claude/projects/dcpomatic/.claude/skills/dcpomatic-test/scripts/run-tests.sh [unit-tests arguments]`. Both the environment and `DCPOMATIC_REPO` are always needed. Ask before a whole-suite run: about 40 minutes, or 8 to 12 with `--jobs 6`. Run one suite at a time on this Mac.
1. The test tools `bcast_to_loopback.dylib` live only on the fork branch `macos-test-tools`: never put them in a code branch. After rebuilding the prefix's FFmpeg, delete `$C/ffcmp-carl/ffcmp`, run `build.sh` there and check that `ffcmp` prints its usage line: one that does not start makes three tests pass falsely.
1. Pull requests of `cth103/dcpomatic`: skill `check-pr` (`bash /Users/Claude/projects/dcpomatic/.claude/skills/check-pr/scripts/check-prs.sh <PR>[+<prerequisite PR>...]`; `CHECK_BRANCH=main` before it for the standard), or the subagent `pr-tester`, which returns only the result lines. Ignore what the skill says about synthetic data: the beta is tested with Carl's `6ba2f21`.
1. `dcpverify`: `LIBDCP_RESOURCES=$C/prefix-v2.19/share/libdcp $C/prefix-plus-beta/bin/dcpverify <DCP> [<DCP>...]`. Without that variable it stops with `Could not open tags file`; the one in the shared prefix does not start at all.
1. Diagnose a crash without a debugger: the "Configure" command plus `--enable-debug --enable-asan` and a separate `-o` folder, build (configure again without them afterwards), run with `ASAN_OPTIONS=symbolize=0`, resolve frames with `atos -o <dylib> -arch arm64 -l 0x0 <offset>`.
