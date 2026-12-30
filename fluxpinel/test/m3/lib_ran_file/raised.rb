# (a required file whose exceptions outlive its code)
module RanRaised
  LIST = []
  def self.made(i)
    raise ArgumentError, "made #{i}"
  end
  [1, 2].each do |i|
    [i].each { |q|
      begin
        made(q)
      rescue => e
        LIST << e
      end
    }
  end
  class In
    begin
      [3, 4]
        .first(1)
        .fetch(9)
    rescue IndexError => e
      LIST << e
    end
  end
  begin
    eval("def self.of_eval = 1\n\nraise 'in the eval'", binding, "ran_eval.rb", 20)
  rescue => e
    LIST << e
  end
end
