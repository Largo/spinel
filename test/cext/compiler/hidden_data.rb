require_relative "hidden_data"

def try
  yield
rescue TypeError => e
  e.message
end

p HiddenData.take("a"), HiddenData.take(:b)
500.times { |i| "junk #{i}" }
GC.start
p HiddenData.take(3), HiddenData.take(nil)
h = HiddenData.handle
p h.class, HiddenData.data?(h), HiddenData.data?(Object.new), h == HiddenData.handle
p HiddenData.take_handle(h, "first"), HiddenData.take_handle(h, "second")
h.instance_variable_set(:@note, "noted")
2000.times { |i| HiddenData.take_handle(HiddenData.handle, i) }
GC.start
p HiddenData.take_handle(h, "third"), h.instance_variable_get(:@note), HiddenData.any_freed?
p try { HiddenData.take_handle(Object.new, 1) }, try { HiddenData.take_handle("text", 1) }, try { HiddenData.as_other(h) }
