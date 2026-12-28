module Store
  # (loaded on another engine alone: what is refused here is no part of the program)
  def self.patch(object)
    object.singleton_class.include?(Comparable)
  end
end
Store.patch(Object.new)
