# gem: levenshtein 0.2.2
require "levenshtein"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
SLOW = {force_slow: true}   # (the gem takes its C function with this option, and the Ruby one without)

pairs = [["", ""], ["", "abc"], ["abc", ""], ["a", "a"], ["a", "b"], %w[kitten sitting], %w[hippo elephant], %w[elephant hippo],
         %w[GUMBO GAMBOL], %w[saturday sunday], %w[abcdef abcdeg], %w[abcdef bcdefa], ["x" * 60, "y" * 61], ["ab" * 50, "ba" * 50],
         ["aaabbb", "aaaccbbb"], ["Haus", "haus"]]
pairs.each do |a, b|
  try("#{a[0, 10]} #{b[0, 10]}") do
    [Levenshtein.distance(a, b), Levenshtein.distance(a, b, nil, SLOW), Levenshtein.distance(b, a, nil, SLOW), Levenshtein.normalized_distance(a, b)]
  end
  try("threshold") { [1, 2, 3, 5, 100].map { |t| [Levenshtein.distance(a, b, t, SLOW), Levenshtein.distance(a, b, t)] } }
  try("normalized") { [0.1, 0.5, 1.0].map { |t| Levenshtein.normalized_distance(a, b, t) } }
end
try("utf8") { [Levenshtein.distance("grüße", "grusse", nil, SLOW), Levenshtein.distance("日本語", "日本", nil, SLOW), Levenshtein.distance("ä", "a", nil, SLOW)] }

# any sequence of objects with hash and eql?
try("arrays") { Levenshtein.distance([1, 2, 3, 4], [1, 3, 2, 4], nil, SLOW) }
try("strings in arrays") { Levenshtein.distance(%w[the quick brown fox], %w[the slow brown fox jumps], nil, SLOW) }
try("nested") { Levenshtein.distance([[1, 2], [3], nil], [[1, 2], [4], nil, true], nil, SLOW) }
try("floats") { Levenshtein.distance([1.0, 2.0, 1e300], [1.0, 1e300, 2.5], nil, SLOW) }
try("big integers") { Levenshtein.distance([2**70, 2**80, 5], [2**80, 2**70, 6], nil, SLOW) }
try("ranges") { Levenshtein.distance((1..10), (3..14), nil, SLOW) }
try("mixed") { Levenshtein.distance([:a, "a", 1, nil], [:b, "a", 1.0, nil], nil, SLOW) }
class Point
  attr_reader :x
  def initialize(x) = @x = x
  def hash = x.hash
  def eql?(other) = other.is_a?(Point) && x == other.x
  def ==(other) = eql?(other)
end
try("objects") { Levenshtein.distance([1, 2, 3, 4].map { |x| Point.new(x) }, [4, 2, 3, 1, 5].map { |x| Point.new(x) }, nil, SLOW) }

# the C function on its own: what is one object counts as equal
one = Object.new; two = Object.new
try("fast") { [Levenshtein.distance_fast([one, two], [two, one], nil), Levenshtein.distance_fast([one], [one], nil), Levenshtein.distance_fast([], [], nil)] }
try("fast empty") { [Levenshtein.distance_fast([], [1, 2], nil), Levenshtein.distance_fast([1, 2, 3], [], nil)] }
try("fast threshold") { [0, 1, 2, 3, -1].map { |t| Levenshtein.distance_fast([1, 2, 3], [4, 5, 6], t) } }
try("fast symbols") { Levenshtein.distance_fast(%i[a b c], %i[a c b], nil) }
try("agree") { a = Array.new(80) { |i| i * 7 % 11 }; b = Array.new(90) { |i| i * 5 % 13 }; [Levenshtein.distance_fast(a, b, nil), Levenshtein.distance_slow(a, b, nil)] }
try("arity") { Levenshtein.distance_fast([], []) }
try("responds") { [Levenshtein.respond_to?(:distance_fast), Levenshtein.singleton_methods.sort] }
try("version") { Levenshtein::VERSION }
try("nil") { Levenshtein.distance(nil, "a") }
