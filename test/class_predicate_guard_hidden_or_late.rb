# a class method of a fixed answer, asked where it is hidden or not there yet
module Fast
  class << self
    def ask = hidden? ? "asked inside" : "no"
    def open? = RUBY_PLATFORM.length > 2
    private
    def hidden? = RUBY_ENGINE.length > 2
  end
end
begin
  if Fast.hidden? then puts "answered" else puts "no" end
rescue NoMethodError => e
  puts e.message
end
puts Fast.ask
puts "open" if Fast.open?
class Early
  def self.go
    if Later.ok? then "ok" else "nope" end
  rescue NameError => e
    e.class.name
  end
  def self.never
    if Later.no?
      "no"
    elsif Later.ok?
      "ok"
    else
      "nope"
    end
  rescue NameError => e
    e.class.name
  end
  def self.quiet
    r = ("said" if Later.no?)
    r.inspect
  rescue NameError => e
    e.class.name
  end
  def self.unless_ok
    unless Later.ok?
      "un"
    end.inspect
  rescue NameError => e
    e.class.name
  end
  def self.both = (Later.ok? && !Later.no? ? 1 : 2) + 1
end
puts Early.go, Early.never, Early.quiet, Early.unless_ok
module Later
  NAME = "later"
end
puts Early.go, Early.never, Early.quiet, Early.unless_ok
module Later
  def self.ok? = !no?
  def self.no? = RUBY_ENGINE == "none"
end
puts Early.go, Early.never, Early.quiet, Early.unless_ok, Early.both
