# `X.class_eval do unless defined?(self.m); def m ... end; end end` in a
# method: self is the class, so the guard asks for a class method, and the
# defs are there once the method ran.
class Foo
end
require "ostruct"
def layer
  Foo.class_eval do
    unless defined?(self.as_doc)
      def as_doc(*) = {"foo" => 1}
    end
    def self.from_doc(h) = [new.class, h["n"]]
  end
  Range.class_eval do
    unless defined?(self.as_doc)
      def as_doc(*) = {"r" => [first, last]}
    end
  end
  if Object.const_defined?("OpenStruct")
    OpenStruct.class_eval do
      unless defined?((self.as_doc))
        def as_doc(*) = {"t" => table}
        def doc_size = as_doc.size
      end
      def self.from_doc(h) = new(h["t"])
    end
  end
  Time.class_eval do
    unless defined?(self.as_doc)
      def as_doc(*) = {"s" => tv_sec}
    end
    def self.from_doc(h) = at(h["s"]).utc
    def self.year_doc(y) = utc(y)
  end
end
def try
  p yield
rescue NoMethodError => e
  puts e.message
end
def every
  try { Foo.new.as_doc }
  try { Foo.from_doc({"n" => 3}) }
  try { (1..2).as_doc }
  try { OpenStruct.new(a: 1).as_doc }
  try { OpenStruct.new(a: 1).doc_size }
  try { OpenStruct.from_doc({"t" => {b: 2}}).b }
  try { Time.at(5).as_doc }
  try { Time.from_doc({"s" => 7}).to_i }
  try { Time.year_doc(2001).year }
end
every
layer
every
