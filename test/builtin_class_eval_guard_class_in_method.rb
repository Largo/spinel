# `Rational.class_eval do def m ... end` in a method, and on Regexp, Proc,
# Complex and an exception class: the methods are there once it ran.
def add_docs
  Rational.class_eval do
    def as_doc(*) = {"n" => numerator, "d" => denominator}
    def self.from_doc(h) = Rational(h["n"], h["d"])
  end
  Complex.class_eval do
    def as_doc(*) = {"r" => real, "i" => imaginary}
    def self.from_doc(h) = Complex(h["r"], h["i"])
  end
  Regexp.class_eval do
    unless defined?(self.as_doc)
      def as_doc(*) = {"s" => source}
    end
    def self.from_doc(h) = new(h["s"])
  end
  Exception.class_eval do
    def exc_doc(*) = {"c" => self.class.name, "m" => message}
    def self.from_doc(h) = new(h["m"])
  end
end

def add_more
  r = Proc.class_eval do
    def twice = [call, call]
    def as_doc(*) = :proc
  end
  p r
  Regexp.class_eval { def self.any = /./ }
end

def add_word
  Object.module_eval do
    private def doc(*a) = [self.class, a]
  end
end

def try
  p yield
rescue NoMethodError => e
  puts e.message[/(undefined|private) method '\w+'/]
end

def all
  try { 3r.as_doc }
  try { Rational.from_doc({"n" => 1, "d" => 2}) }
  try { 2i.as_doc }
  try { Complex.from_doc({"r" => 1, "i" => 2}) }
  try { /ab/.as_doc }
  try { Regexp.from_doc({"s" => "x+"}) }
  try { RuntimeError.new("no").exc_doc }
  try { Exception.from_doc({"m" => "bad"}) }
  try { proc { 1 }.twice }
  try { doc(1) }
  try { [3r, 2i, /c/].map { |v| v.as_doc } }
  p [3r.respond_to?(:as_doc), /c/.respond_to?(:as_doc), 1.respond_to?(:as_doc), Rational.respond_to?(:from_doc)]
end

all
add_docs
all
add_more
add_word
all
try { 5.doc(1) }
