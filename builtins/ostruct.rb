# What a program's own subclass of OpenStruct inherits: the parser splices
# the file when the program subclasses it, and the compiler puts
# Spinel__OpenStruct between that class and its builtin (lr_super_at), as it
# does for Queue (builtins/queue.rb). An instance is an object of the
# program's with its members in a Hash; #superclass and #ancestors show the
# builtin. A program that reopens OpenStruct has this class under that name
# instead of the builtin (desugar_reopened_ostruct).
#
# CRuby gives each member a singleton method, which stands over a method of
# OpenStruct or Object with the name (`x.method` for a member :method). Here
# such a name would answer the method, so it is refused.
class Spinel__OpenStruct
  def initialize(hash = nil)
    @table = {}
    hash.each_pair { |k, v| __sp_member_set(k, v) } if hash
  end

  def initialize_copy(orig)
    super
    @table = @table.dup
  end

  def __sp_member_set(name, value)
    name = name.to_sym
    unless @table.key?(name)
      case name
      when :__id__, :__send__, :class, :clone, :define_singleton_method, :delete_field, :dig, :display, :dup, :each_pair,
           :enum_for, :extend, :freeze, :hash, :inspect, :instance_eval, :instance_exec, :instance_variable_get,
           :instance_variable_set, :instance_variables, :itself, :method, :methods, :object_id, :private_methods,
           :protected_methods, :public_method, :public_methods, :public_send, :remove_instance_variable, :send,
           :singleton_class, :singleton_method, :singleton_methods, :table, :tap, :then, :to_enum, :to_h, :to_s, :yield_self
        raise NotImplementedError, "a member named #{name} in a subclass of OpenStruct"
      end
    end
    @table[name] = value
  end

  def [](name) = @table[name.to_sym]

  def []=(name, value)
    __sp_member_set(name, value)
  end

  def to_h(&block) = block ? @table.to_h(&block) : @table.dup

  def each_pair
    return to_enum(:each_pair) unless block_given?
    @table.each_pair { |pair| yield pair }
    self
  end

  def dig(name, *names)
    raise TypeError, "#{name} is not a symbol nor a string" unless name.respond_to?(:to_sym)
    @table.dig(name.to_sym, *names)
  end

  def delete_field(name)
    sym = name.to_sym
    return @table.delete(sym) if @table.key?(sym)
    return yield if block_given?
    raise NameError.new("no field '#{sym}' in #{self}", sym)
  end

  def respond_to_missing?(name, include_private = false)
    @table.key?(name.to_s.delete_suffix("=").to_sym) || super
  end

  def method_missing(name, *args)
    text = name.to_s
    if text.end_with?("=")
      raise ArgumentError, "wrong number of arguments (given #{args.size}, expected 1)" if args.size != 1
      __sp_member_set(text.delete_suffix("="), args[0])
    elsif args.empty?
      @table[name]
    else
      super
    end
  end

  def freeze
    @table.freeze
    super
  end

  def inspect
    ids = (Thread.current[:__inspect_key__] ||= [])
    return "#<#{self.class} ...>" if ids.include?(object_id)
    ids << object_id
    begin
      "#<#{self.class}#{@table.map { |key, value| " #{key}=#{value.inspect}" }.join(",")}>"
    ensure
      ids.pop
    end
  end
  alias to_s inspect

  attr_reader :table

  # (an OpenStruct of no subclass is the runtime's own, unless the class has its name)
  def ==(other)
    return ::OpenStruct.new(@table) == other if defined?(::Spinel__OpenStruct) && other.instance_of?(::OpenStruct)
    other.is_a?(::OpenStruct) && @table == other.table
  end

  def eql?(other)
    return ::OpenStruct.new(@table).eql?(other) if defined?(::Spinel__OpenStruct) && other.instance_of?(::OpenStruct)
    other.is_a?(::OpenStruct) && @table.eql?(other.table)
  end

  def hash = @table.hash
end
