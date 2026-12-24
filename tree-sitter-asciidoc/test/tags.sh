#!/bin/sh
# Fixture and expected tags carried from tree-sitter-language-pack (MIT, Copyright 2025-2026 Kreuzberg, Inc.).
set -eu

fixture=$(mktemp)
trap 'rm -f "$fixture"' EXIT
cat >"$fixture" <<'ADOC'
= Getting Started
:toc:
:product-name: Language Pack
:version: 1.2

[#usage]
== Usage

[#config]
=== Configuration

[#sample]
----
key = "value"
----

[[legacy]]
Older releases used anchors in double brackets.
ADOC

actual=$(tree-sitter query queries/tags.scm "$fixture" --captures |
  sed -n 's/.* - name, .*text: `\(.*\)`$/\1/p')
expected='product-name
version
usage
config
sample'

if [ "$actual" != "$expected" ]; then
  printf 'unexpected tags:\n%s\n' "$actual"
  exit 1
fi
