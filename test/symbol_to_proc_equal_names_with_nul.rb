# The Procs of two Symbols are one key where the names are, all of the names' bytes
a = :"a\0b".to_proc
b = :"a\0c".to_proc
p a == b, a == :"a\0b".to_proc, a.eql?(b), a.hash == b.hash, a.hash == :"a\0b".to_proc.hash
p({ a => 1 }[b], { a => 1 }[:"a\0b".to_proc])
c = :a.to_proc
p a == c, { c => 1 }[a], c == :a.to_proc
names = [:"x\0y", :"x\0z", :x, :"x\0y"]
p names.map(&:to_proc).uniq.size
n = [:"q\0r", 1][0]
p n.to_proc == :"q\0r".to_proc, n.to_proc == :q.to_proc
