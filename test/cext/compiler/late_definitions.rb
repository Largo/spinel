require_relative 'late_definitions'

def attempt(label)
  puts "#{label}: #{yield.inspect}"
rescue NameError => e
  puts "#{label}: #{e.class} #{e.message.lines.first.chomp}"
rescue StandardError => e
  puts "#{label}: #{e.class} #{e.message}"
end

def labels
  attempt('Integer') { 5.late_label }
  attempt('String') { "a".late_label(1, :b) }
  attempt('nil') { nil.late_label("x") }
  attempt('Symbol') { :s.late_block { |s| [s] } }
end

module Asks
  def self.none = LateDefinitions.none
  def self.pair(a, b) = LateDefinitions.pair(a, b)
  def self.any(*args) = LateDefinitions.any(*args)
end

def asks
  attempt('none') { [Asks.none, LateDefinitions.none] }
  attempt('pair') { [Asks.pair(1, 'x'), LateDefinitions.pair(:a, nil)] }
  attempt('any') { [Asks.any, LateDefinitions.any(1, 2)] }
  attempt('name of the error') { Asks.pair(1, 2) rescue [$!.name, $!.args] }
end

p LateDefinitions.early
labels
asks
p LateDefinitions.layer
labels
asks
attempt('twice') { [LateLayer.twice(4), LateLayer.twice("ab")] }
attempt('fail') { LateLayer.fail }
begin
  LateLayer.fail
rescue LateLayer::LayerError => e
  p e.class.ancestors.include?(StandardError), e.message
end
attempt('arguments') { LateLayer.twice }
p LateDefinitions.layer.equal?(LateLayer)
labels
