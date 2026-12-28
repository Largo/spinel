# A Method of a class value that names no one class (`self.class.method(:cm)` in a class another class inherits from)
# runs that class's method: called directly, out of an Array, and as a Proc.
class ClassValueTarget
  def self.cm(a) = [:target, a]
  def direct = self.class.method(:cm).call(3)
  def direct_proc = self.class.method(:cm).to_proc.call(3)
  def poly = (a = [self.class.method(:cm)]; a[0].call(3))
  def poly_proc = (a = [self.class.method(:cm)]; a[0].to_proc.call(3))
end
class ClassValueSub < ClassValueTarget
  def self.cm(a) = [:sub, a]
end

[ClassValueTarget.new, ClassValueSub.new].each do |o|
  p o.direct, o.direct_proc, o.poly, o.poly_proc
end
p ClassValueTarget.new.direct, ClassValueSub.new.poly_proc
