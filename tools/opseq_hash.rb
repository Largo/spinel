# The Hash kinds of tools/opseq_gen.rb: one table of operations, asked of
# hashes with String, Symbol, Integer, Float, Array and mixed keys, with
# String and nested values, with a default value, a default proc and
# compare_by_identity. What a history reaches that one call does not: the
# order after the newest, the oldest or a middle key is deleted, a deleted
# key put back, the table growing and shrinking across its sizes, a delete
# while the hash is walked, a default proc that stores.
#
# A key `K` is one the hash has now (any, the newest, the oldest, the middle
# one) or one of the kind's pool, a small part of which the cases draw most
# keys from so that they hit. Blocks take `k` and `v`: `F` is a value of the
# kind from them, `P` a condition, `C` a sort key, `G` a key of the kind from
# `k`. A template that needs one key twice takes it into a variable first
# (`k = K; ...`), since every placeholder is drawn apart.

module OpSeqGen
  # A key the hash `g.a` holds, or one of the pools (`few` a handful, `many`
  # enough to grow the table).
  def self.hash_key(few, many)
    lambda do |g|
      keys = g.a.is_a?(Hash) ? g.a.keys : []
      n = g.int(13)
      if n < 6 && !keys.empty?
        g.lit(case n
              when 0..2 then g.pick(keys)
              when 3 then keys.last
              when 4 then keys.first
              else keys[keys.size / 2]
              end)
      elsif n < 10 then g.pick(few)
      else g.pick(many)
      end
    end
  end

  def self.hash_lit(g, keys, value, n)
    "{#{keys.shuffle(random: g.rng).first(n).map { |k| "#{k} => #{value.call(g)}" }.join(', ')}}"
  end

  HASH_OPS = [
    # more keys
    ["A[K] = V", w: 10], ["A.store(K, V)", w: 2], "A[K] ||= V", "A.merge!(L)", "A.update(L)", "A.merge!(B)",
    "A.update(B)", "A.merge!(L) { |k, x, y| x }", "A.merge!(B) { |k, x, y| y }", "A = A.merge(L)",
    "A.merge!(L, L)", "A.replace(B)", "A.replace(L)", "A.replace(A)", "A.merge!(A)",
    # fewer keys
    ["A.delete(K)", w: 8], "A.delete(K) { |k| V }", ["A.shift", w: 3], "A.clear", "A.delete_if { |k, v| P }",
    "A.reject! { |k, v| P }", "A.select! { |k, v| P }", "A.keep_if { |k, v| P }", "A.filter! { |k, v| P }",
    "A.compact!", "A.shift while A.size > N", "A = A.reject { |k, v| P }", "A = A.select { |k, v| P }",
    "A = A.slice(K, K)", "A = A.except(K)", "A.delete(A.keys.last) unless A.empty?",
    "A.delete(A.keys.first) unless A.empty?", "A.delete(A.keys[A.size / 2]) unless A.empty?",
    "A.each { |k, v| A.delete(k) if P }", "A.keys.each { |k| A.delete(k) if A[k] == V }",
    "k = K; x = A.delete(k); A[k] = x unless x.nil?", "k = K; A.delete(k); A[k] = V",
    "A = A.first(N).to_h", "A = A.drop(N).to_h",
    # in place
    "A.transform_values! { |v| F }", "A.transform_keys! { |k| G }", "A.rehash", "A.each { |k, v| A[k] = F }",
    "A.each_key { |k| A[k] = V }", "A.each_pair { |k, v| A[k] = v }", "A = A.sort.to_h",
    "A = A.sort_by { |k, v| [C, k] }.to_h", "A = A.to_a.reverse.to_h", "A, B = B, A", "A = A.dup", "A = A.to_h",
    "A = Hash[A.to_a]", "A = A.each_with_object({}) { |(k, v), h| h[k] = v }", "A = A.transform_keys { |k| G }",
    "A = A.transform_values { |v| F }", "A = A.to_h { |k, v| [k, F] }", "A = A.compact",
    "A = A.merge(B) { |k, x, y| x }", "A = A.min_by(N) { |k, v| [C, k] }.to_h",
    # the second hash
    "B = A.dup", "B = A.clone", "B = A.merge(L)", "B = A.select { |k, v| P }", "B = A.reject { |k, v| P }",
    ["B[K] = V", w: 2], "B.delete(K)", "B.clear", "B.merge!(A)", "B.replace(A)", "A.each { |k, v| B[k] = v }",
    "B = A.slice(K, K, K)", "B = A.except(K, K)", "B = A.transform_values { |v| F }",
    "B = A.filter_map { |k, v| [k, v] if P }.to_h", "B = A.first(N).to_h", "B = A.to_a.to_h", "B.shift",
    "B = A; B[K] = V; B = A.dup",
    # read
    "A.size", "A.length", "A.empty?", "A.count", "A.any?", "A.none?", ["A[K]", w: 5], "A.fetch(K, V)",
    ["A.fetch(K)", raises: true], "A.fetch(K) { |k| V }", "A.dig(K)", "A.key?(K)", "A.has_key?(K)",
    "A.include?(K)", "A.member?(K)", "A.value?(V)", "A.has_value?(V)", "A.key(V)", "A.keys", "A.values",
    "A.to_a", "A.values_at(K, K)", "A.fetch_values(K) { |k| V }", ["A.fetch_values(K, K)", raises: true],
    "A.assoc(K)", "A.rassoc(V)", "A.first", "A.first(N)", "A.each_pair.to_a", "A.each_with_index.to_a",
    "A.each_with_index.map { |(k, v), i| [i, k] }", "A.map { |k, v| [k, v] }", "A.map { |k, v| k }",
    "A.flat_map { |k, v| [k, v] }", "A.collect { |k, v| v }", "A.select { |k, v| P }", "A.filter { |k, v| P }",
    "A.reject { |k, v| P }", "A.partition { |k, v| P }", "A.group_by { |k, v| C }", "A.find { |k, v| P }",
    "A.detect { |k, v| P }", "A.find_all { |k, v| P }", "A.count { |k, v| P }", "A.any? { |k, v| P }",
    "A.all? { |k, v| P }", "A.none? { |k, v| P }", "A.sum { |k, v| 1 }", "A.min_by { |k, v| C }",
    "A.max_by { |k, v| C }", "A.sort_by { |k, v| [C, k] }", "A.sort", "A.min", "A.max",
    "A.each_with_object([]) { |(k, v), acc| acc << k }", "A.each_key.to_a", "A.each_value.to_a",
    "A.reduce(0) { |s, (k, v)| s + 1 }", "A.filter_map { |k, v| k if P }", "A.each_slice(2).to_a",
    "A.each_cons(2).to_a", "A.invert", "A.transform_values { |v| F }", "A.transform_keys { |k| G }",
    "A.transform_keys(&:to_s)", "A.to_h", "A.to_h { |k, v| [v, k] }", "A.merge(B)", "A.merge(L)",
    "A.merge(B) { |k, x, y| x }", "A.slice(K, K)", "A.except(K, K)", "A.compact", "A.dup", "A == B", "A != B",
    "A.eql?(B)", "A == A.dup", "A.to_a == B.to_a", "A <= B", "A >= B", "A < B", "A > B",
    "A.hash == A.dup.hash", "A.equal?(A)", "A.equal?(B)", "A.frozen?", "A.inspect", "A.to_s",
    "A.keys.size == A.size", "A.default", "A.default_proc.nil?", "A.compare_by_identity?", "A.keys.first",
    "A.keys.last", "A.values.first", "A.values.last", "A.take(N)", "A.drop(N)",
    "A.take_while { |k, v| P }", "A.drop_while { |k, v| P }", "A.entries", "A.lazy.map { |k, v| k }.first(N)",
    "A.uniq { |k, v| v }", "A.minmax_by { |k, v| C }", "A.sum { |k, v| k.to_s.size }", "A.values.tally",
    "A.keys.include?(K)", "A.find { |k, v| k == K }", "A.key?(A.keys.first)", "A.filter_map { |k, v| v }",
    "A.any? { |k, v| v.nil? }", "A.cycle.first(N)", "A.each_entry.to_a", "A.to_a.transpose",
    "A.each_with_index.select { |kv, i| i.even? }.map(&:first)", "A.keys.reverse", "A.values.reverse",
    "A.keys.sort_by(&:to_s)", "A.map { |k, v| v }.compact.size", "A.to_a.flatten(1)", "A.to_a.last",
    "A.min_by(N) { |k, v| [C, k] }", "A.each_with_index.to_h { |(k, v), i| [k, i] }", "A.count { |k, v| v == V }",
    "A.find_index { |k, v| P }", "A.find_index([K, V])", "A.include?(A.keys.last)", "A.dup.clear.size",
    "A.dup.shift", "A.dup.delete(K)", "A.merge(A) == A", "A.to_a.to_h == A", "A.sort_by { |k, v| k.to_s }.first",
    "A.each_key.map { |k| A[k] }", "A.keys.map { |k| A.key?(k) }.all?", "A.values_at(*A.keys.first(3))",
    "A.select { |k, v| P }.keys", "A.reject { |k, v| P }.size", "A.group_by { |k, v| C }.keys",
    "A.partition { |k, v| P }.map(&:size)", "A.sum { |k, v| v.to_s.size }", "A.dig(K).inspect",
  ].freeze

  HASH_INT = lambda do |g|
    case g.int(12)
    when 0..8 then g.int(-3..12).to_s
    when 9, 10 then g.int(100..1000).to_s
    else g.pick(%w[2147483647 2147483648 -2147483648 1099511627776])
    end
  end
  HASH_STR = ->(g) { g.pick(['"a"', '"bc"', '""', '"zz"', '"é"', '"日本"', '"a b"', '"B"', '"10"', '"hello world"']) }
  HASH_NESTED = ->(g) { g.pick(["[]", "[1]", "[1, 2]", "[3, 4, 5]", "[0]", "{}", "{x: 1}"]) }
  HASH_MIXED = lambda do |g|
    case g.int(7)
    when 0, 1 then HASH_INT.call(g)
    when 2 then HASH_STR.call(g)
    when 3 then g.pick(%w[nil true false])
    when 4 then g.pick(%w[0.5 -1.5 2.0])
    when 5 then g.pick([":a", ":b", "[1, 2]", "[]"])
    else "nil"
    end
  end

  # the bodies over v (and k) for each kind of value: F, P, C
  HASH_VALUES = {
    "int" => [HASH_INT, ["v + 1", "(v * 2) % 1000", "-v", "v", "v / 2", "v ^ 1"],
              ["v > V", "v.even?", "v == V", "k == K", "v.odd?", "true", "false", "k != K", "v < V"],
              ["v % 3", "-v", "v", "k.to_s", "v.abs"], ->(v) { v.is_a?(Integer) && v.abs < 2**44 }],
    "str" => [HASH_STR, ['v + "z"', "v.upcase", "v.reverse", "v[0, 1]", "v.dup", "v", "v.succ"],
              ["v.size > 1", "v == V", "k == K", "v.empty?", "v < V", "k != K", "true"],
              ["v.size", "v", "k.to_s", "v.reverse"], ->(v) { v.is_a?(String) && v.bytesize <= 120 }],
    "nested" => [HASH_NESTED, ["v.dup", "v.to_a.take(1)", "[v.size]", "v", "v.to_a.reverse"],
                 ["v.empty?", "v.size > 1", "k == K", "v == V", "v.is_a?(Array)", "true"],
                 ["v.size", "v.to_a.size", "k.to_s", "v.class.name"],
                 ->(v) { (v.is_a?(Array) || v.is_a?(Hash)) && v.size <= 40 && v.inspect.size <= 300 }],
    "mixed" => [HASH_MIXED, ["v", "v.to_s", "[v]", "v.nil? ? 0 : v", "v.inspect"],
                ["v.nil?", "k == K", "v == V", "v.is_a?(Integer)", "k.is_a?(String)", "v", "!v", "true"],
                ["v.to_s", "k.to_s", "v.class.name", "k.inspect.size"], ->(_) { true }],
  }.freeze

  HASH_SYMS = (%w[a b c d e f g h i j k l] + (0..27).map { |i| "k#{i}" }).map { |s| ":#{s}" }.freeze
  HASH_STRS = (%w[a b c d e f g h i j k l] + (0..27).map { |i| "k#{i}" } + ["é", "日本", "", "a b"]).map(&:inspect).freeze
  HASH_INTS = ((-2..9).to_a + (10..33).to_a + [100, 1000, 2147483647, 2147483648, -2147483648, 1099511627776]).map(&:to_s).freeze
  HASH_FLOATS = (%w[0.5 1.5 -2.25 3.0 100.0 -0.5 0.0 2.0 7.75 0.0025 1.0e10 -1.0] + (1..24).map { |i| "#{i}.25" }).freeze
  HASH_ARRS = (["[]", "[0]", "[1]", "[1, 2]", "[2, 1]", "[1, [2]]", '["a"]', "[nil]", "[1, 2, 3]", "[:a, 1]"] +
               (0..25).map { |i| "[#{i}, #{i % 3}]" }).freeze
  HASH_ANY = [":a", ":b", '"a"', '"b"', "1", "2", "1.0", "1.5", "nil", "true", "false", "[1]", "[]", '"1"', ":\"1\"", "0",
              "-1", '""', "[nil]", "2.5", ":c", '"c"', "3", "4", "5", "6", "7", "8", ":d", ":e", ":f", ":g", '"d"',
              '"e"', '"f"', '"g"', "9", "10"].freeze

  # name => [key pool, G bodies, what a key may be, values, [initial a, initial b] or nil, extra templates]
  HASH_KINDS = {
    "str" => [HASH_STRS, ['k + "z"', "k.upcase", "k.succ", "k.reverse", "k", "k[0, 1]"],
              ->(k) { k.is_a?(String) && k.bytesize <= 60 }, "int", nil,
              ["A[K] += 1 if A.key?(A.keys.first)", "A.keys.join(\",\")", "A.keys.map(&:size)", "A.sum { |k, v| v }",
               "A.values.sum", "A.keys.sort", "A.min_by { |k, v| k }", "A.keys.map(&:frozen?)", "A.to_a.sort.first",
               "A.transform_keys(&:to_sym)", "A.keys.max", "k = +\"m\"; A[k] = V; k << \"x\"; A.key?(\"m\")",
               "A.any? { |k, v| k.empty? }", "A.keys.grep(/k/)", "A.select { |k, v| k.start_with?(\"k\") }.size"]],
    "sym" => [HASH_SYMS, ["k.succ", "k.upcase", "(k.to_s + \"q\").to_sym", "k", "k.to_s.reverse.to_sym"],
              ->(k) { k.is_a?(Symbol) && k.size <= 40 }, "int", nil,
              ["A.sum { |k, v| v }", "A.values.sum", "A.keys.sort", "A.keys.map(&:to_s)", "A.transform_keys(&:to_proc).size",
               "A.to_a.sort.last", "A.keys.max", "A.keys.map(&:size).sum", "A.min_by { |k, v| k }",
               "A.each_with_object({}) { |(k, v), h| h[v] = k }", "A.filter_map { |k, v| k.to_s if v.odd? }"]],
    "int" => [HASH_INTS, ["k + 1", "k * 2", "-k", "k % 5", "k", "k ^ 3"],
              ->(k) { k.is_a?(Integer) && k.abs < 2**44 }, "int", nil,
              ["A.sum { |k, v| k + v }", "A.keys.sum", "A.values.sum", "A.keys.sort", "A.keys.max", "A.keys.min",
               "A.to_a.sort.first", "A.min_by { |k, v| k }", "A.max_by { |k, v| k }", "A.select { |k, v| k.even? }",
               "A.count { |k, v| k > v }", "A.each { |k, v| A[k] = v + k }", "A.map { |k, v| k * v % 1000 }",
               "A.keys.each_slice(3).map(&:sum)", "A[A.size] = V", "A[-A.size] = V", "A.key?(A.size)", "A[A.size]",
               "A.delete(A.size)", "i = 0; while i < 20; A[i] = i; i += 1; end",
               "i = 0; while i < 20; A.delete(i); i += 2; end", "A.to_a.flatten.sum"]],
    "strval" => [HASH_SYMS, ["k.succ", "k.upcase", "k"], ->(k) { k.is_a?(Symbol) && k.size <= 40 }, "str", nil,
                 ["A.values.join", "A.values.map(&:size)", "A.each { |k, v| v << \"!\" unless v.frozen? }",
                  "A.transform_values!(&:dup)", "A.values.map(&:frozen?)", "A.values.sort", "A.values.max",
                  "A.sum { |k, v| v.size }", "A.select { |k, v| v.include?(\"a\") }", "A.values.uniq",
                  "A.transform_values(&:upcase)", "A.values.map(&:bytesize).sum", "A.map { |k, v| \"\#{k}=\#{v}\" }.join(\"&\")",
                  "x = A.values.first; A[K] = x unless x.nil?", "A.values.first.equal?(A.values.first)",
                  "A.transform_values! { |v| +v }", "A.min_by { |k, v| [v, k] }"]],
    "arr" => [HASH_ARRS, ["k + [0]", "k.reverse", "k.take(1)", "[k.size]", "k", "k.dup"],
              ->(k) { k.is_a?(Array) && k.size <= 12 && k.inspect.size <= 80 }, "int", nil,
              ["A.keys.map(&:size)", "A.keys.flatten(1).size", "A.sum { |k, v| k.size + v }", "A.values.sum",
               "A.keys.map(&:frozen?)", "x = A.keys.first; x << 9 unless x.nil? || x.size > 8; A.rehash",
               "A[[1, 2]] = V; A[[1] + [2]]", "A.key?([1, 2].dup)", "A.keys.sort_by(&:inspect)",
               "A.select { |k, v| k.empty? }", "A.min_by { |k, v| k.inspect }", "A.to_a.map(&:first).uniq.size",
               "x = [7]; A[x] = V; x << 8; A.rehash; A[[7, 8]]", "A.keys.map(&:first)"]],
    "float" => [HASH_FLOATS, ["k + 0.5", "-k", "k * 2.0", "k.floor.to_f", "k", "k.abs"],
                ->(k) { k.is_a?(Float) && k.finite? && k.abs < 1e15 }, "int", nil,
                ["A.keys.sum", "A.keys.sort", "A.keys.max", "A.keys.map(&:to_i)", "A.sum { |k, v| v }", "A.key?(0.0)",
                 "A.key?(-0.0)", "A[0.0] = V; A[-0.0]", "A.min_by { |k, v| k }", "A.keys.map(&:floor)",
                 "A.to_a.sort.first", "A.key?(1)", "A[1.0] = V; A[1]", "A.values.sum"]],
    "mixed" => [HASH_ANY, ["k", "k.to_s", "[k]", "k.nil? ? 0 : k", "k.inspect"], ->(_) { true }, "mixed", nil,
                ["A.keys.map(&:class)", "A.values.compact", "A.keys.compact", "A.key?(nil)", "A[nil] = V", "A.delete(nil)",
                 "A.keys.grep(Integer)", "A.keys.grep(String)", "A.select { |k, v| k.is_a?(Symbol) }", "A[1] = V; A[1.0]",
                 "A[\"a\"] = V; A[:a]", "A.count { |k, v| k.nil? || v.nil? }", "A.keys.map(&:to_s).sort",
                 "A.group_by { |k, v| k.class }.keys", "A.partition { |k, v| v }.map(&:size)", "A.compact.size",
                 "A.to_a.flatten(1).compact.size", "A.key?(true)", "A[true] = V", "A[false] ||= V"]],
    "default" => [HASH_STRS, ['k + "z"', "k.upcase", "k"], ->(k) { k.is_a?(String) && k.bytesize <= 60 }, "int",
                  [["Hash.new(0)", "Hash.new(0)"], ["Hash.new(5)", "{}"], ["Hash.new(-1)", "Hash.new(0)"]],
                  [["A[K] += 1", w: 8], ["A[K] += V", w: 3], "A[K] -= 1", "A.default = V", "A.default", "A.fetch(K, 0)",
                   "A.sum { |k, v| v }", "A.values.sum", "A.values_at(K, K)", "A.dig(K)", "A[K] + 1", "A.to_a.sort",
                   "%w[a b a c b a].each { |w| A[w] += 1 }", "A.max_by { |k, v| [v, k] }", "A.select { |k, v| v > 1 }",
                   "A.key?(K) ? A[K] : A.default", "B = A.dup; B[K] += 1", "A.count { |k, v| v == A.default }",
                   "A = A.merge(B) { |k, x, y| x + y }", "B.default", "A.sort_by { |k, v| [-v, k] }.first(3)"]],
    "defproc" => [HASH_STRS, ['k + "z"', "k.upcase", "k"], ->(k) { k.is_a?(String) && k.bytesize <= 60 }, "int",
                  [["Hash.new { |h, k| h[k] = k.size }", "Hash.new { |h, k| h[k] = 0 }"],
                   ["Hash.new { |h, k| k.size * 2 }", "Hash.new { |h, k| h[k] = 1 }"],
                   ["Hash.new { |h, k| h[k] = h.size }", "Hash.new { |h, k| -1 }"]],
                  [["A[K]", w: 8], ["A[K] += 1", w: 4], "A.values_at(K, K)", "A.dig(K)", "A.fetch(K, 0)", "A.key?(K)",
                   "A.default_proc.nil?", "A.default_proc.call({}, \"abc\")", "A.sum { |k, v| v }", "A.to_a.sort",
                   "B[K]", "B = A.dup; B[K]", "A.default(K)", "A.values.sum", "A.count", "A[K] ||= V",
                   "x = A[K]; A.size + x", "A.default_proc = nil; A[K]", "A.select { |k, v| v > 1 }.size",
                   "%w[a bb ccc bb a].map { |w| A[w] }"]],
    "ident" => [HASH_SYMS + %w[1 2 3 4 5 6 7 8 9 10 11 12 100 1000], ["k", "k.to_s.to_sym"],
                ->(k) { k.is_a?(Symbol) || k.is_a?(Integer) }, "int",
                [["{}.compare_by_identity", "{}.compare_by_identity"], ["Hash.new.compare_by_identity", "{}"],
                 ["{a: 1, b: 2}.compare_by_identity", "{}.compare_by_identity"]],
                ["A.compare_by_identity?", "A.sum { |k, v| v }", "A.values.sum", "A.keys.map(&:to_s).sort",
                 "A.dup.compare_by_identity?", "A.select { |k, v| P }.compare_by_identity?", "A.to_a.size",
                 "A.merge(L).compare_by_identity?", "A.key?(:a)", "A[:a] = V; A[\"a\".to_sym]", "A[1] = V; A[1]",
                 "A.transform_values { |v| v }.compare_by_identity?", "B.compare_by_identity?"]],
    "nested" => [HASH_SYMS, ["k.succ", "k.upcase", "k"], ->(k) { k.is_a?(Symbol) && k.size <= 40 }, "nested", nil,
                 ["k = K; A[k] << 1 if A[k].is_a?(Array) && A[k].size < 20", "A.each { |k, v| v << 0 if v.is_a?(Array) && v.size < 20 }",
                  "k = K; A[k][:y] = 2 if A[k].is_a?(Hash)", "A.values.map(&:size)", "A.dig(K, 0)", "A.dig(K, :x)",
                  "A.transform_values!(&:dup)", "A.values.flat_map(&:to_a).size", "A.sum { |k, v| v.size }",
                  "x = A.values.first; B[K] = x unless x.nil?", "A.values.first.equal?(B.values.first)",
                  "B.each { |k, v| v.clear }", "A.select { |k, v| v.empty? }.keys", "A.map { |k, v| v.frozen? }",
                  "A.each_value { |v| v.pop if v.is_a?(Array) }", "A.group_by { |k, v| v.class }.keys",
                  "A.values.map(&:class).uniq", "A.to_a.flatten(1).size", "A.values.map(&:dup) == A.values",
                  "A.dup.values.first.equal?(A.values.first)", "k = K; A[k] = A[k].dup unless A[k].nil?"]],
  }.freeze

  def self.hash_inits(pool, value, given)
    lit = ->(n) { ->(g) { [hash_lit(g, pool, value, n), hash_lit(g, pool, value, g.int(0..3))] } }
    made = [0, 0, 1, 2, 3, 7, 8, 9, 15, 16, 17, 31, 32, 33].select { |n| n <= pool.size }.map { |n| lit.call(n) }
    made << ->(g) { ["Hash.new", hash_lit(g, pool, value, 2)] }
    made << ->(g) { ["#{hash_lit(g, pool, value, g.int(0..9))}.to_h", "{}"] }
    made << ->(g) { ["Hash[#{hash_lit(g, pool, value, g.int(0..9))}.to_a]", "{}"] }
    return made unless given
    # a kind with constructors of its own keeps them most of the time
    given + given + [made[0], made[4]]
  end

  HASH_KINDS.each do |name, (pool, gs, key_ok, values, given, extra)|
    value, fs, ps, cs, value_ok = HASH_VALUES.fetch(values)
    few = pool.first(12)
    key = hash_key(few, pool)
    fill = ->(g, body) { body.gsub(/\bV\b/) { value.call(g) }.gsub(/\bK\b/) { key.call(g) } }
    kind "hash_#{name}", family: "hash",
         inits: hash_inits(pool, value, given),
         ops: (HASH_OPS + extra).uniq { |o| o.is_a?(Array) ? o[0] : o },
         draws: {
           "K" => key, "V" => value, "N" => ->(g) { g.int(0..4) },
           "L" => ->(g) { hash_lit(g, g.chance(0.7) ? few : pool, value, g.int(0..4)) },
           "F" => ->(g) { fill.call(g, g.pick(fs)) }, "P" => ->(g) { fill.call(g, g.pick(ps)) },
           "C" => ->(g) { fill.call(g, g.pick(cs)) }, "G" => ->(g) { fill.call(g, g.pick(gs)) },
         },
         invariant: lambda { |a, b|
           a.is_a?(Hash) && b.is_a?(Hash) && [a, b].all? { |h| h.each_key.all?(&key_ok) && h.each_value.all?(&value_ok) }
         }
  end
end
