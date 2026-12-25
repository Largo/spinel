# io/console/size: the size of the terminal as [rows, columns], and the
# LINES and COLUMNS of the environment (25 and 80 without them) for a
# process that has none.
require "io/console"

def IO.default_console_size
  [ENV["LINES"].to_i.nonzero? || 25, ENV["COLUMNS"].to_i.nonzero? || 80]
end

def IO.console_size
  tty = console
  tty ? tty.winsize : default_console_size
end
