require_relative "kernel_sends"

class OwnSends
  def format(*args) = "own #{args}"
  private def Integer(value) = "mine #{value}"
end

[1.5, nil, :a, 3, "x", [1], {a: 1}, Kernel, String, OwnSends.new].each do |object|
  p KernelSends.integer(object, "12"), KernelSends.text(object, "%03d", 7)
  KernelSends.shown(object, "shown")
end
p KernelSends.complex(1.0, 2.0), KernelSends.complex(1, 0.5), KernelSends.by_id(3, 4), KernelSends.many_ids(40)
p KernelSends.constant(KernelSends, "LIMIT"), KernelSends.constant(KernelSends, :LIMIT)
begin
  KernelSends.integer(1, "x")
rescue ArgumentError => e
  puts e.message
end
