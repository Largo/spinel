# frozen_string_literal: true
require_relative 'private_sends'

class Vault
  def open_one = "open"

  private

  def secret = "secret"

  protected

  def guarded(n) = n * 2
end

vault = Vault.new
p PrivateSends.open_one(vault)
p PrivateSends.secret(vault)
p PrivateSends.guarded(vault, 21)
begin
  vault.secret
rescue NoMethodError => e
  p e.message.start_with?("private method 'secret' called")
end

class Opened < Vault
  public :secret
  def select = "select"
end
class Answering < Vault
  def method_missing(name, *) = "missing #{name}"
  def respond_to_missing?(name, all = false) = name == :zork
end
class Made
  class << self
    def build = new
    private def secret = "class secret"
  end

  private def puts(*) = "own puts"
end
def outside(...)
  PrivateSends.outside(...)
rescue NoMethodError => e
  [e.message, e.name]
end
5.times { |way| p outside(vault, :secret, way), outside(Opened.new, :open_one, way) }
p outside(Opened.new, :select, 0), outside(Answering.new, :zork, 0), outside(vault, :guarded, 0)
p outside(Object.new, :puts, 0), outside(5, :puts, 0), outside([3, nil], :compact, 0), outside(Made, :secret, 0)
p outside(Made.build, :puts, 0), outside(Made, :build, 0).class, outside(vault, :none, 0), outside(nil, :to_a, 0)
