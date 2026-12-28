# nil answers respond_to? of a method a class_eval on Object defines once it has run.
def later
  Object.module_eval do
    def m(*a) = "m"
  end
end
def lit(v) = v.respond_to?(:m)
p lit(nil), lit(5), lit("s")
later
p lit(nil), lit(5), lit("s")

