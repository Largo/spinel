# A String, an Integer, a Float or an Array that answers nil, beside a class of the program with a method of the name that
# answers something else.
class Boxed
  def bsearch_index = [1]
  def index(x) = x == "nil" ? nil : [x]
  def rindex(x) = x == "nil" ? nil : [x]
  def getbyte(x) = x == 9 ? nil : [x]
  def nonzero? = nil
  def delete_at(i) = i > 5 ? nil : [i]
  def casecmp(x) = [x]
  def find_index(x) = [x]
  def byterindex(x) = [x]
  def ord = [1]
  def infinite? = [1]
end
b = Boxed.new
s = ["abc", b]
p s[0].index("nil"), s[1].index("nil"), s[0].index("c")
p s[0].rindex("nil"), s[1].rindex("nil"), s[0].rindex("c")
p s[0].getbyte(9), s[1].getbyte(9), s[0].getbyte(1)
p s[0].casecmp("\xff"), s[1].casecmp("x"), s[0].casecmp("abc")
p s[1].byterindex("x")
p s[0].byterindex("b")
n = [0, b]
p n[0].nonzero?, n[1].nonzero?
f = [1.5, b]
p f[0].infinite?, f[1].infinite?
a = [[1, 2], b]
p a[0].delete_at(9), a[1].delete_at(9), a[0].find_index(8), a[1].find_index(3), a[0].index(7)
p s[0].byterindex("z"), s[0]&.byterindex("z"), s[0]&.byterindex("c"), s[1]&.byterindex("z")
