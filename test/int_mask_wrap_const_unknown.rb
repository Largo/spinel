# spinel: int64 -- assumes a 64-bit Integer (values or arithmetic past 2^31); not run on a 32-bit target
# spinel: not-cruby -- the default Integer overflow policy raises RangeError.
# A mask that is not known where the program is compiled keeps the default
# mode's checked operators under it: a constant written twice or with a
# computed value, one two classes each have, a local, a parameter, and a
# constant expression that is negative or leaves the word.
COUNT = ARGV.size + 0xffff
NEGATIVE = -256
WIDE = 0xffff_ffff_ffff_ffff
if ARGV.empty? then EITHER = 0xff else EITHER = -1 end

def check(what)
  puts "#{what}: #{yield}"
rescue RangeError => e
  puts "#{what}: #{e.class}, #{e.message}"
end

module OwnMask
  def low(k) = (k * 6364136223846793005) & self.class::OWN
end
class A; include OwnMask; OWN = 0xff; end
class B; include OwnMask; OWN = -1; end

def computed(k) = (k * 6364136223846793005) & COUNT
def negative(k) = (k * 6364136223846793005) & NEGATIVE
def wide(k) = (k * 6364136223846793005) & WIDE
def either(k) = (k * 6364136223846793005) & EITHER
def param(k, m) = (k * 6364136223846793005) & m
def local(k)
  m = 0xff
  m = -1 if k == 5
  (k * 6364136223846793005) & m
end
def not_a_power(k) = (k * 6364136223846793005) % (2**48 - 1)
def negative_shift(k) = (k * 6364136223846793005) & (1 - (1 << 8))

check("a computed constant") { computed(7) }
check("a negative constant") { negative(7) }
check("a constant past the word") { wide(7) }
check("a constant written in two places") { either(7) }
check("a constant of one class") { A.new.low(7) }
check("a constant of another class") { B.new.low(7) }
check("a parameter") { param(7, 0xff) }
check("a local") { local(7) }
check("% 2**48 - 1") { not_a_power(7) }
check("& 1 - 2**8") { negative_shift(7) }
