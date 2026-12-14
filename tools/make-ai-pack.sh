#!/usr/bin/env bash
# tools/make-ai-pack.sh: release/cg100-sdk-ai-pack.zip, the SDK for someone starting with an AI:
# START.md (what to paste where), llms-full.txt, lib/, hello/, examples/, the simulator, check.sh,
# the docs and the Claude Code skill. The files committed in git only: no build output.
set -e
cd "$(dirname "$0")/.."
python3 tools/sync-llms.py --check
name=cg100-sdk-ai-pack
out=release/$name.zip
tmp=$(mktemp -d)
mkdir -p release "$tmp/$name"
git ls-files -z -- llms-full.txt README.md AGENTS.md CLAUDE.md ADDINS.md NOTICE.md LICENSE COPYING \
    .gitignore .claude .github .devcontainer lib hello examples sim sim.sh check.sh build.sh new-addin.sh tools \
    | xargs -0 -I{} cp --parents {} "$tmp/$name/"
cp tools/pack/START.md "$tmp/$name/START.md"
rm -rf "$tmp/$name/tools/pack"
rm -f "$out"
(cd "$tmp" && zip -qr -X "$OLDPWD/$out" "$name")
rm -rf "$tmp"
echo "$out: $(stat -c %s "$out") bytes, $(unzip -l "$out" | tail -1 | awk '{print $2}') files"
