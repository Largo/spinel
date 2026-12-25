# A block that deletes entries of the Hash it walks, or adds one
h={}; %w[a b c d e f].each_with_index{|k,i| h[k]={"i"=>i}}
seen=[]
h.each{|k,v| seen<<k; if %w[a b d].include?(k) then h.delete(k) else h[k]["x"]=1 end}
p seen, h
h={1=>1,2=>2,3=>3,4=>4}; s=[]; h.each_pair{|k,v| s<<k; h.delete(k)}; p s,h
h={1=>1,2=>2,3=>3,4=>4}; s=[]; h.each_key{|k| s<<k; h.delete(k)}; p s,h
h={1=>1,2=>2,3=>3,4=>4}; s=[]; h.each_value{|k| s<<k; h.delete(k)}; p s,h
h={a: 1,b: 2,c: 3}; s=[]; h.each{|k,v| s<<k; h.delete(k)}; p s,h
h={"a"=> 1,"b"=> 2,"c"=> 3}; s=[]; h.each{|k,v| s<<k; h.delete(:zz); h.delete("a");h.delete("b")}; p s,h
h={"a"=> 1,"b"=> 2,"c"=> 3}; s=[]; h.each_with_index{|(k,v),i| s<<k; h.delete(k)}; p s,h
h={"a"=> 1,"b"=> 2,"c"=> 3}; s=[]; r=h.map{|k,v| s<<k; h.delete(k); k}; p s,r,h
h={1=>1,2=>2,3=>3}
begin; h.each{|k,v| h[k+10]=1}; rescue => e; p e.class, e.message; end
begin; h.each_key{|k| h[k+100]=1}; rescue => e; p e.class; end
h={1=>1,2=>2,3=>3,4=>4}
p h.each{|k,v| break k if k==2}; h[9]=9
begin; h.each{|k,v| raise "x"}; rescue; end; h[10]=1; p h
h.each{|k,v| h.each{|a,b| h.delete(a) if a==k && k.even?}; p k }
p h, h.find{|k,v| h.delete(k); k==3}, h
h={1=>1,2=>2,3=>3,4=>4}; p h.select{|k,v| h.delete(k); true}, h
h={1=>1,2=>2,3=>3,4=>4}; p h.each_with_object([]){|(k,v),m| h.delete(k); m<<k}
h={1=>1,2=>2,3=>3,4=>4}; h.each{|k,v| h.delete(k+1)}; p h
e={a: 1,b: 2}.each; p e.next, e.next
f=Fiber.new{ q={1=>1,2=>2,3=>3}; q.each{|k,v| Fiber.yield k; q.delete(k)}; q }; p f.resume,f.resume,f.resume,f.resume
h={1=>1}; h.each{|k,v| h.clear}; p h
# what runs after the walk, or on a copy of the entries, can add a key
h = { a: 1 }
p h.find(-> { h[:b] = 2 }) { false }, h
p h.transform_values { |v| h[:tmp] = 2; h.delete(:tmp); v * 10 }, h
p h.select { |k, v| h[:s] = 0; true }, h.reject { |k, v| h[:r] = 0; false }, h
h = { a: 1, b: 2 }
h.reverse_each { |k, v| h[:"r#{k}"] = v }
p h, h.sort { |x, y| h[:srt] = 0; x <=> y }, h.size
h = { a: 1, b: 2, c: 3 }
h.each_slice(2) { |s| h[:late] = 1 if s.size == 1 }
p h, h.sum { |k, v| v }
begin; h.transform_keys { |k| h[:z] = 1; k }; rescue => e; p e.class; end
begin; h.each_slice(2) { |s| h[:early] = 1 }; rescue => e; p e.class; end
begin; h.map { |k, v| h[:m] = 1 }; rescue => e; p e.class; end
p h
