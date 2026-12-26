# gem: damerau-levenshtein 1.3.3
require "damerau-levenshtein"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
DL = DamerauLevenshtein

pairs = [["", ""], ["", "a"], ["abc", ""], ["a", "a"], ["a", "b"], %w[Something Smoething], %w[hippo elephant], %w[kitten sitting],
         %w[abcde bacde], %w[ab ba], %w[abc cba], %w[Pomatomus Pomatomux], %w[Pomatomus Potamomus], %w[Rampophasis Rampohpasis],
         ["Haus Nummer 1", "Haus Nmumer 2"], %w[xabcy xcaby], ["cedarinia scabra Sjöstedt 1921", "cedarinia scabra Söjstedt 1921"],
         ["Corn", "ABCDEFGHIJKLMNOPQRSTUVWXYZ"], ["ab" * 20, "ba" * 20], ["12345678", "56781234"], ["a", "ab"], ["ba", "b"]]
pairs.each do |a, b|
  try("#{a[0, 12]} #{b[0, 12]}") { [DL.distance(a, b), DL.distance(b, a), DL.string_distance(a, b)] }
  try("blocks") { (0..5).map { |n| DL.distance(a, b, n) } }
  try("max") { [0, 1, 2, 3, 100].map { |m| DL.distance(a, b, 1, m) } }
end
try("utf8") { [DL.distance("Tschüß", "Tschüss"), DL.distance("日本語", "日語本"), DL.distance("日本語", "日語本", 0), DL.distance("😀😁", "😁😀")] }
try("binary") { DL.distance("a\xff", "ab") }
try("arrays") { [DL.array_distance([1, 2, 3], [1, 3, 2]), DL.array_distance([1, 2, 3], [1, 3, 2], 0), DL.array_distance([], [1, 2]), DL.array_distance([5], [5])] }
try("one each") { [DL.array_distance([1], [2]), DL.array_distance([2**40], [2**40]), DL.array_distance([2**40, 1], [2**40 + 1, 1]), DL.array_distance([-1, 1], [1, -1])] }
try("floats") { DL.array_distance([1.5, 2.5], [1, 2]) }
try("distance_utf") { DL.distance_utf("abc".unpack("U*"), "acb".unpack("U*"), 1, 10) }
try("internal") { DL.internal_distance([1, 2], [2, 1], 1, 10) }

try("array of strings") { DL.array_distance(%w[a b], %w[b a]) }
try("array of nil") { DL.array_distance([nil, 1], [1, 2]) }
try("too big") { DL.array_distance([2**64, 1], [1, 2]) }
try("block size") { DL.distance("abc", "acb", nil) }
try("max type") { DL.distance("abc", "acb", 1, "x") }
try("one argument") { DL.distance("abc") }
try("integer") { DL.distance("abc", 1) }

class Taker
  include DamerauLevenshteinBinding
  def between(a, b) = internal_distance(a.bytes, b.bytes, 1, 10)
end
try("mixed in") { Taker.new.between("abcd", "abdc") }

d = DL::Differ.new
try("format") { [d.format, (d.format = :raw), d.format, (d.format = "tag"), d.format, (d.format = :other), d.format] }
[%w[abcd acbd], %w[something smthg], ["", "ab"], ["ab", ""], %w[same same], %w[henka henkan], ["grüße", "grüsse"]].each do |a, b|
  try("raw #{a}") { d.format = :raw; d.run(a, b) }
  try("tag #{a}") { d.format = :tag; d.run(a, b) }
end
try("version") { [DL.version, DL::VERSION] }
try("many") { w = Array.new(40) { |i| "w#{i * 7919 % 10_007}" }; w.sum { |a| w.sum { |b| DL.distance(a, b) } } }
