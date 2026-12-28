# gem: racc 1.8.1
require "racc/parser"
require "stringio"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError, NotImplementedError => e
  puts "#{name}: #{e.class}: #{e.message}"
end

p Racc::Parser::Racc_Runtime_Type, Racc::Parser.racc_runtime_type, Racc::Parser::Racc_Runtime_Version, Racc::VERSION
p Racc::Parser::Racc_Main_Parsing_Routine, Racc::Parser::Racc_YY_Parse_Method, Racc::Parser::Racc_Runtime_Core_Version_C.size
p Racc::ParseError.superclass, ParseError.equal?(Racc::ParseError)

# what racc generates from a grammar of a calculator: next_token, actions, precedence, error recovery
class CalcParser < Racc::Parser

  attr_reader :seen, :errors
  def initialize(debug = nil)
    @vars = {}
    @seen = 0
    @errors = []
    if debug
      @yydebug = true
      @racc_debug_out = debug
    end
  end
  def parse(text)
    @tokens = tokens_of(text)
    do_parse
  end
  def tokens_of(text)
    tokens = text.scan(/\d+|[a-z]\w*|[^ ]/m).map do |s|
      case s
      when /\A\d/ then [:NUMBER, s.to_i]
      when /\A[a-z]/ then [:NAME, s]
      else [s, s]
      end
    end
    tokens << [false, "$end"]
  end
  def next_token = @tokens.shift
  def on_error(t, val, stack)
    @errors << "#{token_to_str(t)} #{val.inspect} after #{stack.size}"
  end
##### State transition tables begin ###

racc_action_table = [
     2,     7,    15,    16,    15,    16,     9,    10,     5,     6,
    11,     8,    15,    16,    13,    14,    15,    16,    13,    14,
    17,    27,    12,    15,    16,    13,    14,    18,    21,    28,
     9,    10,    20,   nil,   nil,     8,     9,    10,    20,   nil,
   nil,     8,     9,    10,    20,   nil,   nil,     8,     9,    10,
    20,   nil,   nil,     8,     9,    10,    20,   nil,   nil,     8,
     9,    10,    20,   nil,   nil,     8 ]

racc_action_check = [
     1,     1,    22,    22,    23,    23,     1,     1,     1,     1,
     2,     1,    19,    19,    19,    19,     4,     4,     4,     4,
     5,    19,     4,    26,    26,    26,    26,     7,     9,    26,
     8,     8,     8,   nil,   nil,     8,    13,    13,    13,   nil,
   nil,    13,    14,    14,    14,   nil,   nil,    14,    15,    15,
    15,   nil,   nil,    15,    16,    16,    16,   nil,   nil,    16,
    17,    17,    17,   nil,   nil,    17 ]

racc_action_pointer = [
   nil,     0,    10,   nil,    13,    10,   nil,    18,    24,    21,
   nil,   nil,   nil,    30,    36,    42,    48,    54,   nil,     9,
   nil,   nil,    -1,     1,   nil,   nil,    20,   nil,   nil ]

racc_action_default = [
    -2,   -15,   -15,    -1,   -15,   -14,    -5,   -15,   -15,   -15,
   -13,    29,    -3,   -15,   -15,   -15,   -15,   -15,    -6,   -15,
   -14,   -12,    -7,    -8,    -9,   -10,   -15,   -11,    -4 ]

racc_goto_table = [
     4,     1,     3,   nil,   nil,   nil,   nil,    19,   nil,   nil,
   nil,   nil,    22,    23,    24,    25,    26 ]

racc_goto_check = [
     3,     1,     2,   nil,   nil,   nil,   nil,     3,   nil,   nil,
   nil,   nil,     3,     3,     3,     3,     3 ]

racc_goto_pointer = [
   nil,     1,     1,    -1 ]

racc_goto_default = [
   nil,   nil,   nil,   nil ]

racc_reduce_table = [
  0, 0, :racc_error,
  2, 14, :_reduce_1,
  0, 14, :_reduce_2,
  2, 15, :_reduce_3,
  4, 15, :_reduce_4,
  1, 15, :_reduce_5,
  2, 15, :_reduce_6,
  3, 16, :_reduce_7,
  3, 16, :_reduce_8,
  3, 16, :_reduce_9,
  3, 16, :_reduce_10,
  3, 16, :_reduce_11,
  2, 16, :_reduce_12,
  1, 16, :_reduce_none,
  1, 16, :_reduce_14 ]

racc_reduce_n = 15

racc_shift_n = 29

racc_token_table = {
  false => 0,
  :error => 1,
  :UMINUS => 2,
  "*" => 3,
  "/" => 4,
  "+" => 5,
  "-" => 6,
  :NUMBER => 7,
  :NAME => 8,
  "\n" => 9,
  "=" => 10,
  "(" => 11,
  ")" => 12 }

racc_nt_base = 13

racc_use_result_var = true

Racc_arg = [
  racc_action_table,
  racc_action_check,
  racc_action_default,
  racc_action_pointer,
  racc_goto_table,
  racc_goto_check,
  racc_goto_default,
  racc_goto_pointer,
  racc_nt_base,
  racc_reduce_table,
  racc_token_table,
  racc_shift_n,
  racc_reduce_n,
  racc_use_result_var ]
Ractor.make_shareable(Racc_arg) if defined?(Ractor)

Racc_token_to_s_table = [
  "$end",
  "error",
  "UMINUS",
  "\"*\"",
  "\"/\"",
  "\"+\"",
  "\"-\"",
  "NUMBER",
  "NAME",
  "\"\\n\"",
  "\"=\"",
  "\"(\"",
  "\")\"",
  "$start",
  "program",
  "line",
  "exp" ]
Ractor.make_shareable(Racc_token_to_s_table) if defined?(Ractor)

Racc_debug_parser = true

##### State transition tables end #####

# reduce 0 omitted

def _reduce_1(val, _values, result)
 result << val[1] if val[1]
    result
end

def _reduce_2(val, _values, result)
 result = []
    result
end

def _reduce_3(val, _values, result)
 @seen += 1; result = val[0]
    result
end

def _reduce_4(val, _values, result)
 @vars[val[0]] = val[2]; result = nil
    result
end

def _reduce_5(val, _values, result)
 result = nil
    result
end

def _reduce_6(val, _values, result)
 yyerrok; result = :error
    result
end

def _reduce_7(val, _values, result)
 result = val[0] + val[2]
    result
end

def _reduce_8(val, _values, result)
 result = val[0] - val[2]
    result
end

def _reduce_9(val, _values, result)
 result = val[0] * val[2]
    result
end

def _reduce_10(val, _values, result)
 yyerror if val[2] == 0; result = val[0] / val[2]
    result
end

def _reduce_11(val, _values, result)
 result = val[1]
    result
end

def _reduce_12(val, _values, result)
 result = -val[1]
    result
end

# reduce 13 omitted

def _reduce_14(val, _values, result)
 result = @vars.fetch(val[0]) { raise KeyError, "no #{val[0]}" }
    result
end

def _reduce_none(val, _values, result)
  val[0]
end

end   # class CalcParser

# ... and with no_result_var, for tokens an iterator yields
class PairParser < Racc::Parser

  def initialize(source, stop = false) = (@source, @stop = source, stop)
  def parse = yyparse(@source, :each_token)
##### State transition tables begin ###

racc_action_table = [
     3,     6,     3,     8,     3,     8,     3,     8,    11,    12,
     4,    10,    13 ]

racc_action_check = [
     3,     3,    12,     3,    13,    12,     0,    13,     5,     5,
     1,     4,     8 ]

racc_action_pointer = [
     4,    10,   nil,    -2,    11,     5,   nil,   nil,     6,   nil,
   nil,   nil,     0,     2,   nil,   nil ]

racc_action_default = [
    -9,    -9,    -1,    -9,    -9,    -9,    -3,    -4,    -6,    -8,
    16,    -2,    -9,    -9,    -5,    -7 ]

racc_goto_table = [
     7,     1,     2,     5,   nil,   nil,   nil,   nil,   nil,    14,
    15 ]

racc_goto_check = [
     4,     1,     2,     3,   nil,   nil,   nil,   nil,   nil,     4,
     4 ]

racc_goto_pointer = [
   nil,     1,     2,     0,    -3 ]

racc_goto_default = [
   nil,   nil,     9,   nil,   nil ]

racc_reduce_table = [
  0, 0, :racc_error,
  1, 8, :_reduce_1,
  3, 9, :_reduce_2,
  2, 9, :_reduce_3,
  1, 10, :_reduce_4,
  3, 10, :_reduce_5,
  1, 11, :_reduce_6,
  3, 11, :_reduce_7,
  1, 11, :_reduce_8 ]

racc_reduce_n = 9

racc_shift_n = 16

racc_token_table = {
  false => 0,
  :error => 1,
  "[" => 2,
  "]" => 3,
  "," => 4,
  :WORD => 5,
  ":" => 6 }

racc_nt_base = 7

racc_use_result_var = false

Racc_arg = [
  racc_action_table,
  racc_action_check,
  racc_action_default,
  racc_action_pointer,
  racc_goto_table,
  racc_goto_check,
  racc_goto_default,
  racc_goto_pointer,
  racc_nt_base,
  racc_reduce_table,
  racc_token_table,
  racc_shift_n,
  racc_reduce_n,
  racc_use_result_var ]
Ractor.make_shareable(Racc_arg) if defined?(Ractor)

Racc_token_to_s_table = [
  "$end",
  "error",
  "\"[\"",
  "\"]\"",
  "\",\"",
  "WORD",
  "\":\"",
  "$start",
  "target",
  "list",
  "items",
  "item" ]
Ractor.make_shareable(Racc_token_to_s_table) if defined?(Ractor)

Racc_debug_parser = false

##### State transition tables end #####

# reduce 0 omitted

def _reduce_1(val, _values)
 yyaccept if @stop; val[0]
end

def _reduce_2(val, _values)
 val[1]
end

def _reduce_3(val, _values)
 []
end

def _reduce_4(val, _values)
 [val[0]]
end

def _reduce_5(val, _values)
 val[0] << val[2]
end

def _reduce_6(val, _values)
 val[0]
end

def _reduce_7(val, _values)
 {val[0] => val[2]}
end

def _reduce_8(val, _values)
 val[0]
end

def _reduce_none(val, _values)
  val[0]
end

end   # class PairParser

calc = CalcParser.new
p calc.parse("1 + 2 * 3\n(1 + 2) * 3\nx = 10\nx * x - 1\n\n-4 / 2\n"), calc.seen, calc.errors
p calc.parse("1 +\n2 * 5\n3 3\n) 4 (\n7\n"), calc.seen, calc.errors
p calc.parse("8 / 0\n6 / 2\n"), calc.errors.last
p calc.parse(""), calc.parse("9")
try("raise in an action") { calc.parse("1\nnope\n2\n") }
try("a big sum") { calc.parse("#{(1..300).to_a.join(" + ")}\n#{"(" * 80}5#{")" * 80}\n") }
debug = StringIO.new
p CalcParser.new(debug).parse("1 + 2 2\n3\n")
puts debug.string

class Words
  def initialize(text) = @text = text
  def each_token
    @text.scan(/[a-z]+|[\[\]:,]/) { |s| yield s.match?(/[a-z]/) ? [:WORD, s] : [s, s] }
    yield [false, nil]
  end
end
p PairParser.new(Words.new("[a, b: c, [d, e: [f, []]], g: h: i]")).parse
p PairParser.new(Words.new("[]")).parse
try("accept before the end") { PairParser.new(Words.new("[a]"), true).parse }
["[a b]", "[a", "]", ""].each { |s| try(s) { PairParser.new(Words.new(s)).parse } }

class BadTokens
  def initialize(*tokens) = @tokens = tokens
  def each_token = @tokens.each { |t| yield t }
end
OPEN, CLOSE = ["[", "["], ["]", "]"]
try("no end") { PairParser.new(BadTokens.new(OPEN, CLOSE)).parse }
try("after the end") { PairParser.new(BadTokens.new(OPEN, CLOSE, [false, 1], [:WORD, "x"])).parse }
try("not an Array") { PairParser.new(BadTokens.new(OPEN, 3)).parse }
try("three") { PairParser.new(BadTokens.new(OPEN, [1, 2, 3])).parse }
try("nil is the end") { PairParser.new(BadTokens.new(OPEN, CLOSE, nil)).parse }
try("unknown token") { PairParser.new(BadTokens.new([:NOPE, 1])).parse }

# a parser without tokens, and one that raises its own error
class Mute < CalcParser
  def next_token = Racc::Parser.instance_method(:next_token).bind_call(self)
end
try("next_token") { Mute.new.parse("1\n") }
class Strict < CalcParser
  def on_error(t, val, stack) = raise(Racc::ParseError, "line #{seen + 1}: unexpected #{token_to_str(t)}")
end
try("on_error") { Strict.new.parse("1\n2 +\n") }
class Iterated < PairParser
  def each_token
    yield ["[", "["]
    yield [:WORD, @source]
    yield ["]", "]"]
    yield [false, "$"]
  end
  def parse = yyparse(self, :each_token)
end
p Iterated.new("own").parse

total = 0
200.times { |i| total += calc.parse("#{i} * 2 + 1\n")[0] }
p total
