# FFI::Pointer.new(pointer) and Pointer.new(type, pointer) are views of the
# pointer's memory: they have its size, and keep it alive.
require "ffi"
m = FFI::MemoryPointer.new(:char, 16)
a = FFI::Pointer.new(:int, m); b = FFI::Pointer.new(m); c = FFI::Pointer.new(:int, 4096); d = FFI::Pointer.new(4096)
[a,b,c,d].each { |x| p [x.type_size, x.size, x.address == m.address] }
begin; a.put_int(16, 1); rescue IndexError => e; puts e.message; end
p (a + 4).size, a.slice(4, 8).size

def view(i)
  m = FFI::MemoryPointer.new(:int64)
  m.put_int64(0, i)
  FFI::Pointer.new(:int64, m)
end
views = (0...200).map { |i| view(i) }
GC.start
junk = (0...2000).map { |i| "x" * (i % 40) }
p views.each_with_index.all? { |v, i| v.get_int64(0) == i }, junk.size
