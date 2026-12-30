# The String kinds of tools/opseq_gen.rb: one table of operations, asked of
# ASCII, multibyte and binary strings, of a string that mostly grows and of
# two strings that share (a copy, a part). What a history reaches that one
# call does not: a string leaving its inline buffer (54 bytes in spinel)
# while a copy or a part of it is alive, character indexes after multibyte
# edits, a length cache after a byte store, an append of the string to
# itself.
#
# The size steered to is the byte size. `S` is a piece of the kind, `X` one
# character of it, `T` a Regexp, `I` a character index the string has now
# (or the one at its end, or one outside), `J` a byte index, `Y` a byte (or
# a code point where the kind appends one), `N` a count, `R` a range of
# character indexes. A and B stay unfrozen and of their kind's encoding: a
# step that would freeze one or leave it invalid is not kept. The binary
# kind asks for no Symbol and no format: a Symbol made of a binary String
# is UTF-8 in spinel, and a format given one is binary even where the
# String is ASCII only ("Multi-encoding strings" in docs/limitations.md).
# to_i, hex and oct read
# a few characters only: a number past the word is a RangeError in spinel's
# default mode (docs/int-overflow.md), which is not the containers'.

module OpSeqGen
  STRING_SIZES = [0, 1, 7, 15, 16, 22, 23, 24, 31, 32, 52, 53, 54, 55, 56, 63, 64, 65, 127, 128, 129, 200].freeze

  def self.string_index(of)
    lambda do |g|
      n = of.call(g.a)
      case g.int(14)
      when 0..4 then n.zero? ? "0" : g.int(n).to_s
      when 5, 6 then n.zero? ? "-1" : (-1 - g.int(n)).to_s
      when 7 then n.to_s
      when 8 then "A.size - 1"
      when 9 then "A.size / 2"
      when 10 then "A.size"
      when 11, 12 then (n + 1 + g.int(3)).to_s
      else (-n - 1 - g.int(2)).to_s
      end
    end
  end

  STRING_CHAR_INDEX = string_index(->(s) { s.is_a?(String) ? s.size : 0 })
  STRING_BYTE_INDEX = lambda do |g|
    n = g.a.is_a?(String) ? g.a.bytesize : 0
    case g.int(10)
    when 0..5 then n.zero? ? "0" : g.int(n).to_s
    when 6 then n.to_s
    when 7 then n.zero? ? "-1" : (-1 - g.int(n)).to_s
    when 8 then "A.bytesize - 1"
    else (n + 1 + g.int(2)).to_s
    end
  end
  STRING_RANGE = lambda do |g|
    i = STRING_CHAR_INDEX.call(g)
    j = STRING_CHAR_INDEX.call(g)
    case g.int(6)
    when 0, 1 then "#{i}..#{j}"
    when 2 then "#{i}...#{j}"
    when 3 then "#{i}.."
    when 4 then "..#{j}"
    else "0..#{j}"
    end
  end

  STRING_OPS = [
    # longer
    ["A << S", w: 10], ["A.concat(S)", w: 2], "A.concat(S, S)", ["A += S", w: 2], "A = A + S", "A *= 2",
    ["A.prepend(S)", w: 3], "A.prepend(S, S)", ["A.insert(I, S)", w: 4], "A << B", "A.concat(B)", "A << A",
    "A.concat(A)", "A.insert(I, A)", "A.prepend(A)", "A.concat(A, A)", "A << Y", "A.replace(A + S)",
    "A = [A, S].join", 'A = format("%s%s", A, S)', 'A = "%s-%s" % [A, S]', "A = A.center(A.size + N, X)",
    "A = A.ljust(A.size + N)", "A = A.rjust(A.size + M, X)", "A = A + A", "A.insert(-1, S)",
    # shorter
    ["A.chop!", w: 3], "A.chomp!", "A.chomp!(S)", ["A.slice!(I)", w: 3], ["A.slice!(I, N)", w: 3], "A.slice!(R)",
    "A.slice!(S)", "A.slice!(T)", "A.clear", "A.strip!", "A.lstrip!", "A.rstrip!", "A.squeeze!", "A.squeeze!(X)",
    "A.delete!(X)", "A.delete_prefix!(S)", "A.delete_suffix!(S)", "A = A[I, N] || A", "A = A.chop",
    "A = A[R].to_s", 'A[I, N] = ""', 'A[R] = ""', "A = A.squeeze", "A = A.strip", 'A.sub!(T, "")',
    'A.gsub!(T, "")', 'A.sub!(S, "")', 'A.gsub!(X, "")', "A = A.delete(X)", "A.slice!(0, A.size / 2)",
    "A = A.byteslice(J, N).to_s", "A = A[0, A.size / 2]", "A.slice!(-1) until A.size <= M",
    # in place
    ["A[I] = S", w: 4], ["A[I, N] = S", w: 3], "A[R] = S", ["A[S] = S", raises: true], "A[T] = S", "A.replace(S)",
    "A.replace(B)", "A.replace(A)", "A.upcase!", "A.downcase!", "A.capitalize!", "A.swapcase!", "A.reverse!",
    "A.succ!", "A.next!", "A.sub!(T, S)", "A.gsub!(T, S)", "A.sub!(S, S)", "A.gsub!(S, S)",
    "A.gsub!(T) { |m| m.upcase }", "A.sub!(T) { |m| m * 2 }", "A.tr!(X, X)", 'A.tr!("a-y", "b-z")',
    "A.tr_s!(X, X)", ["A.setbyte(J, Y)", w: 3], "A.bytesplice(J, N, S)", 'A.force_encoding("UTF-8")',
    'A.encode!("UTF-8")', "A.unicode_normalize!(:nfc)", "A.scrub!", "A, B = B, A", "A = A.dup", "A = +A",
    "A = A.itself", "A = A.to_s", "A = A.to_str", "A = String.new(A)", 'A = A.encode("UTF-8")', "A = A.scrub",
    "A = A.unicode_normalize(:nfd)", "A = A.upcase", "A = A.downcase", "A = A.capitalize", "A = A.swapcase",
    "A = A.reverse", "A = A.succ", "A = A.tr(X, X)", "A = A.squeeze(X)", "A = A.sub(T, S)", "A = A.gsub(T, S)",
    "A = A.gsub(S, S)", "A = A * N", "A = A.chars.reverse.join", "A = A.chars.sort.join",
    "A = A.each_char.to_a.join", "A = A.split(X).join(X)", "A = A.lines.join",
    "A = A.each_grapheme_cluster.to_a.join", "A = A.clone", "A.setbyte(A.bytesize - 1, Y) unless A.empty?",
    "i = 0; while i < A.size; A[i] = A[i]; i += 1; end", "A.size.times { |i| A[i] = A[i].swapcase }",
    "A.each_char.with_index.to_a.each { |c, i| A[i] = c }", "A.gsub!(X) { |m| m + m }",
    # the second string
    "B = A.dup", "B = A.clone", "B = +A", "B = A[I, N] || B", "B = A[R] || B", "B = A.byteslice(J, N) || B",
    "B = A.slice(I, N).to_s", "B = A + S", "B = A.upcase", "B = A.reverse", ["B << S", w: 2], "B.replace(A)",
    "B.clear", "B.prepend(S)", "B << A", "B = A; B << S; B = A.dup", "B = A.chars.first(N).join",
    "B = A.sub(T, S)", "B.upcase!", "B.slice!(0, N)", "B.insert(0, S)", "B.concat(A, A)", "B = A[0, 3].to_s",
    "B = A[-3, 3].to_s", "B = A.chars.last(N).join", "B = String.new(A)", "B.chop!", "B.reverse!",
    # read
    "A.size", "A.length", "A.bytesize", "A.empty?", ["A[I]", w: 3], "A[I, N]", "A[R]", "A[S]", "A[T]",
    "A.slice(I)", "A.slice(I, N)", "A.byteslice(J)", "A.byteslice(J, N)", "A.getbyte(J)", "A.bytes", "A.chars",
    "A.codepoints", "A.each_char.to_a", "A.each_byte.to_a", "A.each_grapheme_cluster.to_a", "A.lines",
    "A.each_line.to_a", "A.index(S)", "A.index(S, I)", "A.index(T)", "A.rindex(S)", "A.rindex(S, I)",
    "A.byteindex(S)", "A.byterindex(S)", "A.include?(S)", "A.start_with?(S)", "A.end_with?(S)",
    "A.start_with?(T)", "A.count(X)", 'A.count("a-z")', 'A.count("^a-z")', "A.scan(T)", "A.scan(S)",
    "A.match?(T)", "A =~ T", "A.match(T).to_a", "A.partition(S)", "A.rpartition(S)", "A.partition(T)",
    "A.split", "A.split(S)", "A.split(T)", "A.split(X, 2)", 'A.split("")', "A.upcase", "A.downcase",
    "A.capitalize", "A.swapcase", "A.reverse", "A.succ", "A.next", "A.strip", "A.lstrip", "A.rstrip", "A.chomp",
    "A.chop", "A.chomp(S)", "A.chr", "A.squeeze", "A.squeeze(X)", "A.delete(X)", "A.tr(X, X)",
    'A.tr("a-y", "b-z")', "A.tr_s(X, X)", "A.sub(T, S)", "A.gsub(T, S)", "A.gsub(T) { |m| m.upcase }",
    "A.gsub(S, S)", "A.center(N + A.size, X)", "A.ljust(N + A.size)", "A.rjust(N + A.size, X)", "A * N",
    "A + S", "A + B", "A == B", "A != B", "A.eql?(B)", "A.equal?(A)", "A.equal?(B)", "A <=> B", "A.casecmp(B)",
    "A.casecmp?(B)", "A == S", "A <=> S", "A.between?(S, S)", "A.hash == A.dup.hash",
    "(A.hash == B.hash) == A.eql?(B)", "A.frozen?", "A.encoding", "A.valid_encoding?", "A.ascii_only?",
    "A.unicode_normalized?", "A.inspect", "A.dump", "A.dump.undump == A", "A.to_s", "A.to_str", "A.to_sym",
    "A.to_sym.to_s == A", "A[0, 12].to_s.to_i", "A.to_f", "A[0, 9].to_s.to_i(16)", "A[0, 9].to_s.hex", "A[0, 12].to_s.oct", ["A.ord", raises: true], "A.sum",
    'A.unpack("C*")', 'A.unpack("U*")', 'A.unpack1("a3")', "A.b", "A.b.encoding", "A.scrub",
    'A.encode("UTF-8")', 'A.encode("UTF-16LE").bytesize', 'A.dup.force_encoding("BINARY").size',
    "A.unicode_normalize(:nfc)", "A.unicode_normalize(:nfd).size", "A.chars.tally", "A.chars.uniq.size",
    "A.chars.sort.join", "A.chars.each_slice(M).map(&:join)", "A.bytes.sum", "A.squeeze.size",
    "A.each_line(chomp: true).to_a", "A.lines(X)", "A.start_with?(A)", "A.include?(A)", "A.index(A)",
    "A.end_with?(B)", "A.delete_prefix(S)", "A.delete_suffix(S)", "A.casecmp(S)", 'format("%5s|%-5s|", A, B)',
    'format("%p", A)', '"%s" % A', '"%-10s|" % A', '"%.3s" % A', "A.reverse.reverse == A", "A.dup << S",
    "A.dup.concat(B)", "A.dup.clear", "A.dup.replace(B)", "(A + B).size == A.size + B.size", "(A * 2).size",
    "A.bytes.size == A.bytesize", "A.chars.size == A.size", "A.chars.join == A", 'A.bytes.pack("C*") == A.b',
    "A.each_char.to_a.reverse.join == A.reverse", "A.chars.first", "A.chars.last", "A[0]", "A[-1]",
    "A.slice(0, 3)", "A.slice(-3, 3)", "A[A.size / 2, 2]", "A.each_char.with_index.map { |c, i| c * (i % 2 + 1) }.join",
    "A.sum % 256", "A.codepoints.sum", "A.bytes.first(N)", "A.bytes.last(N)", "A.length == A.chars.length",
    "A.index(X)", "A.rindex(X)", "A.count(X) == A.chars.count(X)", "A.to_sym.inspect", "A.upcase.downcase == A.downcase",
    "A.center(20, X).size", "A.ljust(20).rstrip == A.rstrip", "A.dup.prepend(S).start_with?(S)", "A.encoding.name",
    "A.byteslice(0, A.bytesize) == A", "A.getbyte(0)", "A.getbyte(-1)", "A.then { |s| s.size }",
  ].freeze

  ASCII_TEXT = ("The quick brown fox jumps over the lazy dog. 0123456789 ABC xyz!? " * 5).freeze
  UTF8_TEXT = ("né日本語 ß😀e\u0301Ωa b é" * 20).freeze

  # name => [S pieces, X chars, T regexps, Y, text an initial value is cut from, what a string must be,
  #          own templates (ahead of the table, so their weights win)]
  STRING_KINDS = {
    "ascii" => [['"a"', '"bc"', '""', '" "', '"xyz"', '"Hello"', '"0"', '"12"', '"\n"', '"a-b"', '"l"', '"e e"',
                 '"abcdefghijklmnopqrstuvwxyz0123456789"', '"  pad  "', '"AbC"', '"zz"', '"9"'],
                ['"a"', '"b"', '" "', '"z"', '"0"', '"-"', '"l"', '"e"', '"o"'],
                ["/a/", "/[aeiou]/", "/\\d+/", "/\\s+/", "/./", "/b+/", "/\\w+/", "/^./", "/.$/", "/(a|b)c?/", "/[^a-z]/", "/o/i"],
                ->(g) { g.pick([97 + g.int(26), 32, 48 + g.int(10), 65 + g.int(26)]) }, ASCII_TEXT,
                ->(s) { s.encoding == Encoding::UTF_8 && s.ascii_only? }, []],
    "utf8" => [['"é"', '"日本"', '"ß"', '"aé"', '"😀"', "\"e\\u0301\"", '"ñ"', '""', '"a"', '"Ω"', '"語"', '" "', '"ab"',
                '"éééééééééééééééééééé"', '"日本語のテキスト"'],
               ['"é"', '"日"', '"a"', '"ß"', '"😀"', '"Ω"', '" "', '"本"'],
               ["/é/", "/[日本]/", "/./", "/[a-zé]+/", "/日+/", "/\\s/", "/[^a]/", "/ß|Ω/", "/.$/", "/^./"],
               ->(g) { g.pick([233, 0x65e5, 0x1F600, 97, 0x3a9, 0xdf, 32]) }, UTF8_TEXT,
               ->(s) { s.encoding == Encoding::UTF_8 && s.valid_encoding? },
               ["A.each_char.map(&:bytesize)", "A.chars.map(&:ord)", "A.codepoints.pack(\"U*\") == A",
                "A = A.unpack(\"U*\").pack(\"U*\")", "A.each_grapheme_cluster.map(&:size)", "A.byteslice(0, 2).valid_encoding?",
                "A.bytes.size - A.size", "A.chars.select { |c| c.bytesize > 1 }.size", "A.unicode_normalize(:nfc) == A",
                "A.scan(/\\X/).size", "A.b.size", "A.encode(\"UTF-16BE\").bytes.first(4)", "A.chars.map(&:ascii_only?)",
                "A.index(X, I)", "A.byteindex(X)", "A[I].to_s.bytesize"]],
    "binary" => [['"\xFF".b', '"\x00".b', '"ab".b', '"\xE3\x81\x82".b', '"\x80\x81".b', '"".b', '"z".b', '"\x00\x00".b',
                  '"0123456789abcdef0123456789abcdef".b', '"\xC3".b', '"\n".b'],
                 ['"a".b', '"z".b', '"\xFF".b', '"\x00".b', '"b".b'],
                 ["/a/", "/[a-z]+/", "/b/", "/z+/", "/\\d/"],
                 ->(g) { g.int(256) }, ASCII_TEXT,
                 ->(s) { s.encoding == Encoding::BINARY },
                 [["A.setbyte(J, Y)", w: 6], "A = A.bytes.pack(\"C*\")", "A.bytes.map { |x| x ^ 255 }.pack(\"C*\")",
                  "A.unpack(\"n*\")", "A.unpack(\"N*\")", "A.unpack(\"H*\")", "A = [A].pack(\"m\").unpack1(\"m\")",
                  "A.unpack1(\"H*\").size", "A.bytes.max", "A.bytes.min", "A.count(\"\\x00\".b)", "A.index(\"\\xFF\".b)",
                  "A.each_byte.select(&:zero?).size", "A = A.b", "A.ascii_only?", "A.dup.force_encoding(\"UTF-8\").valid_encoding?",
                  "A.dup.force_encoding(\"UTF-8\").scrub.size", "A.bytes.each_slice(M).map(&:sum)", "A << Y.chr",
                  "A.getbyte(J).to_i + 1", "A.byteslice(J, N).to_s.bytes"]],
    "grow" => [['"a"', '"bc"', '"0123456789"', '"é"', '"日本"', '" "', '"xyzxyzxyzxyzxyzxyzxyz"', '""', '"\n"', '"-"'],
               ['"a"', '"b"', '" "', '"é"', '"-"'],
               ["/a/", "/./", "/\\d+/", "/é/", "/-/"],
               ->(g) { g.pick([97 + g.int(26), 233, 0x65e5, 48 + g.int(10)]) }, ASCII_TEXT,
               ->(s) { s.encoding == Encoding::UTF_8 && s.valid_encoding? },
               [["A << S", w: 40], ["A << X", w: 20], ["A.concat(S, S)", w: 8], ["A << S << S", w: 8], ["A += S", w: 6],
                ["A << A.size.to_s", w: 6], ["A << B", w: 4], ["B = A.dup", w: 4], ["B << S", w: 6], ["A << Y", w: 6],
                ["A.insert(I, S)", w: 6], ["A.prepend(S)", w: 6], ["A.chop!", w: 6], ["A.slice!(I, N)", w: 6],
                "A << A.size.to_s + \":\"", "A << A[0, 3].to_s", "A << A.reverse", "A.concat(A[I, N].to_s)", "3.times { |i| A << i.to_s }",
                "A << (A.size.even? ? X : S)", "A << S * 3", "A << S.upcase", "A << format(\"%03d\", A.size)",
                "A << \"\\n\" unless A.end_with?(\"\\n\")", "x = A.dup; A << x unless x.size > 60"]],
    "shared" => [['"a"', '"bc"', '"é"', '""', '"0123456789"', '"日本語"', '" "', '"shared text beyond the inline buffer size, 54 bytes"'],
                 ['"a"', '"e"', '" "', '"é"', '"s"'],
                 ["/a/", "/./", "/e+/", "/\\s/", "/[a-z]+/"],
                 ->(g) { g.pick([97 + g.int(26), 32, 233]) }, ASCII_TEXT,
                 ->(s) { s.encoding == Encoding::UTF_8 && s.valid_encoding? },
                 [["B = A.dup", w: 12], ["B = A[I, N] || B", w: 12], ["B = A.byteslice(J, N) || B", w: 6], ["B = A[R] || B", w: 8],
                  ["B = A.clone", w: 4], ["B = +A", w: 4], ["B = String.new(A)", w: 4], ["B << S", w: 12], ["A << S", w: 12],
                  ["B[I] = S", w: 6], ["A[I] = S", w: 6], ["B.upcase!", w: 4], ["A.upcase!", w: 4], ["B.clear", w: 3],
                  ["A.slice!(I, N)", w: 6], ["B.slice!(0, N)", w: 6], ["A.setbyte(J, Y)", w: 4], ["B.replace(A)", w: 4],
                  ["A.replace(B)", w: 4], ["A, B = B, A", w: 4], "B = A[0, A.size]; A << S", "B = A[1..].to_s; A.clear",
                  "B = A.dup; A.reverse!", "B = A.dup; B.reverse!", "x = A[I, N]; A << S; B = x unless x.nil?",
                  "x = A.dup; A.upcase!; B = x", "B = A.byteslice(0, A.bytesize).to_s; B << S", "B = A.slice(0, 60).to_s; A.insert(0, S)",
                  "x = A.chars; A.clear; B = x.join", "B = A * 2; A.chop!", "B = A + \"\"; A << S",
                  "x = A.lines; A << S; B = x.join", "x = A.split(X); A.prepend(S); B = x.join(X)",
                  "x = A.partition(X); A.clear; B = x.join", "B = A.sub(X, S); A.upcase!", "A.equal?(B)", "A == B"]],
  }.freeze

  def self.string_inits(name, text, pieces)
    cut = ->(g) { text.byteslice(0, g.pick(STRING_SIZES)).scrub("") }
    made = case name
           when "binary"
             [->(g) { ["#{cut.call(g).inspect}.b", '"".b'] }, ->(_) { ["String.new", '"ab".b'] },
              ->(g) { ["String.new(capacity: #{g.int(1..100)})", "String.new"] },
              ->(g) { ["[#{Array.new(g.int(0..60)) { g.int(256) }.join(', ')}].pack(\"C*\")", '"\xFF".b'] }]
           when "grow"
             [->(_) { ['+""', '+""'] }, ->(g) { ["String.new(\"\", capacity: #{g.int(1..200)})", '+""'] },
              ->(_) { ['"".dup', '+"b"'] }, ->(g) { ["+#{text.byteslice(0, g.int(0..24)).inspect}", '+""'] }]
           else
             [->(g) { ["+#{cut.call(g).inspect}", "+#{g.pick(pieces)}"] }, ->(g) { ["String.new(#{cut.call(g).inspect})", '+""'] },
              ->(g) { ["#{cut.call(g).inspect}.dup", "+#{g.pick(pieces)}"] }, ->(_) { ['+""', '+"b"'] },
              ->(g) { ["#{g.pick(pieces.first(4))} * #{g.int(0..20)}", '+""'] }]
           end
    made + made.first(2)
  end

  STRING_KINDS.each do |name, (pieces, chars, regexps, byte, text, ok, own)|
    kind "str_#{name}", family: "string",
         inits: string_inits(name, text, pieces),
         ops: (own + STRING_OPS).uniq { |o| o.is_a?(Array) ? o[0] : o }
                                 .reject { |o| name == "binary" && (o.is_a?(Array) ? o[0] : o).match?(/to_sym|format\(|" % /) },
         draws: {
           "S" => ->(g) { g.pick(pieces) }, "X" => ->(g) { g.pick(chars) }, "T" => ->(g) { g.pick(regexps) },
           "Y" => byte, "I" => STRING_CHAR_INDEX, "J" => STRING_BYTE_INDEX, "R" => STRING_RANGE,
           "N" => ->(g) { g.int(0..4) }, "M" => ->(g) { g.int(1..4) },
         },
         measure: ->(a) { a.is_a?(String) ? a.bytesize : 0 }, sizes: STRING_SIZES,
         invariant: lambda { |a, b|
           [a, b].all? { |s| s.is_a?(String) && !s.frozen? && ok.call(s) && s.bytesize <= 280 }
         }
  end
end
