# A second name of an Array that a call hands on is that same Array: an
# element of another kind stored through one name is seen by both, whatever
# call handed it on and whatever variable took it.
class Box; attr_accessor :v, :w; end
class Reg
  @@all = nil
  def self.all=(x)
    @@all = x.each { }
  end
  def self.all = @@all
end
def id(x) = x
def handed(v) = yield(v)
def run_block(v, &f) = f.call(v)
def seed_or(x) = x.empty? ? [0] : x

# calls that answer their receiver, into a global
a1 = [3, 1, 2]
$g1 = a1.sort_by! { 0 }
$g1 << "x"
p a1, $g1, a1.equal?($g1)
a2 = [3.5, 1.25]
$g2 = a2.push
$g2 << 9
p a2, $g2, a2.equal?($g2)
a3 = ["a", "b"]
$g3 = a3.concat([]).each { }
$g3.push(4)
p a3, $g3, a3.equal?($g3)

# the block's own value, into an ivar
a4 = [3, 1, 2]
@i4 = a4.then { |q| q }
@i4 << :s
p a4, @i4, a4.equal?(@i4)
a5 = [3, 1, 2]
@i5 = a5.tap { |q| q }.itself
@i5 << nil
p a5, @i5, a5.equal?(@i5)
a6 = [1.5]
@i6 = handed(a6) { |q| next q }
@i6 << "s"
p a6, @i6, a6.equal?(@i6)
a7 = ["a"]
@i7 = run_block(a7) { |q| q }
@i7 << 1
p a7, @i7, a7.equal?(@i7)

# a proc or a lambda called on the spot, into a constant
a8 = [3, 1, 2]
C8 = ->(q) { q }.call(a8)
C8 << "x"
p a8, C8, a8.equal?(C8)
a9 = [3, 1, 2]
Object::C9 = proc { |q| q }.(a9)
C9 << 2.5
p a9, C9, a9.equal?(C9)
a10 = [3, 1, 2]
Object::C10 ||= -> { a10 }.call
C10 << "x"
p a10, C10, a10.equal?(C10)

# a method object, into an ivar and a global
a11 = [3, 1, 2]
@i11 = method(:id).call(a11)
@i11 << "x"
p a11, @i11, a11.equal?(@i11)
a12 = [3, 1, 2]
$g12, n12 = method(:seed_or).call(a12), 1
$g12 << "x"
p a12, $g12, a12.equal?($g12), n12

# what a jump brings
a13 = [3, 1, 2]
$g13 = catch(:t) { throw :t, a13 }
$g13 << "x"
p a13, $g13, a13.equal?($g13)
a14 = [3, 1, 2]
$g14 = loop { break a14 }
$g14 << "x"
p a14, $g14, a14.equal?($g14)
a15 = [3, 1, 2]
$g15 = [[a15, 1]].each { |x, y| break x }
$g15 << "x"
p a15, $g15, a15.equal?($g15)
a16 = [3, 1, 2]
$g16 = while true do break a16 end
$g16 << "x"
p a16, $g16, a16.equal?($g16)

# another thread or fiber
a17 = [3, 1, 2]
$g17 = Thread.new { a17 }.value
$g17 << "x"
p a17, $g17, a17.equal?($g17)
a18 = [3, 1, 2]
$g18 = Fiber.new { a18 }.resume
$g18 << "x"
p a18, $g18, a18.equal?($g18)

# folds
a19 = [3, 1, 2]
$g19 = [1, 2].inject(a19) { |m, x| m }
$g19 << "x"
p a19, $g19, a19.equal?($g19)
a20 = [3, 1, 2]
$g20 = [1].each_with_object(a20) { |x, m| m.size }
$g20 << "x"
p a20, $g20, a20.equal?($g20)

# an ivar read or set by a literal name, an attribute read back
b21 = Box.new
a21 = [3, 1, 2]
b21.w = a21
$g21 = b21.instance_variable_get(:@w)
$g21 << "x"
p a21, $g21, a21.equal?($g21)
b22 = Box.new
a22 = [3.5, 1.25]
b22.instance_variable_set(:@v, a22.itself)
b22.v << 9
p a22, b22.v, a22.equal?(b22.v)
$g23 = Box.new.tap { |k| k.v = a22 }.v
$g23 << :t
p a22, $g23, a22.equal?($g23)

# a write used as the value, and a chain of them
a24 = [3, 1, 2]
$g24 = (C24 = a24)
$g24 << "x"
p a24, C24, $g24
a25 = [3, 1, 2]
$g25 = b25 = a25.reverse_each { }
$g25 << "x"
p a25, b25, $g25
b26 = 1
a26 = [3.5]
$g26 = (b26 &&= a26)
$g26 << 9
p a26, b26, $g26

# a class variable
a27 = [3, 1, 2]
Reg.all = a27
Reg.all << "x"
p a27, Reg.all, a27.equal?(Reg.all)

# a new Array is the variable's own
a28 = [3, 1, 2]
$g28 = a28.then { |q| q.dup }
$g28 << "x"
p a28, $g28
$g29 = a28.map { |q| q }.each { }
$g29 << "x"
p a28, $g29
# the block's value of `then` on a receiver of any kind
a30 = [3, 1, 2]
$g30 = 5.then { |n| n > 4 ? a30 : [n] }
$g30 << "x"
p a30, $g30, a30.equal?($g30)
b31 = Box.new
a31 = [3, 1, 2]
$g31 = b31.then { |b| b.v = a31 }
$g31 << "x"
p a31, $g31, b31.v
# a block that answers its parameter with a store on it
a32 = [3, 1, 2]
$g32 = [4, 5].inject(a32) { |m, x| m << x }
$g32 << "x"
p a32, $g32, a32.equal?($g32)
# the block's value of a Mutex's synchronize, and an attribute's `||=`
class Shelf
  attr_accessor :v
  def initialize(v) = (@v = v; @lock = Mutex.new)
  def rows = @lock.synchronize { @v }
end
a33 = [3, 1, 2]
s33 = Shelf.new(a33)
@i33 = s33.rows
@i33 << "x"
p a33, @i33, s33.v
