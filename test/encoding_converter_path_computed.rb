# A converter whose list of steps names an encoding only the run computes
def join(a, b) = "#{a}_#{b}"
c = Encoding::Converter.new([[join("Shift", "JIS"), "UTF-8"], ["UTF-8", "UTF-16LE"]])
p c.convert("\x82\xA0".b).b
