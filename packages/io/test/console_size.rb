require "io/console/size"
ENV["LINES"] = "50"
ENV["COLUMNS"] = "132"
p IO.default_console_size
ENV.delete("LINES")
ENV["COLUMNS"] = "0"
p IO.default_console_size
size = IO.console_size
p size.size, size.all?(Integer)
