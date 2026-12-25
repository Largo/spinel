# The Ruby selector of nio4r empties its wakeup pipe with
# `@wakeup.read(@wakeup.stat.size)`. The size of a pipe is 0 on Linux, so
# nothing is read, the pipe stays readable, and the loop of the reactor of
# Puma never waits again after the first wakeup. The pipe of a selector
# gets a `read` that takes all the bytes that are there.
module NIO
  class Selector
    module DrainWakeup
      def initialize(*args)
        super
        wakeup = @wakeup
        def wakeup.read(*)
          loop do
            chunk = read_nonblock(4096, exception: false)
            break if chunk.nil? || chunk == :wait_readable || chunk.bytesize < 4096
          end
          ""
        end
      end
    end
    prepend DrainWakeup
  end
end
