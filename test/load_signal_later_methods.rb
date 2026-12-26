# A signal's handler calls a method made after it
trap("USR1") { $got = handled("usr1") }
def handled(s) = "handled #{s}"
Process.kill("USR1", Process.pid)
sleep 0.01 until $got
puts $got
