#!/bin/bash
# Push the results of a CI run (package, summary, logs, renders) to the branch "mac-build" of this
# repository, replacing the previous results: one commit on its own, separate from the source history.
set -eu
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
# Do not replace the last successful download if checks or the installer failed.
cd "$ROOT"
test "${GITHUB_ACTIONS:-}" = true
shasum -a 256 -c out/validated.sha256
grep -q "^installer: PASS" out/summary.txt
test -s "$ROOT"/out/package/*.zip
PUB="$RUNNER_TEMP/mac-build"
rm -rf "$PUB"; mkdir -p "$PUB/logs" "$PUB/renders" "$PUB/package"
cd "$PUB"
git init -q
git checkout -q -b mac-build
cp "$ROOT/build.log" . 2>/dev/null || true
cp "$ROOT/out/summary.txt" "$ROOT/out/ci-output.txt" "$ROOT/out/package-output.txt" . 2>/dev/null || true
cp -R "$ROOT/out/logs/." logs/ 2>/dev/null || true
for f in "$ROOT"/out/renders/*.wav; do [ -f "$f" ] && gzip -9 -c "$f" > "renders/$(basename "$f").gz"; done
cp "$ROOT/out/renders/sha256.txt" renders/ 2>/dev/null || true
cp "$ROOT"/out/renders/*.png renders/ 2>/dev/null || true
# an engine render that differs from the Linux x86-64 reference goes along for a detailed comparison
if [ -f "$ROOT/out/renders/sha256.txt" ]; then
    while read -r sum file; do
        case "$file" in regress_*) ;; *) continue;; esac
        ref=$(grep " $file\$" "$ROOT/tools/mac/reference-linux-x86_64.sha256" | cut -d' ' -f1 || true)
        [ "$sum" != "$ref" ] && gzip -9 -c "$ROOT/out/renders/$file" > "renders/$file.gz" || true
    done < "$ROOT/out/renders/sha256.txt"
fi
cp "$ROOT"/out/package/*.zip package/ 2>/dev/null || true
echo "$GITHUB_SHA" > source-commit.txt
echo "$GITHUB_RUN_ID" > run-id.txt
git add -A
git -c user.name="github-actions" -c user.email="41898282+github-actions[bot]@users.noreply.github.com" \
    commit -q -m "Mac build of ${GITHUB_SHA:0:7} (run $GITHUB_RUN_ID)"
git push -q -f "https://x-access-token:${GH_TOKEN}@github.com/${GITHUB_REPOSITORY}.git" mac-build
echo "published to the mac-build branch"
