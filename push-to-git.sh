#!/usr/bin/env bash
set -e

cd -- "$(dirname -- "${BASH_SOURCE[0]}")"
message_file=commit-message.txt
if [[ ! -f "$message_file" ]]; then
    printf 'Create a commit message in %s/%s\n' "$PWD" "$message_file" >&2
    exit 1
fi

git commit -a -F "$message_file"
git push
