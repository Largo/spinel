# A constant table whose value the compiler can work out is data of the
# program (docs/internals/baked-tables.md): an Integer array, a Float array,
# rows of Integers, a table of a class body, and a frozen one.
# present: SP_STATIC_TAB_MAKE
# present: sp_static_tab_i0
# present: sp_static_tab_f1
# present: sp_static_tab_p2
# present: sp_static_tab_a3
# present: sp_static_tab_a4
A = [3, 1, 4]
B = [0.5, 1.5]
C = (0..3).map { |i| (0..2).map { |j| i * 3 + j } }
class K
  SIDE = 4
  T = Array.new(SIDE) { |i| i * i }
end
D = [0x10, 0x20, 0x40].freeze
p A, B, C, K::T, D, D.frozen?
C[1] << 99
A.unshift(7)
p A, C
# A program that hides methods of its own classes changes none of Array's:
# `require "singleton"` and a builder's block do. And a statement that runs
# once has the C compiler drop the code as written.
# present: sp_static_tab_a5
# present: if (SP_STATIC_TABLES)
# absent: SP_STATIC_TAB_ONCE(
require "singleton"
class Only
  include Singleton
  def table = E
end
S = Struct.new(:a, :b) do
  private(*members)
  private_class_method :new
  def self.make = new(1, 2)
end
E = Array.new(4) { |i| [i, i * i] }
p Only.instance.table, S.make.class
