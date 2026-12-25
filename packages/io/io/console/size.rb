# io/console/size.rb -- IO.console_size and IO.default_console_size: the size
# of the terminal as [rows, columns], from LINES and COLUMNS (25 by 80 without
# them) where the process has no terminal.

require "io/console"

class IO
  def self.default_console_size
    [ENV["LINES"].to_i.nonzero? || 25, ENV["COLUMNS"].to_i.nonzero? || 80]
  end

  def self.console_size
    terminal = IO.console
    terminal ? terminal.winsize : default_console_size
  end
end
