# A sign on the value of a call no method answers: the call's NoMethodError.
def minus(x) = -x.no_such
def plus(x) = +x.no_such
def frozen_path(a, b) = -File.join(a, b).untaint
def through(x) = -x.no_such.abs
def try
  p yield
rescue NoMethodError => e
  puts e.message
end
try { minus("a") }
try { plus("a") }
try { frozen_path("a", "b") }
try { through("a") }
try { 1 + -"a".no_such }
