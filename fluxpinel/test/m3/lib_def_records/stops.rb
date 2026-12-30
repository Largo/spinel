class Stops
  def before(a, b = 2)
    [a, b]
  end
  raise "the file stops"
  def after(a) a end
end
