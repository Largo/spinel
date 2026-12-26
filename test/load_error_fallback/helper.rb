module Library
  module Helper
    def self.answer(text) = "#{text}: #{ObjectSpace.each_object(Class).first}"
  end
end
