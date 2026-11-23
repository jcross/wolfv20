#!/bin/sh
# tools/hygiene.sh [-f LIST] [DIR]: fail if a file of the tree holds text that does not belong in it.
#
# Built in: absolute home-directory paths (a build machine's paths leaking into a file). With -f, also
# every extended regular expression of LIST (one a line, matched without regard to case; blank lines and
# lines starting with # are skipped; a line "!PATH" exempts that file, e.g. a license quoted verbatim, from
# LIST's expressions). DIR is the tree to check (default: this repository). Binary files are skipped.
# Prints each hit as file:line:text; exit 1 if there is any.
set -eu
list=""
while getopts f: opt; do
	case $opt in
	f) list=$OPTARG ;;
	*) echo "usage: $0 [-f LIST] [DIR]" >&2; exit 2 ;;
	esac
done
shift $((OPTIND - 1))
case $# in
0) dir=$(cd "$(dirname "$0")/.." && pwd) ;;
1) dir=$(cd "$1" && pwd) ;;
*) echo "usage: $0 [-f LIST] [DIR]" >&2; exit 2 ;;
esac
[ -z "$list" ] || list=$(cd "$(dirname "$list")" && pwd)/$(basename "$list")

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
printf '%s\n' '/home/[a-z]' '/Users/[a-z]' '[A-Za-z]:\\Users\\' > "$tmp/builtin"
: > "$tmp/list"
: > "$tmp/exempt"
if [ -n "$list" ]; then
	grep -v -e '^[[:space:]]*#' -e '^[[:space:]]*$' -e '^!' "$list" > "$tmp/list" || true
	sed -n 's/^!//p' "$list" > "$tmp/exempt"
fi

cd "$dir"
if [ "$(git rev-parse --show-toplevel 2>/dev/null)" = "$dir" ]; then	# a repository: its files
	git ls-files -co --exclude-standard > "$tmp/files"
else
	find . -type f ! -path './.git/*' | sed 's|^\./||' > "$tmp/files"
fi
grep -v -x -F tools/hygiene.sh "$tmp/files" > "$tmp/scan" || true
bad=0
scan() {	# patterns files
	[ -s "$1" ] && [ -s "$2" ] || return 0
	tr '\n' '\0' < "$2" | xargs -0 grep -I -n -i -E -f "$1" -- > "$tmp/hits" || true
	if [ -s "$tmp/hits" ]; then cat "$tmp/hits"; bad=1; fi
}
scan "$tmp/builtin" "$tmp/scan"
grep -v -x -F -f "$tmp/exempt" "$tmp/scan" > "$tmp/scan2" || true
[ -s "$tmp/exempt" ] || cp "$tmp/scan" "$tmp/scan2"
scan "$tmp/list" "$tmp/scan2"
if [ $bad = 1 ]; then
	echo "hygiene: text that does not belong here (above)" >&2
	exit 1
fi
echo "hygiene: clean"
