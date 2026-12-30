# The ends of a Range of true, false, nil or another object without members
# to walk are compared by their <=>, so (true..true) has true as its smallest
# and its largest.
def try(name)
  puts "#{name}: #{yield.inspect}"
rescue => e
  puts "#{name}: #{e.class}: #{e.message}"
end

try("min") { (true..true).min }
try("max") { (true..true).max }
try("minmax") { (true..true).minmax }
try("false") { (false..false).min }
try("open") { (true...true).min }
r = (true..true)
try("held min") { r.min }
try("held max") { r.max }
try("held minmax") { r.minmax }
try("cover") { r.cover?(true) }
try("to_a") { r.to_a }
x = [true, 1][0]
try("boxed end min") { (x..x).min }
try("boxed end max") { (x..x).max }
boxes = [(true..true), 1]
try("boxed min") { boxes[0].min }
try("boxed max") { boxes[0].max }
try("arrays min") { ([1]..[2]).min }
try("arrays max") { ([1]..[2]).max }
try("arrays back") { ([2]..[1]).max }
try("size") { r.size }
try("no begin") { (nil..true).size }
class V
  def <=>(other) = 0
  def inspect = "V"
end
v = V.new
try("object min") { (v..v).min }
try("object max") { (v..v).max }
try("object open") { (v...v).min }
