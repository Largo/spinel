require 'json'
require_relative 'late_beside_library'

# The extension's module function has the name of the library's function it replaces.
def attempt(label)
  puts "#{label}: #{yield.inspect}"
rescue StandardError => e
  puts "#{label}: #{e.class}"
end

def all
  attempt('generate') { JSON.generate([1, {"a" => nil}]) }
  attempt('parse') { JSON.parse('{"a": [1, null]}') }
  attempt('parse error') { JSON.parse('[1,') }
  attempt('pretty_generate') { JSON.pretty_generate([1]) }
  attempt('to_json') { [1, "x"].to_json }
end

all
p LateBesideLibrary.generate
all
