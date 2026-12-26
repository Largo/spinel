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

p LateDefinitions.early
labels
p LateDefinitions.layer
labels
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
