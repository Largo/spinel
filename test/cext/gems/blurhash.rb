# gem: blurhash 0.1.8
require "blurhash"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end

# a picture made here: width x height x 3 bytes
def picture(width, height) = Array.new(width * height * 3) { |i| x, y = (i / 3) % width, (i / 3) / width; yield(x, y)[i % 3] }
grey = picture(16, 8) { |_x, _y| [128, 128, 128] }
ramp = picture(32, 24) { |x, y| [x * 8, y * 10, 255 - x * 8] }
noise = picture(20, 20) { |x, y| [(x * 37 + y * 91) % 256, (x * y * 13) % 256, (x + y) % 2 * 255] }
black = [0] * (10 * 10 * 3)
white = [255] * (10 * 10 * 3)

{grey: [16, 8, grey], ramp: [32, 24, ramp], noise: [20, 20, noise], black: [10, 10, black], white: [10, 10, white]}.each do |name, (w, h, px)|
  try(name) { Blurhash.encode(w, h, px) }
  [[1, 1], [1, 9], [9, 1], [3, 3], [5, 4], [9, 9]].each do |x, y|
    try("#{name} #{x}x#{y}") { s = Blurhash.encode(w, h, px, x_comp: x, y_comp: y); [s, s.size, s.encoding, Blurhash.components(s)] }
  end
end
try("one pixel") { Blurhash.encode(1, 1, [255, 0, 0]) }
try("one pixel all") { Blurhash.encode(1, 1, [255, 0, 0], x_comp: 9, y_comp: 9) }
try("components out of range") { [[0, 3], [3, 0], [10, 1], [1, 10], [-1, 1]].map { |x, y| Blurhash.encode(10, 10, white, x_comp: x, y_comp: y) } }
try("components") { [Blurhash.components("LFE.@D9F01_2%L%MIVD*9Goe-;WB"), Blurhash.components("0"), Blurhash.components("abcdef"), Blurhash.components("")] }
try("components nil") { Blurhash.components(nil) }
try("valid?") { ["LFE.@D9F01_2%L%MIVD*9Goe-;WB", "LFE", "", "L"].map { |s| Blurhash.respond_to?(:valid_blurhash?) ? Blurhash.valid_blurhash?(s) : nil } }
try("decode83") { ["0", "~", "10", "TK", "", "zz"].map { |s| Blurhash::Base83.decode83(s) } }
try("unknown keyword") { Blurhash.encode(1, 1, [0, 0, 0], z_comp: 1) }
try("bytes") { Blurhash.encode(4, 4, ("\x10\x80\xf0" * 16).b.bytes) }
try("missing") { Blurhash.encode(1, 1) }
try("not numbers") { Blurhash.encode(1, 1, ["a", "b", "c"]) }
try("width") { Blurhash.encode("1", 1, [0, 0, 0]) }
try("nil pixels") { Blurhash.encode(1, 1, nil) }
try("version") { Blurhash::VERSION }
try("Unblurhash") { Blurhash::Unblurhash.singleton_methods.sort }
