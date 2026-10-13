# respond_to? on a class or module read out of a slot that holds other values
# answers the names Module and Class define: `[A, 1].first.respond_to?(:superclass)`
# was false (a superclass walk over such a value gave up early).
class A; end
module M; end
class B
  def self.call(x) = x
end
k = [A, 1].first
mm = [M, 1].first
b = [B, 2].first
p k.respond_to?(:superclass), k.respond_to?(:new), k.respond_to?(:name), k.respond_to?(:ancestors), k.respond_to?(:zork)
p mm.respond_to?(:superclass), mm.respond_to?(:new), mm.respond_to?(:name), mm.respond_to?(:module_function)
p b.respond_to?(:call), b.respond_to?(:superclass)
