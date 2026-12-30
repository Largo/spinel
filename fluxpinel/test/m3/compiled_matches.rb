# What a compiled call does with $~ can change later: a method that could not match gets one that matches, and $~ gets a
# second name.

# a block that is yielded to: an operator of the block becomes one that matches
def twice(a, b)
  "q" =~ /(q)/
  yield a, b
end
def home(s, r)
  "home" =~ /home/
  twice(s, r) { |x, z| x - z }
  $~[0]
end
100.times { home(5, 3) }
class String
  def -(o) = o
end
100.times { home("abc", /b/) }
p home("abc", /b/)
class String
  alias_method :-, :=~
end
p home("abc", /b/)

# a method that reads a global, which is $~ from now on
def last = [$last]
def first_match
  "a" =~ /(a)/
  last
end
def second_match
  "b" =~ /(b)/
  last
end
100.times { first_match }
alias $last $~
p first_match
100.times { second_match }
p second_match

# and one that matches by send
$rx = /b/
def by_send(s)
  $mine
  s.send(:=~, $rx)
end
def one = by_send("abc")
100.times { one }
alias $mine $~
def two
  "zz" =~ /z/
  by_send("abc")
  $~[0]
end
100.times { two }
p two
