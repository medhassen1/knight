#!/bin/sh
# Documentation checks: every relative Markdown link points at a file that
# exists, every document under docs/ is linked from the README, and the man page
# is valid roff. Run from the repository root.
status=0
fail() { echo "docs check FAILED: $*" >&2; status=1; }

for md in README.md CHANGELOG.md CONTRIBUTING.md docs/*.md; do
    [ -f "$md" ] || continue
    dir=$(dirname "$md")
    # extract (target) of [text](target) links
    grep -o '\]([^)]*)' "$md" | sed 's/^](//; s/)$//' | while read -r target; do
        case "$target" in
            http://*|https://*|mailto:*|\#*) continue ;;
        esac
        path=${target%%#*}
        [ -n "$path" ] || continue
        [ -e "$dir/$path" ] || { echo "docs check FAILED: $md links to missing $target" >&2; exit 1; }
    done || status=1
done

for doc in docs/*.md; do
    name=$(basename "$doc")
    grep -q "docs/$name" README.md || fail "README.md does not link to docs/$name"
done

if command -v groff >/dev/null 2>&1; then
    groff -man -ww -z docs/knight.1 2>&1 | grep -q . && fail "docs/knight.1 has roff warnings"
fi

[ $status -eq 0 ] && echo "docs ok"
exit $status
