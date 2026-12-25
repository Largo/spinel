# psych.rb -- loaded after the psych package of spinel.
#
# The package builds no object of a class of the program, since a compiled
# program has no class by its name. The interpreter has: a mapping with
# the tag !ruby/object:Name is an instance of Name with the keys as its
# instance variables, as in Psych, for a load that permits the class.

module Psych
  # What init_with gets: the mapping of the object and its tag.
  class FxCoder
    attr_reader :tag, :map

    def initialize(tag, map)
      @tag = tag
      @map = map
    end

    def type = :map
    def [](key) = @map[key]
    def []=(key, value)
      @map[key] = value
    end
  end

  # Most YAML is plain: block mappings and sequences of scalars. The
  # interpreter reads that natively (src/yaml.c) and answers [value], or nil
  # for a document with anything else in it and for every error, which the
  # parser in Ruby then reads from its start.
  class << self
    alias __fx_sp_load sp_load

    def sp_load(yaml, resolver, aliases, filename, fallback, symbolize_names, freeze)
      src = sp_source(yaml)
      plain = __fx_yaml_plain__(src, resolver, symbolize_names, freeze)
      return plain[0] if plain
      __fx_sp_load(src, resolver, aliases, filename, fallback, symbolize_names, freeze)
    end
  end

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
        # a class with init_with reads the mapping itself, as in Psych
        if obj.respond_to?(:init_with)
          obj.init_with(FxCoder.new(tag, h))
        else
          h.each { |k, v| obj.instance_variable_set("@#{k}", v) }
        end
        return obj
      end
      __fx_tagged_mapping(tag, h)
    end
  end
end
