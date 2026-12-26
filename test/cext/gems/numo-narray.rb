# gem: numo-narray 0.9.2.1
require "numo/narray"

def raised
  yield
rescue StandardError => e
  puts "#{e.class}: #{e.message}"
end

# creation
p Numo::NArray::VERSION, Numo::DFloat.superclass, Numo::NArray::ShapeError.ancestors.include?(StandardError)
a = Numo::DFloat.new(2, 3).seq
p a, a.shape, a.ndim, a.size, a.empty?, a.class
p Numo::Int32.zeros(2, 2), Numo::Int32.ones(3), Numo::DFloat.eye(3)
p Numo::Int32[1, 2, 3], Numo::Int32[[1, 2], [3, 4]], Numo::NArray[1, 2.5], Numo::NArray[1, 2], Numo::NArray[1..5]
p Numo::DFloat.linspace(0, 1, 5), Numo::DFloat.logspace(0, 2, 3), Numo::Int32.new(4).fill(7), Numo::DFloat.new(3).seq(1, 0.5)
p Numo::Int32.cast([[1, 2], [3, 4]]), Numo::DFloat.cast([1, 2, 3]), Numo::RObject["a", :b, nil, [1, 2]]
p Numo::Int8[127] + 1, Numo::UInt8[255] + 1, Numo::Int64[2**40] * 4, Numo::UInt16[1, 2].to_a
p Numo::SFloat[1.5, 2.25], Numo::DComplex[Complex(1, 2), 3], Numo::SComplex[1, Complex(0, 1)]

# arithmetic, with a number on either side
b = Numo::DFloat[[1, 2, 3], [4, 5, 6]]
p a + b, a - b, a * b, a / b, b % 4, b**2, -b, a + 1, 10 - b, 2.0 * b, b + [1, 2, 3]
i = Numo::Int32[7, -8, 9]
p i / 2, i % 3, i.divmod(2), i & 3, i | 8, i ^ 1, ~i, i << 1, i >> 1, i + 1.5, (i + Numo::DFloat[1, 2, 3]).class
p Numo::Int32[1, 2] + Numo::Int64[3, 4], (Numo::Int32[1, 2] + Numo::Int64[3, 4]).class, Numo::Int32[1, 2] * Complex(0, 1)
p a.dot(b.transpose), Numo::DFloat[1, 2, 3].dot(Numo::DFloat[4, 5, 6]), a.dot(Numo::DFloat[1, 0, 1])

# elements, slices, views
p a[1, 2], a[4], a[-1, -1], a[0, true], a[true, 1], a[1, 0..1], a[true, [2, 0]], a[false, 0], a[1, 1...3], a[true, (0..-1) % 2]
a[0, 0] = 100
a[1, true] = [7, 8, 9]
a[true, 2] = -1
p a, a.at([0, 1], [0, 2]), a.slice(0, 0..1), a[a > 5]
v = a[true, 0]
v[0] = 42
p a[0, 0], v, v.store([5, 6]), a
c = a.dup
c[0, 0] = 0
p a[0, 0], c[0, 0], a == c, a == a.dup, a.eq(c), a.ne(c)
raised { a[5, 5] }
raised { a[1, 2, 3] }
raised { a + Numo::DFloat[1, 2] }
raised { Numo::NArray.new(1) }
raised { Numo::Int32["x"] }

# shape
d = Numo::Int32.new(2, 3, 2).seq
p d.reshape(3, 4), d.reshape(nil, 6), d.transpose.shape, d.transpose(1, 0, 2).shape, d.flatten, d.reshape(4, 3).swapaxes(0, 1)
p d.expand_dims(0).shape, d.reverse(2)[0, true, true], d.sum(axis: 1), d.sum(axis: [0, 2]), d.sum(0).shape, d.diagonal.shape
p Numo::Int32[1, 2].concatenate(Numo::Int32[3]), Numo::NArray.vstack([Numo::Int32[1, 2], Numo::Int32[3, 4]])
p Numo::NArray.hstack([Numo::Int32[1, 2], Numo::Int32[3, 4]]), Numo::NArray.dstack([Numo::Int32[1, 2], Numo::Int32[3, 4]]).shape
p Numo::Int32[[1, 2], [3, 4]].tile(2), Numo::Int32[1, 2].repeat(2), Numo::Int32[1, 2, 3, 4].split(2), Numo::Int32[1, 4, 9].diff
p Numo::Int32[1, 2, 3].insert(1, 9), Numo::Int32[1, 2, 3].delete(1), Numo::Int32[1, 2, 3].append(Numo::Int32[4])
p Numo::DFloat[[1, 2], [3, 4]].rot90, Numo::DFloat[[1, 2], [3, 4]].fliplr, Numo::DFloat[[1, 2], [3, 4]].flipud
p Numo::DFloat[[1, 2], [3, 4]].triu, Numo::DFloat[[1, 2], [3, 4]].tril, Numo::DFloat[[1, 2], [3, 4]].trace
p Numo::DFloat[1, 2].outer(Numo::DFloat[3, 4]), Numo::DFloat[1, 2].inner(Numo::DFloat[3, 4]), Numo::DFloat[1, 2].kron(Numo::DFloat[1, 1])
p Numo::DFloat[1, 2, 3].percentile(50), Numo::DFloat[[1, 2, 4], [2, 1, 5]].cov, Numo::DFloat[1, 2].to_a

# reductions
e = Numo::DFloat[[3, 1, 2], [9, 7, 8]]
p e.sum, e.prod, e.mean, e.min, e.max, e.minmax, e.stddev, e.var, e.rms, e.ptp, e.median
p e.mean(1), e.max(axis: 0), e.min(axis: 1, keepdims: true), e.max_index, e.min_index, e.argmax(axis: 1), e.argmin(axis: 0)
p e.cumsum, e.cumprod(axis: 1), e.sort, e.sort_index, e.sort(axis: 0), e.mulsum(e), Numo::DFloat[1, Float::NAN, 3].sum(nan: true)
p Numo::Int32[1, 1, 2, 5].bincount, Numo::Int32[1, 1].bincount(minlength: 4), Numo::DFloat[0.1].kahan_sum
p Numo::Int32.maximum([3, 1], [2, 2]), Numo::Int32.minimum([3, 1], [2, 2])

# comparisons and bits
t = e > 2
p t, t.class, t.count_true, t.count_false, t.where, t.where2, t.all?, t.any?, t.none?, ~t, t & (e < 9), t | (e < 2), t ^ t
p e.ge(3), e.le(3), e.lt(3), e.gt(3), e.eq(9).to_a, Numo::Bit[1, 0, 1].to_a, Numo::Bit.new(3).fill(1), t.mask(e)
p Numo::DFloat[1, Float::NAN, Float::INFINITY].isnan, Numo::DFloat[1, Float::NAN, Float::INFINITY].isfinite, Numo::DFloat[-Float::INFINITY].isneginf

# rounding, signs, math
f = Numo::DFloat[-1.5, 0.25, 2.5]
p f.abs, f.floor, f.ceil, f.round, f.trunc, f.rint, f.sign, f.square, f.reciprocal, f.clip(-1, 1), f.copysign(-1), f.signbit
p f.modf, Numo::NMath.frexp(Numo::DFloat[8]), f.deg2rad.rad2deg
g = Numo::DFloat[1, 4, 9]
p Numo::NMath.sqrt(g), Numo::NMath.exp(Numo::DFloat[0, 1]), Numo::NMath.log(g), Numo::NMath.log2(Numo::DFloat[1, 8]), Numo::NMath.log10(Numo::DFloat[1, 100])
p Numo::NMath.sin(g), Numo::NMath.cos(g), Numo::NMath.tan(g), Numo::NMath.atan2(g, 2), Numo::NMath.hypot(Numo::DFloat[3], Numo::DFloat[4])
p Numo::NMath.sinh(g), Numo::NMath.cbrt(Numo::DFloat[27]), Numo::NMath.erf(Numo::DFloat[0.5]), Numo::NMath.sqrt(Numo::DComplex[-4]), Numo::DFloat::Math.sqrt(4)
z = Numo::DComplex[Complex(3, 4), Complex(1, -1)]
p z.abs, z.real, z.imag, z.conj, z.arg, z * z, z.sum
z.real = [5, 6]
p z

# casts and conversions
p Numo::Int32.cast(f), f.to_a, e.to_a, Numo::DFloat.cast(i), Numo::Int32.cast(3), e.cast_to(Numo::Int32), Numo::Bit.cast([0, 2]), Numo::RObject.cast(i).to_a
s = Numo::Int16[1, 2, -3].to_binary
p s, Numo::Int16.from_binary(s), Numo::Int16.from_binary(s, [3, 1]), Numo::Int16.new(3).tap { |n| n.store_binary(s) }, Numo::Int16[1, 2].byte_size
p Numo::Int32.byte_size, Numo::DFloat::EPSILON, Numo::Int8::MAX, Numo::Int8::MIN, Numo::DFloat::MAX, Numo::Int32::UPCAST[Numo::DFloat]
p Numo::Int32[1].coerce(2), Numo::Int32[7].extract, Numo::Int32[1, 2].extract, Numo::Int16[256].swap_byte, Numo::Int16[1].host_order?
p Marshal.load(Marshal.dump(e))

# iteration
n = 0
Numo::Int32[1, 2, 3].each { |x| n += x }
p n
Numo::Int32[[1, 2], [3, 4]].each_with_index { |x, r, q| print [x, r, q], " " }
puts
p Numo::Int32[1, 2, 3].map { |x| x * x }, Numo::DFloat[1, 2].map_with_index { |x, k| x * k }, Numo::Int32[1, 2, 3].to_a.sum
p Numo::Int32[1, 2, 3].inplace.map { |x| x + 1 }, Numo::Int32[1, 2, 3].tap { |x| x.inplace + 10 }, Numo::Int32[3, 4].each_over_axis.map(&:itself)
w = Numo::Int32[1, 2, 3]
w.inplace * 2
p w, w.inplace?, w.contiguous?, w[(0..-1).step(2)].contiguous?

# random numbers, under a seed
Numo::NArray.srand(42)
r = Numo::DFloat.new(100).rand
p r.min >= 0, r.max < 1, r[0..2], Numo::Int32.new(5).rand(10), Numo::DFloat.new(3).rand_norm(0, 1)

# printing long arrays
p Numo::Int32.new(100).seq, Numo::Int32.new(30, 2).seq, Numo::DFloat.new(0), Numo::DFloat[1e-10, 1e10], Numo::Int32.new(2, 0)
