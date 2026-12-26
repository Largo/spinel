# A converter class the program holds under a path of its own: the encodings
# its `new` names only the run knows
module Held; end
Held::Converter = Encoding::Converter
def join(a, b) = "#{a}_#{b}"
p Held::Converter.new(join("Shift", "JIS"), "UTF-8").convert("\x82\xA0".b)
