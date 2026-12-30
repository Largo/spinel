# The text of a file goes into a short form when the file has run, and the pages of it go back to the system. What reads
# it again gets the bytes that the file had at its load (fx_text_need, src/text.c)
require "tmpdir"

def mark(e) = e.detailed_message(highlight: false).lines.drop(1).join

Dir.mktmpdir do |dir|
  # more text than stays in place, with a def in each file that runs at the end only
  n = 60
  n.times do |i|
    File.write("#{dir}/part#{i}.rb", <<~RUBY)
      # frozen_string_literal: #{i.even?}
      #{"# a comment that nobody reads again #{i}\n" * 100}
      module Part#{i}
        TABLE = { "key#{i}" => :"sym #{i}", list: %w[a#{i} b c], re: /p#{i}(\\d+)/ }
        BLOCK = ->(x) { "block#{i} \#{x} \#{TABLE.fetch(:list)}" }

        #{"# more of it\n  " * 100}
        def self.late(x)   # the comment on the line of the def
          # a comment in the def
          text = "late#{i} \#{x}"
          heredoc = <<~TEXT
            # not a comment
              #{"é ü " * (i % 5)}\#{text}
          TEXT
          [heredoc, "plain #{i}", :"a symbol #{i}", "plain".frozen?, __LINE__, x.to_s =~ /l#{i}(.)/ && $1]
        end

        def self.place = [__FILE__.delete_prefix(#{dir.inspect}), __LINE__, caller_locations(0, 1)[0].lineno]
      #{"  def self.pad%d = %d\n" * 40 % (1..40).flat_map { [_1, _1] }}
        #{"def self.long = #{"["}#{(1..i * 40).to_a.join(", ")}].sum + __LINE__"}
        def self.after_long = __LINE__
      end
      LAST#{i} = __LINE__
    RUBY
    require "#{dir}/part#{i}"
  end
  # the text is that of the load, also where the file has another one now
  File.write("#{dir}/part7.rb", "raise 'read again'\n")
  File.delete("#{dir}/part8.rb")
  sums = [0, 0]
  n.times do |i|
    m = Object.const_get("Part#{i}")
    r = m.late("l#{i}z")
    p r if i % 20 == 7 || i == 8
    sums[0] += r[4] + m.place[1] + m.place[2] + m.after_long + m.long + Object.const_get("LAST#{i}")
    sums[1] += m.const_source_location(:BLOCK)[1] + m::BLOCK.source_location[1] + m.method(:late).source_location[1]
    p m::BLOCK.call(i), m::TABLE.to_a if i % 25 == 8
  end
  p sums, Part9.place, Part33.place
  p Part2.late(1).then { |a| [a[0].frozen?, a[1].frozen?] }, Part3.late(1)[1].frozen?

  # the mark of an error in a def, in a block that a Proc keeps, and in a heredoc behind the block
  File.write("#{dir}/marks.rb", <<~'RUBY')
    module Marks
      NAMES = [1].freeze   # (this line runs once)
      def self.in_def(o)
        o.first.nosuch_call(1)   # the comment behind the call
      end
      LATER = proc { |o|
        # inside
        o.name = o.missing_too }
      TEXT = proc { [<<~A, 2] }
        #{no_such_name}
      A
    	TAB = lambda { |o| o.with_tab }
      def self.chain(o)
        o
          .itself
          # a comment in the chain
          .no_method_here
      end
    end
  RUBY
  require "#{dir}/marks"
  n.times { |i| Object.const_get("Part#{i}").pad3 }
  [-> { Marks.in_def([nil]) }, -> { Marks::LATER.call(nil) }, -> { Marks::TEXT.call }, -> { Marks::TAB.call(1) },
   -> { Marks.chain(4) }].each_with_index do |f, i|
    f.call
  rescue NameError => e
    puts e.class, e.backtrace_locations[0].lineno
    puts mark(e) unless i == 4   # (CRuby 3.3 marks no call on a line of its own)
  end

  # a file that is loaded keeps its tree, and one that raised is read again
  File.write("#{dir}/raises.rb", "def from_raises = 'one'\nraise 'stop' unless $go\ndef from_raises = 'two'\n")
  2.times do |i|
    require "#{dir}/raises"
    p from_raises
  rescue RuntimeError => e
    p e.message, e.backtrace_locations[0].lineno, from_raises
    $go = true
  end
  File.write("#{dir}/loaded.rb", "X1 ||= []\nX1 << [__LINE__, 'text']\ndef loaded(o) = o.not_there(1)\n")
  3.times { load "#{dir}/loaded.rb" }
  n.times { |i| Object.const_get("Part#{i}").pad4 }
  p X1
  begin
    loaded(3)
  rescue NoMethodError => e
    puts mark(e)
  end
end

# evals share their texts
200.times { |i| eval("def ev#{i}(a) = [a, 'text #{"x" * 500} #{i}'.size, :sym#{i}, __LINE__]", nil, "ev.rb", i) }
p ev0(1), ev199(2), (0...200).sum { send("ev#{_1}", 0)[3] }
big = eval("# #{"c" * 70_000}\n-> { [__LINE__, 'after a long comment'] }")
p big.call
begin
  eval("1 +\n)", nil, "bad.rb", 5)
rescue SyntaxError => e
  p e.message[/\Abad\.rb:\d+/]
end

# lines longer than a byte says
lines = [0, 1, 253, 254, 255, 256, 509, 510, 511, 5000]
src = +"["
lines.each { |k| src << "#{" " * k}\n__LINE__," }
200.times { src << "\n__LINE__," }
p eval(src << "]").then { |a| [a.first(12), a.last, a.sum] }
