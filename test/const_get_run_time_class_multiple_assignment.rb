# const_get of a run-time name on a run-time class finds the constants of a multiple assignment and of `||=`, and takes
# no name with a NUL in it for the builtin's that stands before the NUL
module M
  A, B = 1, "two"
  C, (D, *E) = 3, [4, 5, 6]
  F ||= [7]
end
class K
  X, Y = [1], { a: 2 }
end
M::Late, K::Other = :late, 7
M::Path ||= 1.5
Top, Top2 = 8, 9
TOP3 ||= "ten"

def try
  p yield
rescue NameError, TypeError => e
  p [e.class, e.message.tr("\0", "0")]
end

[M, K, Object, Float].each do |k|
  %w[A B C D E F X Y Late Other Path Top Top2 TOP3].each { |n| try { k.const_get(n) }; try { k.const_defined?(n) } }
end
%w[A B C D E F].each { |n| try { M.const_get(n) } }
%w[Top Top2 TOP3 K M::A K::Other M::Path].each { |n| try { Object.const_get(n) } }
[Float, Object, Math].each do |k|
  ["DIG\0x", "PI\0", "RUBY_VERSION\0Extra", "\0", "PI", "DIG"].each { |n| try { k.const_get(n) }; try { k.const_defined?(n) } }
end
