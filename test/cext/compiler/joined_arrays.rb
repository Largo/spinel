require_relative "joined_arrays"

module JoinedArrays
  class Base
    class << self
      def concatenate(arrays, axis: 0)
        nd = 2
        new_shape = nil
        sum_size = 0
        arrays.each do |a|
          a_shape = a.shape
          if nd != a_shape.size
            a_shape = [1] * (nd - a_shape.size) + a_shape
          end
          sum_size += a_shape.delete_at(axis)
          if new_shape
            raise "shapes differ" if new_shape != a_shape
          else
            new_shape = a_shape
          end
        end
        new_shape.insert(axis, sum_size)
      end

      def vstack(arrays)
        arys = arrays.map { |a| at_least_2d(cast(a)) }
        concatenate(arys, axis: 0)
      end

      def at_least_2d(a) = a
    end

    def below(y = nil) = y ? Base.vstack([self, y]) : nil
  end
end

r = JoinedArrays::Record.cast([3])
p r.below, JoinedArrays.call(r, "other", [1])
