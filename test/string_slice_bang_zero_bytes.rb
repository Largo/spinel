# String#slice!(str) looks for the whole of str, past a zero byte, as String#include? does.
s = +""
p s.slice!("\x00\x00".b), s
s = +"ab"
p s.slice!("b\x00"), s
s = +"a\x00b\x00c"
p s.slice!("\x00b\x00"), s
s = +"a\x00b"
p s.slice!("b"), s
p s.slice!("\x00"), s
p s.slice!(""), s
s = +"xay"
p s.slice!("a"), s
