#!/usr/bin/env bash
set -euo pipefail
export LC_ALL=C

fail() {
	echo "::error::$*" >&2
	exit 1
}

api="repos/$GITHUB_REPOSITORY"
sha=$GITHUB_SHA
[[ $sha =~ ^[0-9a-f]{40}$ && $(git rev-parse HEAD) == "$sha" ]] || fail "Checkout must match GITHUB_SHA."

tag_for() {
	local day
	day=$(TZ=UTC git show -s --format=%cd --date=format-local:%Y%m%d "$1")
	[[ $day =~ ^[0-9]{8}$ ]] || fail "Could not determine the source date."
	printf 'fields-%s-%.7s\n' "$day" "$1"
}

require_no_release() {
	local releases
	releases=$(gh api --paginate --slurp "$api/releases?per_page=100") || fail "Release lookup failed."
	jq -e --arg tag "$tag" 'type == "array" and length > 0 and all(.[]; type == "array") and all(.[][]; (.tag_name | type == "string") and .tag_name != $tag)' \
		<<<"$releases" >/dev/null || fail "Release $tag exists (possibly a draft), or lookup returned invalid data."
}

require_new_tag() {
	if git ls-remote --exit-code --refs origin "refs/tags/$tag" >/dev/null; then
		fail "Tag $tag already exists."
	else
		[[ $? == 2 ]] || fail "Tag lookup failed."
	fi
	require_no_release
}

suffix=${REBUILD_SUFFIX:-}
case "$GITHUB_EVENT_NAME" in
	push) [[ $GITHUB_REF == refs/heads/fields/master && -z $suffix ]] || fail "Unexpected push or rebuild suffix." ;;
	workflow_dispatch) [[ -z $suffix || $suffix =~ ^[a-z0-9][a-z0-9-]{0,31}$ ]] || fail "Use a lowercase alphanumeric rebuild suffix, with optional hyphens." ;;
	*) fail "Unexpected release event." ;;
esac
tag=$(tag_for "$sha")${suffix:+-$suffix}

if [[ $1 == preflight ]]; then
	if [[ $GITHUB_EVENT_NAME == push ]]; then
		before=$(jq -er --arg sha "$sha" 'select(.after == $sha) | .before | select(type == "string" and test("^[0-9a-f]{40}$"))' "$GITHUB_EVENT_PATH") || fail "Invalid push base."
		[[ $(git rev-parse --verify "$before^{commit}") == "$before" ]] &&
			git merge-base --is-ancestor "$before" "$sha" || fail "Push base is missing or is not an ancestor."
		if git diff --quiet "$before" "$sha" -- . ':(exclude).github/workflows/fields_release.yml' ':(exclude).github/scripts/fields_release.sh'; then
			tag=$(tag_for "$before")
			require_new_tag
			fail "Workflow-only push cannot publish $tag or create a release for the workflow commit."
		else
			[[ $? == 1 ]] || fail "Could not classify the push."
		fi
	fi
	require_new_tag
	echo "tag=$tag" >> "$GITHUB_OUTPUT"
	echo "Release tag: $tag"
	exit 0
fi

[[ $TAG == "$tag" ]] || fail "The release tag does not match the checked-out source."
cd dist
payload=("Godot_${tag}_linux.x86_64.zip" "Godot_${tag}_win64.exe.zip" "godot-$tag.tar.gz")
files=("${payload[@]}" SHA256SUMS.txt SHA512-SUMS.txt)
shopt -s nullglob dotglob
entries=(*)
[[ ${#entries[@]} == ${#files[@]} ]] || fail "Expected exactly five release files."
for name in "${files[@]}"; do
	[[ -f $name && -s $name && ! -L $name ]] || fail "Missing or invalid release file: $name"
done
sha256sum -- "${payload[@]}" | cmp -s - SHA256SUMS.txt || fail "SHA-256 manifest mismatch."
sha512sum -- "${payload[@]}" | cmp -s - SHA512-SUMS.txt || fail "SHA-512 manifest mismatch."
[[ $1 != verify ]] || exit 0
[[ $1 == publish ]] || fail "Unknown release command."

require_new_tag
gh api -X POST "$api/git/refs" -f ref="refs/tags/$tag" -f sha="$sha" |
	jq -e --arg ref "refs/tags/$tag" --arg sha "$sha" '.ref == $ref and .object.sha == $sha' >/dev/null
require_no_release
id=$(gh api -X POST "$api/releases" -f tag_name="$tag" -f target_commitish="$sha" -f name="$tag" -F draft=true -F body=@../notes.md |
	jq -er --arg tag "$tag" 'select(.draft == true and .tag_name == $tag) | .id | select(type == "number" and . > 0)')
release="$api/releases/$id"
check_draft() {
	gh api "$release" | jq -e --arg tag "$tag" --argjson id "$id" '.id == $id and .draft == true and .tag_name == $tag' >/dev/null
}

for name in "${files[@]}"; do
	check_draft
	curl --fail --silent --show-error -H "Authorization: Bearer $GH_TOKEN" -H 'Content-Type: application/octet-stream' \
		--data-binary "@$name" "https://uploads.github.com/$release/assets?name=$name" >/dev/null
done
expected=$(for name in "${files[@]}"; do
	digest=$(sha256sum -- "$name")
	printf '%s\t%s\tsha256:%s\tuploaded\n' "$name" "$(stat -c %s -- "$name")" "${digest%% *}"
done | sort)
actual=$(gh api --paginate --slurp "$release/assets?per_page=100" | jq -er '.[][] | [.name, .size, .digest, .state] | @tsv' | sort)
[[ $actual == "$expected" ]] || fail "Draft asset manifest mismatch; leaving the draft unpublished."
reserved=$(git ls-remote --exit-code --refs origin "refs/tags/$tag") || fail "Reserved tag lookup failed."
[[ $reserved == "$sha"$'\t'"refs/tags/$tag" ]] || fail "Reserved tag no longer matches the source."
check_draft
gh api -X PATCH "$release" -F draft=false |
	jq -er --arg tag "$tag" --argjson id "$id" 'select(.id == $id and .draft == false and .tag_name == $tag) | .html_url'
