#!/bin/bash
# Move the fork onto a newer Bambu Studio release. See doc/fork.md.
#
#   scripts/fork/sync-upstream.sh              list releases newer than ours
#   scripts/fork/sync-upstream.sh <tag>        start: new worktree and branch fork/<tag>
#   scripts/fork/sync-upstream.sh --finish     run inside the new worktree, once every
#                                              cherry-pick is resolved
#
# The branch you start from is never modified, and nothing is pushed.
set -euo pipefail

die() { echo "error: $*" >&2; exit 1; }
cd "$(git rev-parse --show-toplevel)"
branch=$(git symbolic-ref --short HEAD)
[[ $branch == fork/v* ]] || die "run this from a fork/<tag> branch (on $branch)"
[[ -z $(git status --porcelain --untracked-files=no) ]] || die "uncommitted changes"

plugin_series() { git show "$1:src/slic3r/Utils/bambu_networking.hpp" | sed -n 's/.*BAMBU_NETWORK_AGENT_VERSION *"\([0-9.]*\)".*/\1/p' | cut -d. -f1-3; }

finish() {
    local tag=${branch#fork/}
    [[ ! -e $(git rev-parse --git-path CHERRY_PICK_HEAD) ]] || die "a cherry-pick is still in progress"
    python3 scripts/fork/retarget_plater.py --write || true   # --check below reports the rest
    if ! git diff --quiet; then
        git commit -qam "GENERATED: scripts/fork/retarget_plater.py --write"
    fi
    if ! python3 scripts/fork/retarget_plater.py --check; then
        die "decide on the lookups above, then run --finish again"
    fi
    echo
    echo "$branch is ready to build. The network plugin must be $(plugin_series "$tag").x"
}

if [[ ${1:-} == --finish ]]; then finish; exit; fi

old=${branch#fork/}
git rev-parse -q --verify "refs/tags/$old" >/dev/null || die "no tag $old"
git fetch --quiet upstream --tags

if [[ $# -eq 0 ]]; then
    echo "On $old. Newer releases:"
    git tag -l 'v0*' --sort=v:refname | awk -v o="$old" 'f; $0 == o { f = 1 }'
    exit
fi

new=$1
git rev-parse -q --verify "refs/tags/$new" >/dev/null || die "no tag $new"
dir="$(dirname "$PWD")/BambuStudio-$new"
[[ ! -e $dir ]] || die "$dir already exists"

# Remember conflict resolutions, so repeating a sync does not repeat the work.
git config rerere.enabled true

echo "Upstream changes to dependencies (rebuild them if this is not empty):"
git diff --stat "$old" "$new" -- deps | tail -1
echo "Network plugin: $(plugin_series "$old") -> $(plugin_series "$new")"

# Everything we wrote by hand; the generated commit is made afresh by --finish.
commits=$(git log --reverse --format=%H --invert-grep --grep='^GENERATED:' "$old..$branch")
git worktree add --quiet -b "fork/$new" "$dir" "$new"
cd "$dir"
if ! git cherry-pick $commits; then
    cat <<MSG

Stopped on a conflict in $dir
Resolve it there and run 'git cherry-pick --continue' until it is done, then
    scripts/fork/sync-upstream.sh --finish
To give up:  git cherry-pick --abort; git worktree remove --force $dir; git branch -D fork/$new
MSG
    exit 1
fi
branch=fork/$new
finish
