k = [Integer, String]
p k.map { |c| c.method_defined?(:upcase) }
c = k.last
p c.method_defined?(:upcase)

# a visibility word that names a builtin's method, in a subclass of the builtin
class QuietText < String
  private :downcase
end
class LoudText < QuietText
  public :downcase
end
class QuietList < Array
  protected :push
  private :first
end
[QuietText, LoudText, String].each do |k|
  p [k.method_defined?(:downcase), k.public_method_defined?(:downcase), k.private_method_defined?(:downcase),
     k.private_method_defined?(:downcase, false), k.method_defined?(:downcase, false)]
end
[QuietList, Array].each do |k|
  p [k.public_method_defined?(:push), k.protected_method_defined?(:push), k.private_method_defined?(:first), k.method_defined?(:first)]
end
