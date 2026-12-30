# spinel: gc-stress
# `next value` in the block of map, sort_by, a yielding method, ... inside a loop: the loop's poll for a signal ran
# between the value and its use, and a collection there freed it.
def two(x) = [x, 1]
def boom = (raise "e")
def a1(x)
  r = nil
  2.times { begin; boom; rescue; 7; end; r = [1, 2, 3].map { |v| next two(x) if v == 2; [v, x] } }
  r
end
def a2(x)
  r = nil
  2.times { begin; boom; rescue; 7; end; r = [1, 2, 3].flat_map { |v| next two(x) if v == 2; [v, x] } }
  r
end
def a3(x)
  r = nil
  2.times { begin; boom; rescue; 7; end; r = [1, 2, 3].map { |v| begin; next two(x) if v == 2; ensure; $s = "q" + v.to_s; end; [v, x] } }
  r
end
def a4(x)
  r = nil
  2.times { begin; boom; rescue; 7; end; r = [1, 2, 3].to_h { |v| next ["k" + v.to_s, two(x)] if v == 2; [v.to_s, [x]] } }
  r
end
def a5(x)
  r = nil
  2.times { begin; boom; rescue; 7; end; r = [1, 2, 3].inject([]) { |s, v| next s + two(x) if v == 2; s + [v] } }
  r
end
def a6(x)
  r = nil
  2.times { begin; boom; rescue; 7; end; r = [3, 2, 1].sort_by { |v| next "a" + x.to_s if v == 2; "b" + v.to_s } }
  r
end
def a7(x)
  r = nil
  2.times { begin; boom; rescue; 7; end; r = Array.new(3) { |v| next "a" + x.to_s if v == 2; "b" + v.to_s } }
  r
end
def y(x) = yield(x)
def a8(x)
  r = nil
  2.times { begin; boom; rescue; 7; end; r = [y(1) { |v| next "a" + x.to_s if v == 1; "b" }, y(2) { |v| begin; next "c" + x.to_s; ensure; $s = "z" + v.to_s; end }] }
  r
end
def a9(x)
  r = nil
  2.times { begin; boom; rescue; 7; end; r = [1, 2, 3].map { |v| begin; next "s" + v.to_s if v == 2; ensure; $s = "q" + v.to_s; end; "t" + v.to_s } }
  r
end
def a10(x)
  r = nil
  2.times { begin; boom; rescue; 7; end; r = [1, 2, 3].group_by { |v| next "s" + (v % 2).to_s if v > 1; "t" + v.to_s } }
  r
end
def a11(x)
  i = 0; r = nil
  while i < 2
    i += 1
    r = [1, 2, 3].map { |v| begin; next two(v) if v == 2; ensure; $s = [v] * 3; end; [v, 9] }
  end
  r
end
def a12(x)
  r = nil
  2.times { begin; boom; rescue; 7; end; r = [[1, "x"], [2, 3.5]].map { |v, w| next [w, v] if v == 2; [v, w, "u" + v.to_s] } }
  r
end
def a13(x)
  r = nil
  2.times { begin; boom; rescue; 7; end; r = loop { break [x, "b" + x.to_s] } }
  r
end
def a14(x)
  r = nil
  2.times { begin; boom; rescue; 7; end; r = [1, 2].each { |v| begin; break [x, "b" + x.to_s]; ensure; $s = "e" + v.to_s; end } }
  r
end
p a1(5), a2(5), a3(5), a4(5), a5(5), a6(5), a7(5), a8(5), a9(5), a10(5), a11(5), a12(5), a13(5), a14(5)
