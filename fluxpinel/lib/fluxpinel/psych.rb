# psych.rb -- loaded after the psych package of spinel.
#
# The package builds no object of a class of the program, since a compiled
# program has no class by its name. The interpreter has: a mapping with
# the tag !ruby/object:Name is an instance of Name with the keys as its
# instance variables, as in Psych, for a load that permits the class.

module Psych
  class SpParser
    alias __fx_tagged_mapping tagged_mapping

    def tagged_mapping(tag, h)
      if tag =~ /\A!ruby\/object:(.+)\z/ && $1 != "Hash"
        name = $1
        raise DisallowedClass.new("load", name) unless @res.permits?(name)
        klass = begin
          name.split("::").inject(Object) { |m, n| m.const_get(n, false) }
        rescue NameError
          raise ArgumentError, "undefined class/module #{name}"
        end
        obj = klass.allocate
        h.each { |k, v| obj.instance_variable_set("@#{k}", v) }
        return obj
      end
      __fx_tagged_mapping(tag, h)
    end
  end
end
