# stage_names.rb -- write the names that the stages of fx_builtin_call_2
# (src/builtin.c) can answer, so that a call skips the other stages.
#
# Usage: ruby tools/stage_names.rb src/*.c > build/stage_names.inc
#
# A stage is a function of the walker that takes the name of a method,
# compares it with names that it knows, and answers 0 for any other name.
# This reads the names from its source: each String literal in the function
# and in the functions that it hands the name to, and the tables of names
# that they read. More names than the stage answers do no harm, since a
# stage with a name of the list runs and answers 0 as before.
#
# A use of the name that this file does not know (a prefix, a lookup in a
# table of the runtime, a function that it does not find) makes the stage
# one that runs for every name (FX_STAGES_ANY). A build with FX_FAST_VERIFY
# also runs each stage that a call skips, and ends the process when it
# answers.

STAGES = %w[fx_singleton_core fx_eval_block fx_hash_core fx_array_hash fx_array_core fx_re_call fx_string_core
            fx_complex_core fx_to_c fx_iter_core fx_core fx_poly_helper].freeze

# These take a name that the stage has compared already: to call the method,
# for the message of an error, or for its Symbol.
AFTER = %w[fx_send fx_send_b fx_send_v fx_no_method fx_no_method_args fx_to_enum fx_name_sym fx_bop_find
           fx_builtin_call fx_builtin_call_1 fx_builtin_call_0 fx_raise_frozen fx_arity_error snprintf].freeze
COMPARE = %w[FX_IS strcmp strlen sizeof].freeze
STRING = /"(?:\\.|[^"\\])*"/

# a table of names: of Strings, or of structs that hold one
TABLE = /\bstatic const (?:struct\s*\w*\s*\{[^{}]*\}|[^;=(){}]*?)\s*\*?\s*(?:const\s+)?(\w+)\[[^=;]*\]\s*=\s*\{(.*?)\};/m

Function = Struct.new(:name, :params, :body)

functions = Hash.new { |h, k| h[k] = [] }
tables = Hash.new { |h, k| h[k] = [] }

def literals(source)
  source.scan(STRING).map { |s| s[1..-2] }
end

ARGV.each do |path|
  source = File.read(path, encoding: "UTF-8")
  # comments go, and strings stay
  source = source.gsub(%r{/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'}m) { |m| m.start_with?("/") ? " " : m }
  source.scan(/^[a-zA-Z_][^\n;{}()]*?(\w+)\(([^;{}]*?)\)\s*\{(\n.*?^\}|[^\n]*\}$)/m) do |name, params, body|
    functions[name] << Function.new(name, params.split(",").map { |x| x[/(\w+)(\[\])?\s*\z/, 1] }, body)
  end
  source.scan(TABLE) { |name, body| tables[name].concat(literals(body)) }
end

# The arguments of the call whose parenthesis is at from.
def arguments(code, from)
  depth = 0
  args = [+""]
  code[from..].each_char do |c|
    if "([{".include?(c)
      depth += 1
      next if depth == 1
    elsif ")]}".include?(c)
      depth -= 1
      return args if depth == 0
    elsif c == "," && depth == 1
      args << +""
      next
    end
    args.last << c
  end
  args
end

# The function whose call holds the byte at of the code, or nil.
def caller_at(code, at)
  depth = 0
  i = at - 1
  while i >= 0
    c = code[i]
    if c == ")" || c == "]"
      depth += 1
    elsif c == "(" || c == "["
      return [c == "(" ? code[0...i][/(\w+)\s*\z/, 1] : nil, i] if depth == 0
      depth -= 1
    elsif depth == 0 && ";{}".include?(c)
      return nil
    end
    i -= 1
  end
  nil
end

# Whether the other side of a comparison is a literal, or an entry of a
# table that names has: one of the file, of the body, or a parameter (given
# has the arguments of the call) that takes one.
def known?(args, param, body, tables, given)
  other = args.map(&:strip).reject { |a| a == param }
  return true if other.empty?   # FX_IS of a name of its own, or strlen and sizeof
  table = other.first[/\A\(*(\w+)/, 1]
  table = given[table] if given.key?(table)
  other.first.start_with?('"') || other.first.start_with?("(\"") || tables.key?(table) ||
    body.scan(TABLE).any? { |name, _| name == table }
end

# Adds to names what the function compares its parameter with, and to
# unknown each use that this file cannot read.
read = lambda do |function, param, names, unknown, seen, given|
  next if seen[[function, param, given]]
  seen[[function, param, given]] = true
  definitions = functions.fetch(function, [])
  unknown << "#{function}: not found" if definitions.empty?
  definitions.each do |f|
    names.concat(literals(f.body))
    tables.each { |table, list| names.concat(list) if f.body.match?(/\b#{table}\b/) }
    # FX_IS compares the variable called name, with no mention of it
    if param == "name"
      f.body.scan(/\bFX_IS\(/) do
        args = arguments(f.body, $~.end(0) - 1)
        unknown << "#{function}: FX_IS(#{args.first})" unless known?(args, param, f.body, tables, given)
      end
    end
    code = f.body.gsub(STRING) { |s| "\"#{"_" * (s.size - 2)}\"" }
    at = 0
    while (m = code.match(/\b#{param}\b/, at))
      i = m.begin(0)
      at = m.end(0)
      # the member or the declaration of a struct, and a letter of a name that was compared
      next if code[0...i].match?(/(->|\.|char \*)\z/) || code[at..].match?(/\A\[/)
      callee, open = caller_at(code, i)
      if callee && COMPARE.include?(callee)
        unless known?(arguments(code, open), param, f.body, tables, given)
          unknown << "#{function}: compares with #{arguments(code, open).join(",")}"
        end
        next
      end
      next if callee && AFTER.include?(callee)
      next if callee && callee.start_with?("sp_")   # the runtime takes it for a message or a Symbol
      position = callee && arguments(code, open).index { |a| a.strip == param }
      target = position && functions.fetch(callee, []).first
      if target && target.params[position]
        passed = target.params.zip(arguments(code, open).map(&:strip)).to_h
        read.call(callee, target.params[position], names, unknown, seen, passed)
      else
        unknown << "#{function}: #{code[[i - 30, 0].max, 60].tr("\n", " ").strip}"
      end
    end
  end
end

any = 0
masks = Hash.new(0)
puts "/* Generated by fluxpinel tools/stage_names.rb. Do not edit. */"
STAGES.each_with_index do |stage, i|
  names = []
  unknown = []
  read.call(stage, "name", names, unknown, {}, {})
  any |= 1 << i unless unknown.empty?
  names.uniq.each { |n| masks[n] |= 1 << i if n.match?(/\A(\w+[?!=]?|[^\w\s%\\.,:;"'(){}]+|%)\z/) }
  puts "#define FX_ST_#{stage} #{1 << i}u"
  unknown.uniq.each { |u| puts "/* #{stage} runs for every name: #{u.gsub("*/", "* /")} */" }
end
puts "#define FX_STAGES_ANY #{any}u"
puts "static const struct { const char *name; unsigned stages; } fx_stage_names[] = {"
masks.keys.sort.each { |n| puts "  { #{n.dump}, #{masks[n]}u }," }
puts "};"
