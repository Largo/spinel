# x.each.with_index(offset).map { } walks x as the offset leaves it, x being a boxed Hash or Array
def try
  yield
rescue => e
  "#{e.class}: #{e.message}"
end

def hash = [{ a: 1 }, 0][0]
def array = [[1, "b"], 0][0]

h = hash
p h.each.with_index((h[:b] = 2; 3)).map { |entry, i| h.delete(:zz); [entry, i] }, h
h = hash
p h.each.with_index((h[:b] = 2; 3)).map { |entry, i| [entry, i] }
h = hash
p h.each.with_index((h[:b] = 2; 3)).to_a
h = hash
p h.each.with_index((h[:b] = 2; 3)).select { |entry, i| h.delete(:zz); i > 3 }
h = hash
p h.each.with_index((h[:b] = 2; 3)).count { |entry, i| i > 2 }
h = hash
p(try { h.each.with_index((h[:b] = 2; 3)).map { |entry, i| h[:c] = 3; i } }, h)
h = hash
p(try { h.each.with_index(raise("no offset")).map { |entry, i| i } })
h[:c] = 3
p h

a = array
p a.each.with_index((a << 3; 1)).map { |x, i| [x, i] }
a = array
p a.each.with_index((a << 3; 1)).reject { |x, i| a << 4 if a.size < 5; i == 2 }, a
a = array
p a.each.with_index((a = nil; 1)).map { |x, i| [x, i] }, a
h = hash
p h.each.with_index((h = nil; 1)).map { |x, i| [x, i] }, h

def offset(log) = (log << :offset; 2)
def items(log) = (log << :items; [[7, "x"], 0][0])
log = []
p items(log).each.with_index(offset(log)).map { |x, i| log << i; x }, log
