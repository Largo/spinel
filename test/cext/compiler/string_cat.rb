require_relative 'string_cat'
def show(s) = puts("#{s.inspect} #{s.encoding} #{s.bytesize} #{s.valid_encoding?} #{s.ascii_only?}")
def try
  show yield
rescue => e
  puts "#{e.class}: #{e.message}"
end
lists = [["\xff", "\0"], ["\xff\0"], ["a", "b"], [], ["\xff".b, "\0".b], ["", ""], ["h\u00e9", "l"], ["a" * 70, "\u00e9"], ["\xc3", "\xa9"]]
[nil, "", "x", "\u00e9", "\xff".b, "bin".b].each do |to|
  lists.each { |l| try { StringCat.cat(to, l) } }
  try { StringCat.cat_inner(to) }
  try { StringCat.catf(to, "h\u00e9") }
  try { StringCat.catf_value(to, :sym) }
  try { StringCat.catf_value(to, 1.5) }
  ["a", "\u00e9", "\xff".b, ""].each do |text|
    try { StringCat.append(to, text) }
    try { StringCat.enc_cat(to, text, true) }
    try { StringCat.enc_cat(to, text, false) }
  end
end
s = +"ab\u00e9"
3.times { StringCat.cat_self(s) }
show s
try { StringCat.cat_self("frozen".freeze) }
try { StringCat.negative }
