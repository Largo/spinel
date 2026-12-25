# ractor.rb -- Ractor for a program with one Ractor, the main one, which is
# what a library asks about (Ractor.current == Ractor.main, make_shareable).
# Ractor.new raises NotImplementedError: Fluxpinel starts no second one.

class Ractor
  class Error < StandardError; end
  class IsolationError < Error; end
  class UnsafeError < Error; end

  def self.new(*, **)
    raise NotImplementedError, "Ractor.new: Fluxpinel has the main Ractor only"
  end

  def self.__main
    @main ||= allocate.tap { |ractor| ractor.instance_variable_set(:@locals, {}) }
  end
  private_class_method :__main

  def self.current = __main
  def self.main = __main
  def self.main? = true
  def self.count = 1
  def self.[](key) = __main[key]

  def self.[]=(key, value)
    __main[key] = value
  end

  def self.store_if_absent(key) = __main.instance_variable_get(:@locals).fetch(key.to_sym) { |k| __main[k] = yield(nil) }

  # Freezes the object and what it holds, as the make_shareable of CRuby does
  def self.make_shareable(object, copy: false)
    object = Marshal.load(Marshal.dump(object)) if copy && !shareable?(object)
    __freeze(object, {}.compare_by_identity)
    object
  end

  def self.__freeze(object, seen)
    return if seen[object] || object.is_a?(Module) || object.is_a?(Proc)
    seen[object] = true
    case object
    when Array then object.each { |item| __freeze(item, seen) }
    when Hash then object.each { |key, value| __freeze(key, seen) || __freeze(value, seen) }
    when Struct then object.each { |item| __freeze(item, seen) }
    end
    object.instance_variables.each { |name| __freeze(object.instance_variable_get(name), seen) }
    object.freeze
    nil
  end
  private_class_method :__freeze

  def self.shareable?(object)
    return true if object.is_a?(Module)
    return false unless object.frozen?
    case object
    when Array then object.all? { |item| shareable?(item) }
    when Hash then object.all? { |key, value| shareable?(key) && shareable?(value) }
    else object.instance_variables.all? { |name| shareable?(object.instance_variable_get(name)) }
    end
  end

  def [](key) = @locals[key.to_sym]

  def []=(key, value)
    @locals[key.to_sym] = value
  end

  def name = nil
  def inspect = "#<Ractor:#1 running>"
  alias to_s inspect
end
