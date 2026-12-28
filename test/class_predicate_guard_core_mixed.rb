# A module mixed into String stands behind String's own methods, so a guard
# that asks those alone is still fixed (class_predicate_guard.rb).
module Loud
  def loud = upcase + "!"
  def empty? = true
end
class String
  include Loud
end

module Fast
  def self.supported?
    if RUBY_PLATFORM.match?(/linux|darwin|bsd/)
      case RUBY_ENGINE
      when "jruby" then true
      else false
      end
    end
  end

  def self.old? = %w[jruby rubinius].include?(RUBY_ENGINE) || RUBY_ENGINE.start_with?("jr")

  def self.answer(object)
    if supported?
      object.singleton_class.include?(Comparable)
    elsif old?
      object.singleton_class.include?(Kernel)
    else
      "plain"
    end
  end
end

p Fast.answer(1).loud, Fast.supported?, Fast.old?
puts "empty" if "".empty?
puts "not empty" unless "a".empty?
