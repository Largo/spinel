require_relative "api_objects"
O = ApiObjects

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
class Thing
  TOP = 1
  attr_accessor :a, :b
  def initialize(a = 1, b = "two") = (@a = a; @b = b)
  def add(x, y = 1) = x
  def inspect = "#<Thing #{@a}>"
  private def hidden = "hidden"
end
class Under < Thing
  @@count = 1
  def take(x, k: 0) = [x, k]
end
class Taker
  def take(*args, **keys) = [args, keys]
  def each = (yield 1; yield 2; :done)
end
class Other; end
class Keyed
  attr_reader :all
  def initialize(a, b = nil, k: 0) = @all = [a, b, k]
end
class Yielder
  def each = (yield 1, 2; yield 3; yield; :end)
end
class Three
  def initialize = (@x = 1; @y = 2; @z = 3)
end
module Outer
  LIMIT = 5
  class Inner; end
end
class Symbolic
  def to_str = "from_to_str"
end

try("dup") { t = Thing.new; u = O.obj_dup(t); u.a = 9; [t.a, u.a, u.b.equal?(t.b), O.obj_dup("x".freeze).frozen?] }
try("clone") { t = Thing.new.freeze; [O.obj_clone(t).frozen?, O.obj_clone([1]), O.obj_clone(5)] }
try("ivars") { [O.obj_instance_variables(Thing.new), O.obj_instance_variables(Other.new)] }
try("inspect") { [O.inspect(Thing.new), O.inspect(nil), O.inspect("a\n"), O.inspect([1, :b])] }
try("hash") { [O.hash(5) == 5.hash, O.hash("a") == "a".hash, O.hash([1]) == [1].hash] }
try("object_id") { [O.obj_id(5), O.obj_id(nil), O.obj_id(Thing.new)] }
try("any_to_s") { O.any_to_s(Thing.new)[/\A#<Thing:0x\h+>\z/] ? true : O.any_to_s(Thing.new) }
try("superclass") { [O.class_superclass(Under), O.class_superclass(Thing), O.class_superclass(Object), O.class_superclass(BasicObject), O.class_superclass(Integer)] }
try("names") { [O.class_path(Outer::Inner), O.class_name(Thing), O.mod_name(Outer), O.class_path(String)] }
try("ancestors") { [O.mod_ancestors(Under).first(2), O.mod_ancestors(Outer), O.mod_ancestors(Integer).include?(Comparable)] }
try("path_to_class") { [O.path_to_class("Outer::Inner"), O.path_to_class("Thing"), O.path_to_class("Outer")] }
try("path_to_class none") { O.path_to_class("Nowhere") }
try("path_to_class inner none") { O.path_to_class("Outer::Nowhere") }
try("instance_of") { [O.obj_is_instance_of(Under.new, Under), O.obj_is_instance_of(Under.new, Thing), O.obj_is_instance_of(5, Integer)] }
try("instance_of type") { O.obj_is_instance_of(5, 6) }
try("init_copy") { a = Thing.new; b = Thing.new(5); [O.obj_init_copy(a, b).equal?(a), O.obj_init_copy(a, a).equal?(a)] }
try("init_copy class") { O.obj_init_copy(Thing.new, Other.new) }
try("init_copy frozen") { O.obj_init_copy(Thing.new.freeze, Thing.new) }
try("check_frozen") { [O.check_frozen(+"a"), O.check_frozen([1])] }
try("check_frozen string") { O.check_frozen("a".freeze) }
try("check_frozen object") { O.check_frozen(Thing.new.freeze) }
try("check_frozen symbol") { O.check_frozen(:a) }
try("frozen_object") { O.error_frozen_object([1, 2]) }
try("frozen") { O.error_frozen }
try("arity ok") { [O.check_arity(1, 1, 1), O.check_arity(5, 1, -1), O.check_arity(1, 0, 2)] }
[[0, 1, 1], [3, 1, 2], [0, 1, -1], [2, 0, 0], [1, 2, 3]].each { |n, min, max| try("arity #{n} #{min} #{max}") { O.check_arity(n, min, max) } }

try("to_symbol") { [O.to_symbol(:a), O.to_symbol("b"), O.to_symbol(Symbolic.new), O.to_id("c"), O.to_id(:d)] }
try("to_symbol type") { O.to_symbol(5) }
try("to_id type") { O.to_id(nil) }
try("symbols") { [O.id2str(:ab), O.sym2str(:cd), O.intern_str("ef"), O.check_id("ef"), O.check_id(:ef), O.check_symbol_cstr("ef")] }
try("sym2str type") { O.check_id(5) }

try("check_funcall") { [O.check_funcall([1, 2], :include?, 2), O.check_funcall(5, :no_such, 1), O.check_funcall(nil, :foo, 1)] }
try("check_funcall raise") { O.check_funcall([1], :first, "x") }
try("private") { O.funcallv_private(Thing.new) }
try("public none") { O.funcallv_public(Other.new) }
try("with_block") { [O.funcall_with_block([1, 2], proc { |x| x * 2 }), O.funcall_with_block([1, 2], ->(x) { -x })] }
try("passing_block") { O.funcall_passing_block([1, 2, 3]) { |x| x > 1 } }
try("kw") { [O.funcallv_kw(Taker.new, 1, {k: 2}, true), O.funcallv_kw(Taker.new, 1, {k: 2}, false), O.funcallv_kw(Under.new, 1, {k: 2}, true)] }
try("kw none") { O.funcallv_kw(Under.new, 1, {k: 2}, false) }
try("boundp") { [O.method_boundp(Thing, :add), O.method_boundp(Thing, :hidden), O.method_boundp(Thing, :none), O.method_boundp(Under, :add), O.method_boundp(Array, :map)] }
try("arities") { [O.arity(Thing.new, :add), O.arity(Under.new, :take), O.arity(Taker.new, :take), O.arity([], :push), O.arity(5, :+)] }
try("method") { m = O.obj_method([3, 1], :sort); [m.call, m.name, m.arity] }
try("method none") { O.obj_method(5, :none) }
class Blocky
  attr_reader :got
  def initialize(*args, &block) = @got = [args, block&.call]
end
try("call_init") { [O.call_init(Thing, [7]), O.call_init(Thing, []).a, O.call_init(Blocky, [1, 2]).got, O.call_init(Blocky, []) { :block }.got] }
try("call_init arity") { O.call_init(Thing, [1, 2, 3]) }
try("call_init_kw") { [O.call_init_kw(Keyed, [5, {k: 7}], true).all, O.call_init_kw(Keyed, [5, {k: 7}], false).all, O.call_init_kw(Keyed, [5, {}], true).all, O.call_init_kw(Keyed, [5], false).all] }
try("call_init_kw unknown") { O.call_init_kw(Keyed, [5, {z: 7}], true) }
try("yield_splat") { O.yield_splat([1, 2]) { |a, b| [a, b] } }
try("yield_block") { out = []; r = O.yield_block([1, 2], :each, []) { |x| out << x }; [out, r] }
try("yield_block map") { O.yield_block([1, 2], :map, []) { |x| x * 3 } }
try("yield_block values") { out = []; r = O.yield_block(Yielder.new, :each, []) { |*x| out << x }; [out, r] }
try("yield_block two") { out = []; O.yield_block(Yielder.new, :each, []) { |x, y| out << [x, y] }; out }
try("yield_block slices") { out = []; O.yield_block([1, 2, 3], :each_slice, [2]) { |x, y| out << [y, x] }; out }
try("yield_block pairs") { O.yield_block({a: 1}, :map, []) { |k, v| [v, k] } }
try("need_block") { O.need_block { |x| x * 2 } }
begin
  O.need_block
rescue LocalJumpError => e
  puts "need_block none: #{e.message}"
end

try("is_proc") { [O.obj_is_proc(proc { 1 }), O.obj_is_proc(-> { 1 }), O.obj_is_proc(5), O.obj_is_proc(5.method(:+))] }
try("proc_call") { [O.proc_call(proc { |a, b| [b, a] }, [1, 2]), O.proc_call(-> { :none }, []), O.proc_call(proc { |a, *r| [a, r] }, [1, 2, 3])] }
try("proc_call arity") { O.proc_call(->(a) { a }, [1, 2]) }
try("proc_call_kw") { O.proc_call_kw(proc { |a, k: 0| [a, k] }, [1, {k: 5}]) }
try("proc_call block") { O.proc_call_with_block(proc { |x, &b| b ? b.call(x) : x }, 3, proc { |y| y * 5 }) }
try("proc_call no block") { O.proc_call_with_block(proc { |x, &b| b ? b.call(x) : x }, 3, nil) }
try("proc_new") { pr = O.proc_new("data"); [pr.call(5), pr.call(5, 6), pr.call, pr.lambda?, pr.class, [1, 2].map(&pr)] }

try("kwargs") { [O.get_kwargs({a: 1, b: 2}, false), O.get_kwargs({a: 1, b: 2, d: 4}, false), O.get_kwargs({d: 1, c: nil, b: 2, a: 0}, false)] }
try("kwargs rest") { [O.get_kwargs({a: 1, b: 2, z: 3}, true), O.get_kwargs({a: 1, b: 2, "s" => 3}, true)] }
try("kwargs missing") { O.get_kwargs({a: 1}, false) }
try("kwargs missing both") { O.get_kwargs({z: 1}, false) }
try("kwargs nil") { O.get_kwargs(nil, false) }
try("kwargs unknown") { O.get_kwargs({a: 1, b: 2, z: 3}, false) }
try("kwargs unknown two") { O.get_kwargs({a: 1, b: 2, z: 3, "y" => 4}, false) }
try("scan_kwargs") { h = {x: 1, y: 2}; [O.scan_kwargs(0, h), O.scan_kwargs(0, h), h, O.scan_kwargs(0, {y: 5}.freeze), O.scan_kwargs(0, **h)] }
try("scan_kwargs unknown") { O.scan_kwargs(0, {z: 1}) }
try("extract") { [O.extract_keywords({a: 1, "b" => 2}), O.extract_keywords({a: 1}), O.extract_keywords({1 => 2}), O.extract_keywords({})] }

try("const_defined") { [O.const_defined(Thing, :TOP), O.const_defined(Under, :TOP), O.const_defined(Under, :NONE), O.const_defined(Outer, :Inner), O.const_defined(Object, :String), O.const_defined(Outer, :String), O.const_defined(Thing, :String)] }
try("ivar_foreach") { [O.ivar_foreach(Three.new), O.ivar_foreach(Thing.new), O.ivar_foreach(Other.new)] }

try("data") { c = O::Counter.new(5); [c.next, c.next, c.class] }
try("data zeroed") { O::Zeroed.new.next }
try("data allocate") { O::Counter.allocate }
try("kinds") { [O.kinds(O::Typed.new), O.kinds(O::Counter.new(1)), O.kinds(5), O.kinds("x"), O.kinds(nil)] }
try("other type") { O.get_other(O::Typed.new) }
try("other type of data") { O.get_other(O::Counter.new(1)) }
try("other type of a String") { O.get_other("x") }
try("other type of nil") { O.get_other(nil) }
