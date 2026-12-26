# A method's class_eval replaces methods of a module and a class that a file loaded later, in a method, opens again: the
# calls before it answer the first ones, whether that file has run by then or not. A constant's removal by send there
# defines no method.
module Engine
  def self.name_of(x) = "first #{x}"
end
class Part
  def label = "part"
end

def load_more = require_relative("class_eval_in_method_beside_late_file_lib/more")

def replace
  Engine.module_eval do
    def self.name_of(x) = "second #{x}"
  end
  Part.class_eval do
    def label = "part again"
  end
end

def all
  p Engine.name_of(1), Part.new.label
  p Engine.respond_to?(:extra), Part.new.respond_to?(:extra)
  p Engine.extra
rescue NoMethodError => e
  puts e.message
end

all
load_more
all
replace
all
