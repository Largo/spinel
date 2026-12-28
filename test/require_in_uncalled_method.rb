# A file only a method nothing calls requires, which requires two files of its
# own: the constants of the first, read in a class body of the second, are the
# first's own, so that the second compiles when a call by name reaches it.
def load_names = require_relative("require_in_uncalled_method/top")

class Plain
  def key = 1
end

thing = ARGV[0] ? Names::Entry.new : Plain.new
p thing.key
p defined?(Names::Entry) ? 1 : 0 if ARGV[0]
