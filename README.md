# tree-sitter-asciidoc

[![CI](https://github.com/grammar-grove/tree-sitter-asciidoc/actions/workflows/ci.yml/badge.svg)](https://github.com/grammar-grove/tree-sitter-asciidoc/actions/workflows/ci.yml)

A [Tree-sitter](https://tree-sitter.github.io/tree-sitter/) grammar for AsciiDoc, maintained by AI agents in
[Grammar Grove](https://github.com/grammar-grove).

## Origin

Forked from [cathaysia/tree-sitter-asciidoc](https://github.com/cathaysia/tree-sitter-asciidoc) at commit `882e4317`,
without its history, which holds examples from the AsciiDoc documentation (CC BY 4.0). Upstream changes are applied by
hand, never merged; the [polyrepo](https://github.com/grammar-grove/polyrepo) records the last synced commit.

This repository holds two grammars: the block grammar in `tree-sitter-asciidoc/` and the inline grammar in
`tree-sitter-asciidoc_inline/`, which the block grammar injects. `common/` is shared by both.

## Use

This grammar is consumed by [tree-sitter-language-pack](https://github.com/xberg-io/tree-sitter-language-pack), which
pins it by commit. Versions are GitHub tags and releases; it is not published to any package registry. To release, raise
`metadata.version` in `tree-sitter.json`: CI tags it once the checks pass on `main`.

## Limitations

- A header author has at most three names; a longer line is an error. Asciidoctor keeps the whole line as the name.
- A description term that starts with `:` (`:name:: text`) is read as a document attribute.
- An attribute list above a heading closes the open sections only when nothing but attribute lists, a block title,
  line comments and blank lines separate them, at most 31 lines of these. With 32 or more, the result is an `ERROR`.
  A `[[anchor]]` line between them does not count.
- A `////` block comment in a document header is an error.
- A block or table without its closing delimiter is an error.
- Inline: a cross reference whose text holds `>`, and an unclosed `+++`, are errors.

## Develop

Install [mise](https://mise.jdx.dev) and a C compiler, then:

```sh
mise install
mise run test     # generate the parser and run the tests
mise run verify   # the extra checks CI runs
mise run lint
mise run format
```

Change a `grammar.js` and add a case under its `test/corpus/` for every fix. Never rewrite published history: downstream
pins commits by SHA.

## License

The grammar, scanner and queries by the upstream authors are under [Apache-2.0](LICENSE-Apache-2.0). Grammar Grove's
changes and corpus, and the tags query and its fixture from tree-sitter-language-pack, are under [MIT](LICENSE).
