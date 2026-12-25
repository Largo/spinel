# implicit conversion of an object that has to_int by method_missing, as a delegator (ActiveSupport::Duration)
class Du
  def initialize(v) = @v = v
  def respond_to_missing?(m, _ = false) = @v.respond_to?(m)
  def method_missing(m, *a, &b) = @v.public_send(m, *a, &b)
  def to_i = @v.to_i
  def coerce(o) = [o, @v]
end
D = Du.new(3)
def t(n) = puts("#{n} #{begin; yield.inspect; rescue Exception => e; "#{e.class}: #{e.message}"; end}")
t(:first) { [1, 2, 3, 4].first(D) }; t(:idx) { [1, 2, 3, 4][D] }; t(:mul) { "a" * D }; t(:amul) { [1] * D }; t(:Integer) { Integer(D) }; t(:pack) { [D].pack("N") }
t(:take) { [1, 2, 3, 4].take(D) }; t(:lj) { "a".ljust(D, ".") }; t(:fmt) { format("%d", D) }; t(:rand) { rand(D).class }; t(:srand) { Random.new(D).seed }; t(:sub) { "abcdef"[D] }; t(:sl) { "abcdef"[1, D] }
t(:new) { Array.new(D, 0) }; t(:rot) { [1, 2, 3, 4].rotate(D) }; t(:at) { Time.at(D).to_i }; t(:tadd) { (Time.at(0) + D).to_i }; t(:shl) { 1 << D }; t(:and) { 7 & D }; t(:plus) { 1 + D }; t(:lt) { 1 < D }; t(:round) { 3.14159.round(D) }
t(:dig) { 255.digits(Du.new(16)) }; t(:tos) { 255.to_s(Du.new(16)) }; t(:chr) { "abcd".byteslice(D) }; t(:each) { (1..7).each_slice(D).to_a }; t(:times) { [1, 2].cycle(D).to_a }; t(:sleep) { sleep(Du.new(0)) }; t(:flat) { [[1]].flatten(D) }; t(:read) { File.open("/etc/passwd") { |f| f.read(D) } }
t(:ec) { {}.compare_by_identity.fetch(D, 1) }; t(:pow) { 2.pow(D) }; t(:samp) { [1].sample(D) }; t(:min) { [3, 1].min(D) }; t(:gcd) { 4.gcd(D) }
class Sd < Du
  def self.make(v) = new(v)
end
S = Sd.make("abc")
t(:plus_s) { "x" + S }; t(:path) { File.basename(S) }; t(:join) { ["a", S].join("-") }; t(:splat) { a, b = Sd.make([1, 2]); [a, b.class] }
# one with no respond_to_missing? for the name is asked for nothing
class Rec
  def method_missing(m, *a) = raise("asked for #{m}")
  def respond_to_missing?(m, _ = false) = false
end
t(:rec) { [1, 2].first(Rec.new) }; t(:recs) { "x" + Rec.new }
t(:sleeps) { sleep("1") }; t(:sleepo) { sleep(Object.new) }
