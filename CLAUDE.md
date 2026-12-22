# Building just a... PAGEdesigner on this machine

This tree is built on **one desktop that a person also uses**: 8 cores, 15.9 GB
RAM, shared with the browser, the Paperclip server and an embedded Postgres.
It is **memory-bound, not CPU-bound** — one `cc1plus` translation unit in this
project was measured at **998 MB**, so `-j8` is up to 8 GB for a single build.
The box does not refuse that; it goes to swap, and then it *fabricates evidence*
(a 2.7 s `tst_theme` case has timed out at 312 s and read as a theme regression).

So the commands in `CMakeLists.txt` — `cmake --build build`, `ctest --test-dir
build` — are correct about *what* to run and must not be run bare. Route them
through the machine-wide guard:

```bash
SKILLDIR=/home/jan/.paperclip/instances/default/skills/e09016e9-2b96-4f9b-896a-4228c50f893c/machine-capacity-and-measurement-trust

cmake -S . -B build                                            # configure: no compiling, fine bare
bash "$SKILLDIR/guarded-build.sh" build                        # the app, assets/icons/ and spec/*.json
bash "$SKILLDIR/guarded-build.sh" --cmd ctest --test-dir build
```

`bash <path>`, not the path alone: the files are mode `0644`, so executing them
directly is exit **126**. And put **only the path** in the variable — the common
agent shell is zsh, which does not word-split an unquoted expansion, so
`GUARD="bash $SKILLDIR/guarded-build.sh"; $GUARD …` is parsed as a single
command *name* and dies at exit **127 before the guard is ever reached**.

## Landing a PR is not finished until it is installed

Merging is half of landing. The other half is that the thing you merged reaches
`~/.local`, and **eleven cards exist because it did not** — JAN-186, JAN-243,
JAN-312, JAN-361, JAN-522, JAN-596, JAN-610, JAN-704, JAN-759, JAN-883 and
JAN-932, every one of them "the installed build is N commits behind `main`". On
20 December 2026 `~/.local/bin/pagedesigner` was seven commits behind and those
seven were the whole of JAN-804 — Add All, Clean Design, Auto Levels, Auto
Contrast and their icons. JAN-804 was `done` and not a line of it was on Jan's
disk (JAN-204, JAN-900). On 22 December it was 11 behind (JAN-932).

So merge with this, from the canonical clone, on `main`, clean:

```bash
/home/jan/src/just-a-collection-of-apps/tools/land.sh 129     # merge, build, install, prove it
/home/jan/src/just-a-collection-of-apps/tools/land.sh --dry-run 129
```

**The absolute path, not `~/src/…`.** An agent run rewrites `$HOME` into a
sandbox under `/tmp` that is deleted when the run ends, so `~/src/…` there is
`no such file or directory` — measured on JAN-932, in the run that wrote this
section, against the path this section first gave. Same substitution as JAN-78,
which `tools/session-paths.sh` in this tree exists to defend against; the
documentation walked into it one layer up.

It merges, fast-forwards `main`, and then — **only** if the merge touched
something in `packaging/installed-paths`, so a test or a workflow does not cost
anyone four minutes of the build lock — builds `cmake --build build -j2` under
that lock, installs, and checks the result.

And the question on its own, which needs no build and takes a second:

```bash
/home/jan/src/just-a-collection-of-apps/tools/installed-vs-landed.sh
```

Every application installed on this machine, its stamped commit against its
repository's `origin/main`, non-zero if any of them differ. Run it before you
call one of these cards done.

Neither `install.sh --check` nor `tools/report-install-drift.sh` answers this
question, and it is worth knowing why before you reach for them: both are
**checkout-relative**, so "matches this checkout" run from a worktree `main`
has moved past is a true sentence about a stale application; the drift report
only fires when somebody compiles, and it always exits 0, on purpose. All three
of those choices are right for what they are. None of them is a gate.

## The rules the guard enforces, and why they are not negotiable

1. **One compile at a time, machine-wide.** The guard holds a single `flock` on
   `/var/tmp/paperclip-build.lock` for the whole build.
2. **`-j2`.** The guard exports `CMAKE_BUILD_PARALLEL_LEVEL=2` and
   `MAKEFLAGS=-j2` and hands `ninja` a one-token GNU make jobserver, because
   `ninja` reads neither variable and otherwise runs `nproc + 2` = 10 jobs here.
   **Do not set these by hand — the guard supplies them.** `-j8`, bare `-j`,
   bare `--parallel` and `-j$(nproc)` are *refused* with exit **64**.
3. **It waits for the box to be fit before taking the lock**, so a queued build
   is the design and not a hang. `bash "$SKILLDIR/box-fit.sh" --builders` says
   who is compiling and who holds the lock.

## What the build tells you about the machine when it finishes

A build that produces a new `app/pagedesigner` ends by running
`tools/report-install-drift.sh`, which is `install.sh --check` and about ten
seconds. It is **silent when the install is current** and prints a `!!` block
naming the findings when it is not. It never fails the build: not installing is
a legitimate state, and most builds here are a build and a test suite with no
intention of touching Jan's menu.

It exists because `install.sh --check` had no caller anywhere in this tree, so
the only way the question got asked was somebody remembering to type it — and
on 20 December 2026 `~/.local/bin/pagedesigner` was **seven commits behind
`origin/main`**, those seven being the whole of JAN-804 (Add All, Clean Design,
Auto Levels, Auto Contrast and their icons). The card was `done` on the board
and none of it was on his disk (JAN-204, JAN-900). If you see that block, the
answer is `./install.sh`.

The same card closed the other half: **`install.sh` now refuses a binary older
than the tracked files it is built from.** `--check` could not see that on its
own — its reference install copies the same `$BUILD` binary, so a stale one is
compared against itself and matches, and the install would stamp the checkout's
commit onto bytes that predate it. If it refuses, build again; `ctest -R
install-destinations` is the test that holds both halves down.

## Three things that look like compliance and are not

- **`flock app/build.lock …` is not a lock.** The path is inside the worktree,
  so every worktree gets its own inode and every run takes its own lock —
  measured at four concurrent `cmake --build` and eight `cc1plus`. The lock has
  to live outside every worktree, hence `/var/tmp`.
- **`docker run` does not take the lock either**, for the same reason: the lock
  is a host path and the container has its own filesystem. Use
  `guarded-build.sh --docker`, which locks on the host and passes
  `--cpuset-cpus=0,1` in.
- **`pgrep -c cc1plus` is a check, not a reservation.** Two runs checking in the
  same second both see 0 and both start. Take the lock.

## If the guard appears to be missing

An exit **127** naming `guarded-build.sh` or `box-fit.sh` is almost always the
command-in-a-variable trap above, not an absent guard. Re-run as
`bash "$SKILLDIR/<file>"`; `ls "$SKILLDIR"` settles it in one call.
**Never answer a 127 by falling back to a bare `cmake --build`** — that is the
precise bypass this file exists to prevent, and because it never enters the
guard it leaves no trace for the next measurement to find. If the guard is
genuinely gone, stop and say so rather than building around it.

## The other thing that fabricates evidence: a corpus a run cannot reach

`tst_ppp` and `tst_ppack` read a Serif corpus that is **not in this
repository**, and they used to `QSKIP` every case they could not reach — so
under an agent harness, which rewrites `HOME`, `ctest` reported *100% tests
passed* over **18 untested cases of 26** (JAN-838). That is this file's failure
mode again, one layer up: the suite does not refuse, it agrees with you.

It now **fails** instead. `cmake -S . -B build` builds the reader's path in, out
of the account's home rather than `$HOME`, so a configured tree needs nothing
from you — but if one of those two suites fails naming JAN-838, the corpus is
what is wrong and not the code. Point it somewhere with
`PAGEDESIGNER_SERIF_LINUX=/path/to/serif-linux`, or re-run `cmake` if the
checkout moved. `PAGEDESIGNER_ALLOW_SKIPPED_CORPUS=1` is the opt-out for a
machine that genuinely has no checkout, and it buys a pass over cases that did
not run — do not reach for it to make a red suite green. docs/FORMATS.md §4.5.

## And a third: an object file this tree will never rebuild

`ninja` rebuilds an object when one of the headers it *recorded* for that object
changes. An object recorded as `#deps 0 … (VALID)` has no headers recorded at
all, so every header it includes can change under it for weeks while the tree
reports itself up to date — and the object goes on being linked.

That is not a tidiness problem, it is **two layouts of one type in one binary**.
On JAN-878 eight objects under `app/src/doc/` dated 5 December held a
`Doc::TextStyle` from before `df8180d` added `verticalAlign`, so
`sizeof(Doc::PageObject)` was 3248 bytes inside their
`QList<Doc::PageObject>` — the instantiation the linker happened to keep — and
3256 in the rest of the program. The second object on a page landed eight bytes
short of where every reader looked for it. `tst_model`, `tst_publish` and
`tst_window` all took SIGSEGV unwinding the document, which reads precisely like
a use-after-free in `Publication`'s reorder path. The reorder path was correct.
Neither the compiler nor the linker can say any of this: the two layouts never
meet in one translation unit.

```bash
bash "$SKILLDIR/guarded-build.sh" --cmd ctest --test-dir build -R no-stale-objects
```

is the question that reaches it, and it is worth asking before believing a
crash. Two things that follow:

- **Stashing back to a pristine commit does not clear it.** What is stale lives
  in `build/`, not in git — which is exactly what makes it read as a fault on
  `main`. Delete the objects the test names and build again; that is what makes
  `ninja` record the dependencies properly.
- **`#deps 0 … (STALE)` is fine** and the test ignores it. A stale record is
  `ninja` about to rebuild that object, which is the mechanism working.
