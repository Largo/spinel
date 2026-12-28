# A send of a run-time name that other classes answer, on an OpenStruct: its
# method_missing takes the name, beside classes with a hook of their own.
# spinel: gc-stress
require "ostruct"
class Own
  def red(a = 0) = [:own_red, a]
  def blue = :own_blue
  def method_missing(n, *a) = [:own_mm, n, a]
  def respond_to_missing?(n, p = false) = true
end
class Other
  def green(*a) = [:other_green, a]
  def blue = :other_blue
  def method_missing(n, *a) = n == :red ? [:other_mm, a] : super
  def respond_to_missing?(n, p = false) = n == :red
end
class Kept < OpenStruct
  def green = [:kept_green, red]
end
def none(o, n) = o.__send__(n)
def try
  yield
rescue NoMethodError => e
  [e.class, e.message, e.name, e.receiver.class]
rescue ArgumentError => e
  [e.class, e.message]
end
[Own.new, Other.new, OpenStruct.new(red: 1, green: 2), OpenStruct.new, Kept.new(red: 3, blue: 4), nil, "text"].each do |o|
  [:red, :green, :blue, :lost].each do |n|
    p [n, try { none(o, n) }]
  end
end
