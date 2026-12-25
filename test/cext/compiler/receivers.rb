require_relative 'receivers'

class ReceiverConnection
  attr_reader :seen

  def initialize(text)
    @parser = ReceiverParser.new(text)
    @seen = []
  end

  def run
    @parser.each_line { |line| on_line(line) }
  end

  def run_by_name
    @parser.send(:each_line) { |line| on_line(line) }
  end

  def on_line(line)
    @seen << line
    @parser = nil if line.start_with?("quit")
    GC.start if line.start_with?("after")
  end
end

lines = 0
20.times do |i|
  text = "hello #{i}\nquit #{i}\nafter #{i}\nlast #{i}\n"
  direct = ReceiverConnection.new(text)
  lines += direct.run
  by_name = ReceiverConnection.new(text)
  lines += by_name.run_by_name
  raise "#{direct.seen} #{by_name.seen}" unless direct.seen.join("\n") + "\n" == text && by_name.seen == direct.seen
end
p lines

class ReceiverSpan
  def initialize(from)
    @span = (from..from + 3)
  end

  def text
    @span.text_after { @span = nil; GC.start; @kept = (7000..9000) }
  end

  def fresh(from)
    (from..from + 1).text_after { GC.start; @kept = (7000..9000) }
  end
end
p ReceiverSpan.new(5).text
p ReceiverSpan.new(5).fresh(8)
