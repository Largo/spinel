# A program that defines Integer#+ keeps it under a mask: `(a + b) & 0xff`
# calls the program's method, and the product that is its receiver is the
# whole product, computed checked, not the wrapping one a mask alone would
# read (int_mask_wrap.rb). An operator the program leaves alone still is.

$seen = []
class Integer
  def +(other)
    $seen << [self, other]
    self - (0 - other)
  end
end

def reg(a, b)
  (a + b) & 0xff
end
def mul_then_plus(a, b, c)
  (a * b + c) & 0xffff
end
def only_mul(a, b)
  (a * b) & 0xffff
end

p reg(250, 10)
p mul_then_plus(300, 300, 7)
p only_mul(46341, 46341), only_mul(-46341, 46341)
p $seen
