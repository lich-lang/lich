/**
 * Gramática tree-sitter de Lich.
 *
 * Lich usa indentación (como Python): el escáner externo (src/scanner.c) produce
 * los tokens de salto de línea, INDENT y DEDENT, y el contenido de los textos con
 * interpolación ({expr}, $nombre, $(expr)).
 *
 *   npx tree-sitter generate     ->  src/parser.c
 *   npx tree-sitter test         ->  pruebas de test/corpus
 *   npx tree-sitter build --wasm ->  tree-sitter-lich.wasm (Scrakk, web)
 *
 * @file Gramática de Lich para tree-sitter
 * @license MIT
 */

/// <reference types="tree-sitter-cli/dsl" />
// @ts-check

const PREC = {
  lambda: -2,
  conditional: -1,
  pipe: 1,
  coalesce: 2,
  or: 3,
  and: 4,
  not: 5,
  compare: 6,
  bit_or: 7,
  bit_xor: 8,
  bit_and: 9,
  shift: 10,
  add: 11,
  mul: 12,
  cast: 13,
  unary: 14,
  power: 15,
  postfix: 16,
};

const commaSep1 = (rule) => seq(rule, repeat(seq(',', rule)));
const commaSep = (rule) => optional(commaSep1(rule));

module.exports = grammar({
  name: 'lich',

  externals: ($) => [
    $._newline,
    $._indent,
    $._dedent,
    $.string_start,
    $._string_content,
    $.escape_interpolation,
    $.string_end,
    // el escáner necesita saber si estamos dentro de ( [ {
    ')',
    ']',
    '}',
  ],

  extras: ($) => [$.comment, /[\s\f﻿⁠​]|\r?\n/, $.line_continuation],

  word: ($) => $.identifier,

  supertypes: ($) => [$._declaration, $._statement, $._simple_statement, $.expression],

  rules: {
    source_file: ($) => repeat($._declaration),

    // ------------------------------------------------------------ declaraciones
    _declaration: ($) =>
      choice(
        $.function_definition,
        $.class_definition,
        $.struct_definition,
        $.interface_definition,
        $.enum_definition,
        $.const_declaration,
        $.variable_declaration,
        $.use_declaration,
        $.from_declaration,
        $.type_alias,
        $.extern_declaration,
        $.test_declaration,
        $.bench_declaration,
        $.tweak_declaration,
        $.native_directive,
      ),

    visibility: (_) => choice('pub', 'private', 'priv'),

    attribute: ($) => seq('@', field('name', $.identifier), $._newline),

    modifier: (_) => choice('inline', 'noinline', 'hot', 'cold', 'unchecked', 'export'),

    function_definition: ($) =>
      seq(
        repeat($.attribute),
        optional($.visibility),
        repeat($.modifier),
        'fn',
        field('name', choice($.identifier, alias(choice('match', 'loop', 'new', 'in', 'from', 'use'), $.identifier))),
        field('parameters', $.parameters),
        optional(seq('->', field('return_type', $._type))),
        $._body,
      ),

    _body: ($) => choice(field('body', $.arrow_body), seq($._newline, optional(field('body', $.block)))),

    arrow_body: ($) => seq('=>', $._simple_statement),

    block: ($) => seq($._indent, repeat1($._statement), $._dedent),

    parameters: ($) =>
      seq('(', optional(seq(commaSep1($.parameter), optional(seq(',', $.variadic)), optional(','))), optional($.variadic), ')'),

    variadic: (_) => '...',

    parameter: ($) =>
      seq(
        field('name', $.identifier),
        optional(seq(':', field('type', $._type), optional(seq('=', field('default', $.expression))))),
      ),

    class_definition: ($) =>
      seq(
        optional($.visibility),
        optional('abstract'),
        'class',
        field('name', $.identifier),
        optional(field('bases', $.base_list)),
        $._newline,
        optional(field('body', $.class_body)),
      ),

    base_list: ($) => seq(choice('is', 'extends', ':'), $._type, repeat(seq(choice(',', 'implements'), $._type))),

    struct_definition: ($) =>
      seq(optional($.visibility), 'struct', field('name', $.identifier), $._newline, optional(field('body', $.class_body))),

    class_body: ($) =>
      seq(
        $._indent,
        repeat1(
          choice(
            $.field_declaration,
            $.function_definition,
            $.property_definition,
            $.operator_definition,
            $.constructor_definition,
          ),
        ),
        $._dedent,
      ),

    field_declaration: ($) =>
      seq(
        optional($.visibility),
        commaSep1(field('name', $.identifier)),
        ':',
        field('type', $._type),
        optional(seq('=', field('default', $.expression))),
        $._newline,
      ),

    property_definition: ($) =>
      seq(
        optional($.visibility),
        'prop',
        field('name', $.identifier),
        optional(field('parameters', $.parameters)),
        '->',
        field('type', $._type),
        $._body,
      ),

    operator_definition: ($) =>
      seq(
        'op',
        field('operator', choice('+', '-', '*', '/', '%', '==', '<')),
        field('parameters', $.parameters),
        optional(seq('->', field('return_type', $._type))),
        $._body,
      ),

    constructor_definition: ($) =>
      seq(optional($.visibility), field('kind', choice('init', 'deinit')), field('parameters', $.parameters), $._body),

    interface_definition: ($) =>
      seq(
        optional($.visibility),
        'interface',
        field('name', $.identifier),
        $._newline,
        optional(field('body', $.interface_body)),
      ),

    interface_body: ($) => seq($._indent, repeat1($.function_definition), $._dedent),

    enum_definition: ($) =>
      seq(
        optional($.visibility),
        'enum',
        field('name', $.identifier),
        $._newline,
        optional(field('body', $.enum_body)),
      ),

    enum_body: ($) => seq($._indent, repeat1(seq(commaSep1($.enum_variant), $._newline)), $._dedent),

    enum_variant: ($) => seq(field('name', $.identifier), optional(seq('=', field('value', $.expression)))),

    const_declaration: ($) =>
      seq(
        optional($.visibility),
        'const',
        field('name', $.identifier),
        optional(seq(':', field('type', $._type))),
        '=',
        field('value', $.expression),
        $._newline,
      ),

    variable_declaration: ($) =>
      seq(
        optional($.visibility),
        field('kind', choice('let', 'var', 'auto')),
        field('name', $.identifier),
        optional(seq(':', field('type', $._type))),
        optional(seq('=', field('value', $.expression))),
        $._newline,
      ),

    use_declaration: ($) =>
      seq('use', field('module', $.dotted_name), optional(seq('as', field('alias', $.identifier))), $._newline),

    from_declaration: ($) =>
      seq(
        'from',
        field('module', $.dotted_name),
        'use',
        choice(alias('*', $.wildcard), commaSep1(field('name', $.identifier))),
        $._newline,
      ),

    dotted_name: ($) => seq($.identifier, repeat(seq('.', $.identifier))),

    type_alias: ($) => seq('type', field('name', $.identifier), '=', field('type', $._type), $._newline),

    extern_declaration: ($) =>
      seq(
        'extern',
        choice(
          seq(
            'fn',
            field('name', $.identifier),
            field('parameters', $.parameters),
            optional(seq('->', field('return_type', $._type))),
            $._newline,
          ),
          seq('struct', field('name', $.identifier), $._newline, optional(field('body', $.class_body))),
        ),
      ),

    test_declaration: ($) => seq('test', field('name', $.string), $._body),

    bench_declaration: ($) => seq('bench', field('name', $.string), $._body),

    tweak_declaration: ($) =>
      seq(
        'tweak',
        field('name', $.identifier),
        optional(seq(':', field('type', $._type))),
        '=',
        field('value', $.expression),
        $._newline,
      ),

    native_directive: ($) => seq(field('kind', choice('link', 'cinclude', 'csource')), field('path', $.string), $._newline),

    // ------------------------------------------------------------ sentencias
    _statement: ($) =>
      choice(
        $._simple_statement,
        $.variable_declaration,
        $.if_statement,
        $.while_statement,
        $.loop_statement,
        $.for_statement,
        $.match_statement,
        $.timer_statement,
        $.repeat_statement,
        $.contract_statement,
        $.swap_statement,
      ),

    _simple_statement: ($) =>
      choice(
        $.return_statement,
        $.break_statement,
        $.continue_statement,
        $.defer_statement,
        $.assignment,
        $.expression_statement,
      ),

    expression_statement: ($) => seq($.expression, $._newline),

    assignment: ($) =>
      seq(
        field('left', $.expression),
        field('operator', choice('=', '+=', '-=', '*=', '/=', '%=', '**=', '&=', '|=', '^=', '<<=', '>>=')),
        field('right', $.expression),
        $._newline,
      ),

    return_statement: ($) => seq('return', optional(field('value', $.expression)), $._newline),
    break_statement: ($) => seq('break', $._newline),
    continue_statement: ($) => seq('continue', $._newline),
    defer_statement: ($) => seq('defer', $._simple_statement),

    if_statement: ($) =>
      prec.right(
        seq(
          'if',
          field('condition', $.expression),
          $._body,
          repeat(field('alternative', $.elif_clause)),
          optional(field('alternative', $.else_clause)),
        ),
      ),

    elif_clause: ($) => seq('elif', field('condition', $.expression), $._body),

    else_clause: ($) => seq('else', $._body),

    while_statement: ($) => seq('while', field('condition', $.expression), $._body),

    loop_statement: ($) => seq('loop', $._body),

    for_statement: ($) =>
      seq(
        'for',
        field('left', $.identifier),
        optional(seq(',', field('left', $.identifier))),
        'in',
        field('right', choice($.expression, $.range)),
        optional(seq('by', field('step', $.expression))),
        $._body,
      ),

    match_statement: ($) =>
      seq('match', field('subject', $.expression), $._newline, $._indent, repeat1($.match_arm), $._dedent),

    match_arm: ($) =>
      seq(
        choice(alias('else', $.wildcard), commaSep1(field('pattern', choice($.expression, $.range)))),
        '=>',
        choice($._simple_statement, seq($._newline, field('body', $.block))),
      ),

    timer_statement: ($) => seq(field('kind', choice('every', 'after')), field('interval', $.expression), $._body),

    repeat_statement: ($) => seq('repeat', field('count', $.expression), $._body),

    contract_statement: ($) =>
      seq(
        field('kind', choice('requires', 'ensures')),
        field('condition', $.expression),
        optional(seq(',', field('message', $.expression))),
        $._newline,
      ),

    swap_statement: ($) => seq('swap', $.expression, ',', $.expression, $._newline),

    range: ($) =>
      prec.left(
        PREC.compare,
        choice(
          seq(field('start', $.expression), field('operator', choice('..', '..=')), optional(field('end', $.expression))),
          seq(field('operator', choice('..', '..=')), field('end', $.expression)),
        ),
      ),

    // ------------------------------------------------------------ tipos
    _type: ($) =>
      choice(
        alias($.identifier, $.type_identifier),
        $.qualified_type,
        $.pointer_type,
        $.list_type,
        $.array_type,
        $.map_type,
        $.function_type,
        $.generic_type,
      ),

    qualified_type: ($) => prec(1, seq(field('module', $.identifier), '.', field('name', $.identifier))),

    pointer_type: ($) => prec.right(seq('*', $._type)),

    list_type: ($) => seq('[', $._type, ']'),

    array_type: ($) => seq('[', $._type, ';', field('size', $.expression), ']'),

    map_type: ($) => seq('{', field('key', $._type), ':', field('value', $._type), '}'),

    function_type: ($) => prec.right(seq('fn', '(', commaSep($._type), ')', optional(seq('->', field('return_type', $._type))))),

    generic_type: ($) =>
      prec(1, seq(
        field('name', alias($.identifier, $.type_identifier)),
        '<',
        commaSep1(choice($._type, $.integer)),
        '>',
      )),

    // ------------------------------------------------------------ expresiones
    expression: ($) =>
      choice(
        $.identifier,
        $.integer,
        $.float,
        $.string,
        $.char,
        $.true,
        $.false,
        $.nil,
        $.list,
        $.map,
        $.parenthesized_expression,
        $.call,
        $.member_access,
        $.safe_access,
        $.index,
        $.unary_expression,
        $.binary_expression,
        $.comparison,
        $.not_expression,
        $.boolean_expression,
        $.is_expression,
        $.cast,
        $.pipe_expression,
        $.conditional_expression,
        $.lambda,
        $.new_expression,
        $.sizeof_expression,
        $.enum_shorthand,
      ),

    parenthesized_expression: ($) => seq('(', $.expression, ')'),

    list: ($) => seq('[', commaSep($.expression), optional(','), ']'),

    map: ($) => seq('{', commaSep($.pair), optional(','), '}'),

    pair: ($) => seq(field('key', $.expression), ':', field('value', $.expression)),

    call: ($) => prec(PREC.postfix, seq(field('function', $.expression), field('arguments', $.arguments))),

    arguments: ($) =>
      seq('(', commaSep(choice($.expression, $.keyword_argument, $.arrow_pair, $._generic_argument)), optional(','), ')'),

    _generic_argument: ($) => $.generic_type,

    keyword_argument: ($) => seq(field('name', $.identifier), ':', field('value', $.expression)),

    arrow_pair: ($) => seq(field('key', $.expression), '=>', field('value', $.expression)),

    member_access: ($) =>
      prec(PREC.postfix, seq(field('object', $.expression), '.', field('field', $._field_name))),

    _field_name: ($) =>
      choice(alias($.identifier, $.field_identifier), alias(choice('match', 'loop', 'new', 'in', 'from', 'use', 'type', 'test'), $.field_identifier)),

    safe_access: ($) =>
      prec.right(
        PREC.postfix,
        seq(
          field('object', $.expression),
          '?.',
          field('field', alias($.identifier, $.field_identifier)),
          optional(field('arguments', $.arguments)),
        ),
      ),

    index: ($) =>
      prec(PREC.postfix, seq(field('object', $.expression), '[', field('index', choice($.expression, $.range)), ']')),

    unary_expression: ($) =>
      prec(PREC.unary, seq(field('operator', choice('-', '~', '&', '*')), field('argument', $.expression))),

    not_expression: ($) => prec(PREC.not, seq('not', field('argument', $.expression))),

    binary_expression: ($) => {
      const table = [
        [prec.left, PREC.coalesce, '??'],
        [prec.left, PREC.bit_or, '|'],
        [prec.left, PREC.bit_xor, '^'],
        [prec.left, PREC.bit_and, '&'],
        [prec.left, PREC.shift, choice('<<', '>>')],
        [prec.left, PREC.add, choice('+', '-')],
        [prec.left, PREC.mul, choice('*', '/', '%')],
        [prec.right, PREC.power, '**'],
      ];
      return choice(
        ...table.map(([fn, p, op]) =>
          // @ts-ignore
          fn(p, seq(field('left', $.expression), field('operator', op), field('right', $.expression))),
        ),
      );
    },

    boolean_expression: ($) =>
      choice(
        prec.left(PREC.and, seq(field('left', $.expression), field('operator', 'and'), field('right', $.expression))),
        prec.left(PREC.or, seq(field('left', $.expression), field('operator', 'or'), field('right', $.expression))),
      ),

    comparison: ($) =>
      prec.left(
        PREC.compare,
        seq(
          field('left', $.expression),
          field('operator', choice('==', '!=', '<', '>', '<=', '>=', 'in', alias(seq('not', 'in'), 'not in'))),
          field('right', choice($.expression, $.range)),
        ),
      ),

    is_expression: ($) =>
      prec.left(PREC.compare, seq(field('left', $.expression), 'is', optional('not'), field('type', $._type))),

    cast: ($) => prec.left(PREC.cast, seq(field('value', $.expression), 'as', field('type', $._type))),

    pipe_expression: ($) =>
      prec.left(PREC.pipe, seq(field('left', $.expression), field('operator', choice('|>', 'then')), field('right', $.expression))),

    conditional_expression: ($) =>
      prec.right(PREC.conditional, seq($.expression, 'if', $.expression, 'else', $.expression)),

    lambda: ($) =>
      prec(
        PREC.lambda,
        seq('fn', field('parameters', $.parameters), optional(seq('->', field('return_type', $._type))), '=>', field('body', $.expression)),
      ),

    new_expression: ($) => prec.right(seq('new', field('type', $._type), optional(field('arguments', $.arguments)))),

    sizeof_expression: ($) => seq('sizeof', '(', field('type', $._type), ')'),

    enum_shorthand: ($) => seq('.', field('name', $.identifier)),

    // ------------------------------------------------------------ literales
    identifier: (_) => /[A-Za-z_À-￿][A-Za-z0-9_À-￿]*/,

    true: (_) => 'true',
    false: (_) => 'false',
    nil: (_) => 'nil',

    integer: (_) =>
      token(
        choice(
          /0[xX][0-9a-fA-F_]+/,
          /0[bB][01_]+/,
          /0[oO][0-7_]+/,
          /[0-9][0-9_]*(kb|mb|gb)?/,
        ),
      ),

    float: (_) =>
      token(
        choice(
          /[0-9][0-9_]*\.[0-9][0-9_]*([eE][+-]?[0-9]+)?(ms|min|s|h|deg|rad|%)?/,
          /[0-9][0-9_]*[eE][+-]?[0-9]+/,
          /[0-9][0-9_]*(ms|min|s|h|deg|rad|%)/,
        ),
      ),

    char: (_) => token(seq("'", choice(/[^'\\\n]/, /\\x[0-9a-fA-F]{2}/, /\\./), "'")),

    string: ($) => seq($.string_start, repeat(choice($.interpolation, $.dollar_interpolation, $.string_content)), $.string_end),

    string_content: ($) => prec.right(repeat1(choice($.escape_interpolation, $.escape_sequence, $._string_content))),

    escape_sequence: (_) => token.immediate(seq('\\', choice(/x[0-9a-fA-F]{2}/, /u\{[0-9a-fA-F]+\}/, /[^xu]/))),

    interpolation: ($) => seq('{', field('expression', $.expression), optional(field('format', $.format_specifier)), '}'),

    format_specifier: (_) => seq(':', token.immediate(/[^}\n"]+/)),

    dollar_interpolation: ($) =>
      choice(
        seq('$(', field('expression', $.expression), ')'),
        alias(token(seq('$', /[A-Za-z_À-￿][A-Za-z0-9_À-￿]*(\.[A-Za-z_À-￿][A-Za-z0-9_À-￿]*)*/)), $.dollar_path),
      ),

    comment: (_) => token(choice(seq('#', /.*/), seq('//', /.*/))),

    line_continuation: (_) => token(seq('\\', choice(seq(optional('\r'), '\n'), '\0'))),
  },
});
