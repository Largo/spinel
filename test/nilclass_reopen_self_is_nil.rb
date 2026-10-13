# A method reopened on NilClass sees self as nil: `def me = self` answered
# false (self was typed as a boolean), directly and through a boxed receiver
# (Liquid's NilClass#to_liquid rendered every undefined variable "false").
class NilClass
  def me = self
  def tos = self.to_s
  def tern = self ? 1 : 2
  def pair = [self, 1]
  def orv = self || "dflt"
end
class String
  def me = self
end
p nil.me, nil.tos, nil.tern, nil.pair, nil.orv
[nil, "s"].each { |v| p v.me }
p [nil, "a", nil].map(&:me).compact
h = {a: nil}
p h[:a].me
p h[:b].me.nil?
