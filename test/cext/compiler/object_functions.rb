require_relative "object_functions"

def try
  p yield
rescue => e
  p [e.class, e.message]
end
def object_helper(x) = [:helper, x]
def Decimal(text) = "decimal #{text}"
class ObjectFunctionsOwn
  def format(*a) = [:own, *a]
end
[Object, ObjectFunctions, ObjectFunctionsOwn.new, 5, nil, "s"].each do |receiver|
  try { ObjectFunctions.helper(receiver, 1) }
  try { ObjectFunctions.format2(receiver, 12) }
end
try { ObjectFunctions.call1(:Integer, "12") }
try { ObjectFunctions.call1(:Decimal, "1.5") }
try { ObjectFunctions.decimal("123456789.123456789") }
try { ObjectFunctions.rational(6, 4) }
["12", "-9223372036854775808", "9223372036854775807", "9223372036854775808", "-9223372036854775809",
 "123456789012345678901234567890", " 12 apples", "1_000", "", "apples", "0x1f"].each do |text|
  [10, 16, 0].each { |base| try { [text, base, ObjectFunctions.number(text, base)] } }
  try { [text, ObjectFunctions.strict_number(text, 10)] }
end
%w[0x1f 010 0b11 0o17 -0x1f 0d12 12 +0X1F].each do |text|
  [0, 10, 16, 8, 2, -8, -10, -16, -1, -2].each do |base|
    try { [text, base, ObjectFunctions.number_forms(text, base)] }
    try { [text, base, ObjectFunctions.strict_number(text, base)] }
    try { [text, base, ObjectFunctions.strict_cstr(text, base)] }
  end
end
[ObjectFunctionsOwn, Object].each { |c| try { ObjectFunctions.allocated(c).class } }
[Kernel, ObjectFunctions, 5, nil, "Object"].each { |c| try { ObjectFunctions.allocated(c) } }
