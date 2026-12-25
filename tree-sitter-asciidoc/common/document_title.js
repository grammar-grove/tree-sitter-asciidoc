const { anySep1, escaped_ch } = require("../../common/common");

exports.rules = {
  document_title: ($) =>
    seq(
      $.title_h0_marker,
      $._WHITE_SPACE,
      $.line,
      // The scanner marks every comment in the header, which would otherwise read as an author line.
      repeat(alias($._header_comment, $.line_comment)),
      optional(
        seq(
          $.author_line,
          $._NEWLINE,
          repeat(alias($._header_comment, $.line_comment)),
          optional(seq($.revision_line, repeat(alias($._header_comment, $.line_comment)))),
        ),
      ),
      // Comments before the first attribute are taken above.
      optional(
        seq(
          choice($.document_attr, $.block_macro),
          repeat(choice($.document_attr, $.block_macro, alias($._header_comment, $.line_comment))),
        ),
      ),
      $._block_end,
    ),
  author_line: ($) => anySep1($.author, seq(";", $._WHITE_SPACE)),
  author: ($) =>
    seq(
      alias($._author_line_word, $.firstname),
      optional(
        seq(
          $._WHITE_SPACE,
          optional(seq(alias($._author_line_word, $.middlename), $._WHITE_SPACE)),
          alias($._author_line_word, $.lastname),
        ),
      ),
      optional(seq($._WHITE_SPACE, "<", choice($.email, $.url), ">")),
    ),
  _author_line_word: ($) => repeat1(escaped_ch(" ;", true)),
  email: ($) =>
    // biome-ignore lint/suspicious/noControlCharactersInRegex: xxx
    /(?:[a-z0-9!#$%&'*+/=?^_`{|}~-]+(?:\.[a-z0-9!#$%&'*+/=?^_`{|}~-]+)*|"(?:[\x01-\x08\x0b\x0c\x0e-\x1f\x21\x23-\x5b\x5d-\x7f]|\\[\x01-\x09\x0b\x0c\x0e-\x7f])*")@(?:(?:[a-z0-9](?:[a-z0-9-]*[a-z0-9])?\.)+[a-z0-9](?:[a-z0-9-]*[a-z0-9])?|\[(?:(?:(2(5[0-5]|[0-4][0-9])|1[0-9][0-9]|[1-9]?[0-9]))\.){3}(?:(2(5[0-5]|[0-4][0-9])|1[0-9][0-9]|[1-9]?[0-9])|[a-z0-9-]*[a-z0-9]:(?:[\x01-\x08\x0b\x0c\x0e-\x1f\x21-\x5a\x53-\x7f]|\\[\x01-\x09\x0b\x0c\x0e-\x7f])+)\])/,
  url: (_) => /[a-z][a-z0-9+.-]*:\/\/[^>\r\n]*/,
  revision_line: ($) => {
    const date = seq(",", $._WHITE_SPACE, $.revdate, optional(seq(":", $._WHITE_SPACE, $.revremark)));
    const remark = seq(":", $._WHITE_SPACE, $.revremark);
    // Without a comma only a `v` version number or an ISO date is a revision line.
    return choice(
      seq($.revnumber, date),
      seq(alias(token(/v\d[^,:\r\n]*/), $.revnumber), optional(choice(date, remark))),
      seq(alias(token(/\d{4}-\d{2}-\d{2}/), $.revdate), optional(remark)),
    );
  },
  revnumber: ($) => repeat1(escaped_ch(",", true)),
  revdate: ($) => repeat1(escaped_ch(":", true)),
  revremark: ($) => repeat1(escaped_ch("", true)),
  document_attr: ($) =>
    seq(
      $.document_attr_marker,
      alias(repeat1(escaped_ch(":", true)), $.attr_name),
      alias(":", $.document_attr_marker),
      // The value may be absent after the separating space (`:sourceFile: `),
      // so the line itself is optional too.
      optional(seq(token.immediate(" "), optional(alias($.escaped_line, $.line)))),
      $._block_end,
    ),
};
