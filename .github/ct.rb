# runs test/cext/compiler-test.rb without stopping at the first oracle that fails; ONLY="a b" runs those alone
file = File.expand_path(ARGV.shift || 'test/cext/compiler-test.rb')
text = File.read(file)
only = ENV['ONLY']&.split
at = text.index(/^cruby_oracle\(/)
head = text[0...at]
wrap = <<~'R'
  $fails = []
  alias raw_oracle cruby_oracle
  def cruby_oracle(name, **k, &b)
    return if $only && !$only.include?(name)
    t = Process.clock_gettime(Process::CLOCK_MONOTONIC)
    raw_oracle(name, **k, &b)
    puts "ok #{name} #{k} #{(Process.clock_gettime(Process::CLOCK_MONOTONIC) - t).round(1)}s"
  rescue Exception => e
    raise if e.is_a?(Interrupt)
    $fails << name
    dir = File.join(ENV.fetch('CT_FAIL'), "#{name}#{k[:program]}")
    File.binwrite(dir, e.message)
    if (m = e.message.b.match(/expected:\n(.*)\nactual:\n(.*)\z/m))
      File.binwrite(dir + '.want', m[1] + "\n"); File.binwrite(dir + '.got', m[2] + "\n")
      puts "FAIL #{name} #{k}", `diff #{dir}.want #{dir}.got | cut -c1-250 | head -40`
    else
      puts "FAIL #{name} #{k}", e.message.b.lines.last(6).map { |l| l[0, 300] }
    end
  ensure
    $stdout.flush
  end
R
$only = only
if only
  # the definitions alone
  head = head[/\A.*?(?=^Dir\.mktmpdir)/m] + head[/^# An extension and its program.*\z/m].to_s
end
eval(head + wrap + text[at..], binding, file)
puts "failed: #{$fails.inspect}"
