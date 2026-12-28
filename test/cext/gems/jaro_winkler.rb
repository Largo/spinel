# gem: jaro_winkler 1.7.1
require "jaro_winkler"
require "stringio"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end

pairs = [%w[henka henkan], %w[al al], %w[martha marhta], %w[jones johnson], %w[abcvwxyz cabvwxyz], %w[dwayne duane],
         %w[dixon dicksonx], %w[fvie ten], ["San Francisco", "Santa Monica"], ["", ""], ["", "a"], ["a", ""], ["a", "a"], ["a", "b"],
         %w[MARTHA marhta], %w[DIXON dicksonx], %w[zac\ ephron zac\ efron], %w[michelle michael], ["a" * 63, "a" * 64], ["ab" * 40, "ba" * 45],
         ["Haus Nummer 1", "Haus Nummer 2"], ["x" * 200, "y" * 200], ["abc" * 100, "abd" * 101]]
pairs.each do |a, b|
  try("similarity #{a[0, 20]} #{b[0, 20]}") { JaroWinkler.similarity(a, b) }
  try("jaro #{a[0, 20]} #{b[0, 20]}") { JaroWinkler.jaro_similarity(a, b) }
  try("symmetric") { JaroWinkler.similarity(a, b) == JaroWinkler.similarity(b, a) }
end

# more than one byte a character
[["變形金剛4:絕跡重生", "變形金剛4: 絕跡重生"], %w[αβγ αγβ], ["grüße", "grüsse"], ["日本語", "日本"], ["é", "e"], ["😀😁", "😁😀"], ["naïve", "naive"], ["ü" * 33, "ü" * 32 + "u"]].each do |a, b|
  try("utf8 #{a}") { [JaroWinkler.similarity(a, b), JaroWinkler.jaro_similarity(a, b)] }
end
try("binary") { [JaroWinkler.similarity("\xff\xfe\x00a".b, "\xff\x00\xfea".b), JaroWinkler.jaro_similarity("grüße".b, "grüsse".b)] }
try("mixed") { JaroWinkler.similarity("grüße".b, "grüße") }
try("nul") { JaroWinkler.jaro_similarity("a\0b", "a\0c") }
try("invalid") { JaroWinkler.similarity("a\xff", "ab") }
try("cut") { JaroWinkler.similarity("ab\xc3", "ab") }

# the options
try("weight") { [0, 0.05, 0.1, 0.2, 0.25].map { |w| JaroWinkler.similarity("henka", "henkan", weight: w) } }
try("weight 1") { JaroWinkler.similarity("henka", "henkan", weight: 1) }
try("weight too big") { JaroWinkler.similarity("henka", "henkan", weight: 0.26) }
try("weight type") { JaroWinkler.similarity("henka", "henkan", weight: "x") }
try("weight nil") { JaroWinkler.similarity("henka", "henkan", weight: nil) }
try("weight rational") { JaroWinkler.similarity("henka", "henkan", weight: Rational(1, 5)) }
try("threshold") { [0, 0.5, 0.9, 0.99, 1].map { |t| JaroWinkler.similarity("jones", "johnson", threshold: t) } }
try("ignore_case") { [true, false, nil, 0, "no"].map { |i| JaroWinkler.similarity("MARTHA", "marhta", ignore_case: i) } }
try("ignore_case jaro") { [true, false].map { |i| JaroWinkler.jaro_similarity("MARTHA", "marhta", ignore_case: i) } }
try("adj_table") { [true, false, nil, 1].map { |i| JaroWinkler.similarity("DIXON", "DICKSONX", adj_table: i) } }
try("adj_table jaro") { [%w[HENKA HEMKAN], %w[AL EL], %w[MARTHA MARHTA], %w[DWAYNE DUANE], ["0O5S", "OO55"], %w[1234 lZ34]].map { |a, b| JaroWinkler.jaro_similarity(a, b, adj_table: true) } }
try("adj_table utf8") { JaroWinkler.jaro_similarity("ÄÖÜ", "AOU", adj_table: true) }
try("all") { JaroWinkler.similarity("Dixon", "DICKSONX", weight: 0.2, threshold: 0.6, ignore_case: true, adj_table: true) }
try("unknown option") { JaroWinkler.similarity("henka", "henkan", colour: 1) }
options = {weight: 0.2}
try("options kept") { JaroWinkler.similarity("henka", "henkan", **options); options }

# wrong calls
try("no arguments") { JaroWinkler.similarity }
try("one argument") { JaroWinkler.similarity("a") }
try("three arguments") { JaroWinkler.similarity("a", "b", "c") }
try("nil") { JaroWinkler.similarity(nil, "a") }
try("integer") { JaroWinkler.similarity("a", 1) }
try("symbol") { JaroWinkler.jaro_similarity(:a, "a") }
try("rescue of its base") { begin; JaroWinkler.similarity("a", "b", weight: 1); rescue JaroWinkler::Error => e; [e.class, e.is_a?(RuntimeError)]; end }

# the deprecated names print a warning (CRuby puts the place ahead of it)
def warned
  $stderr = StringIO.new
  r = yield
  text = $stderr.string
  [r, text.sub(/\A\S+:\d+: /, "")]
ensure
  $stderr = STDERR
end
try("distance") { warned { JaroWinkler.distance("henka", "henkan") } }
try("jaro_distance") { warned { JaroWinkler.jaro_distance("henka", "henkan", ignore_case: true) } }
try("distance error") { warned { JaroWinkler.distance("henka", nil) } }

class Name < String; end
try("subclass") { JaroWinkler.similarity(Name.new("martha"), Name.new("marhta")) }
try("frozen") { JaroWinkler.similarity("martha".freeze, "marhta") }
try("built") { a = +"mar"; a << "tha"; JaroWinkler.similarity(a, "marhta") }
try("version") { JaroWinkler::VERSION }
try("classes") { [JaroWinkler.class, JaroWinkler::Error.superclass, JaroWinkler::InvalidWeightError.ancestors.first(3)] }
try("methods") { [JaroWinkler.respond_to?(:similarity), JaroWinkler.respond_to?(:other), JaroWinkler.method(:similarity).arity] }
try("map") { %w[henkan hanko henna].map { |w| JaroWinkler.similarity("henka", w) }.max }
try("best") { %w[henkan hanko henna].max_by { |w| JaroWinkler.similarity("henka", w) } }
try("many") { words = Array.new(60) { |i| "word#{i * 7919 % 1000}" }; words.sum { |a| words.sum { |b| JaroWinkler.similarity(a, b) } }.round(6) }
