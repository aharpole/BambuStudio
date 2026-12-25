# Maintaining this fork

This fork adds one feature to Bambu Studio: several project windows in one app
instance. This page is about keeping it on top of new releases.

## How the fork is stored

A branch `fork/<tag>` is the Bambu Studio release `<tag>` plus a short stack of
commits:

| Commit | Carried to the next release by |
|---|---|
| `FORK: tool ...` and other `FORK:` / `FIX:` commits | cherry-pick |
| `GENERATED: scripts/fork/retarget_plater.py --write` | running the script again |

Each release gets a new branch. Old ones are never rewritten, so there is always a
known-good version to go back to and nothing needs a force-push.

Follow release tags, not `master`. The network plugin is built for a release's version
number, and the app refuses to load one whose first three numbers differ.

### Why part of it is generated

Upstream finds the plater with `wxGetApp().plater()`, which means "the active window's".
Code that belongs to one window has to use its own plater instead. That is hundreds of
one-word edits in the files upstream changes most. As a patch they conflict every time.
As a script they do not.

The script also covers what git cannot. When upstream adds a new `wxGetApp().plater()`,
it merges cleanly and then acts on the wrong window. `retarget_plater.py --check` fails
on any lookup that is neither converted nor listed in `KEEP` with a reason.

### Code that runs for a window the user is not in

Drawing, and events that end a slice or an export, belong to one window while the user may
be in another. Put this at the top of such a function:

    DocumentWindowScope document_scope(main_frame);

Until it returns, `wxGetApp().plater()`, `mainframe`, `preset_bundle` and the tabs mean that
window's. This covers everything called from there, including code upstream adds later, so
prefer it to converting lookups one by one. Do not call `activate_document_window()` for
this. It leaves the app pointing at a window that is not in front, and the user's next click
acts on the wrong project.

## Moving to a new release

    scripts/fork/sync-upstream.sh              # what is available
    scripts/fork/sync-upstream.sh v02.10.00.50 # new worktree + branch
    # resolve conflicts if it stops, then in the new worktree:
    scripts/fork/sync-upstream.sh --finish

Then, in the new worktree:

1. Build. `-t 11.0` is needed with the macOS 27 SDK. Leave out the first line if the
   script reported no dependency changes and you point the build at existing ones.

       ./BuildMac.sh -d -x -a arm64 -t 11.0
       ./BuildMac.sh -s -x -a arm64 -t 11.0

2. Run the tests: configure with `-DSLIC3R_BUILD_TESTS=ON`, then
   `cd build/arm64 && ctest -j 5`. On v02.09.02.65 these fail or do not run on a Mac with
   upstream's own code too: `fff_print`, `libnest2d`, `libslic3r*`, `sla_print` (not built),
   `support_material_on_wipe_tower`, `periodic_modifier`, `filament_group`, and
   `nozzle_inventory` (passes when run from `resources/`). The two HTTP cases in
   `slic3rutils` need the internet.
3. Install the network plugin build for the version `--finish` printed, into the data
   directory the new app will use.
4. Open two projects and check the list below.

Sync often. A release or two is a few conflicts; a year is a rewrite.

### Keeping the next sync cheap

* Put new code in new files or new functions, and call it from one line of upstream's.
* Do not reformat, re-indent or reword upstream's lines.
* If a change is the same edit many times over, add it to `RULES` in
  `retarget_plater.py`.
* If upstream has fixed the same thing, take theirs and drop ours.
* Fixes that are not about windows are worth sending upstream. Once merged, they are no
  longer ours to carry.

## What to check by hand

A conflict-free merge says nothing about these. Upstream assumes there is one main
window, and new code of theirs can rely on that in ways neither git nor the script sees:
a static pointer to a window, or an app-wide worker that calls back into one.

    git log -p <old>..<new> -- src/slic3r/GUI | grep -E '^\+.*(s_self|static .*(Frame|Dialog|Window) ?\*)'

With two projects open:

* Slice in one, switch to the other while it runs. The result belongs to the first, and
  clicks still act on the window in front.
* Both windows keep drawing, each with its own camera and toolbar.
* Change a preset in one. The other keeps its own.
* Edit both, save one, close the other. It must ask about unsaved changes.
* Close the first window. The second still slices, saves and prints, and its settings pages
  still open (unused controls are pooled across windows, see `Field.cpp`).
* File > New Window opens in the same process. Quit exits without a crash report.

Test with `--datadir` pointing at an empty folder. Without it the new version updates the
settings and network plugin that your installed app uses.

## Known limits

* Only the active window is auto-backed up.
* A preset created in one window does not appear in windows that are already open.
* Much of the GUI still asks for "the active window". That is right for anything a click
  starts, and wrong for work that finishes later in a window you have left, unless it runs
  inside a `DocumentWindowScope`. Slicing, export and drawing do. Helio jobs do not.
