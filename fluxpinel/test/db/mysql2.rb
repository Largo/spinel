# mysql2.rb -- the mysql2 gem on a real server: queries and their casts,
# prepared statements, streaming, more than one result, threads, timeouts
# and errors.
require_relative "support"

begin
  require "mysql2"
rescue LoadError => e
  DBTest.skip(e.message)
end

OPTIONS = { host: DBTest::HOST, port: DBTest::MYSQL_PORT, username: DBTest::USER, password: DBTest::PASSWORD,
            database: DBTest::NAME }.freeze
begin
  client = Mysql2::Client.new(OPTIONS)
rescue Mysql2::Error => e
  DBTest.skip(e.message)
end

show client.server_info[:version].class, Mysql2::Client.info[:id].class
show client.query("select 1 as a, 'x' as b, 1.5 as c, cast(2.5 as double) d, null e").to_a
show client.escape("a'b\"c\\"), Mysql2::Client.escape("a'b")
error { client.query("select * from nope") }
error { client.query(nil) }

# each type of column, as a query and as a statement read it
client.query("drop table if exists ty")
client.query(<<~SQL)
  create table ty(id bigint unsigned primary key auto_increment, a tinyint unsigned, b smallint, c mediumint,
    d int unsigned, e bigint unsigned, f double, fl float, g char(3), h varbinary(5), i text, j enum('x','y'),
    k set('p','q'), l year, m bit(1), n bit(9), q timestamp(3) null, r time(3), s decimal(30,10),
    s0 decimal(10,0), t longblob, u mediumtext, dt date, dm datetime(6), bo tinyint(1))
SQL
client.query(<<~SQL)
  insert into ty(a, b, c, d, e, f, fl, g, h, i, j, k, l, m, n, q, r, s, s0, t, u, dt, dm, bo) values
    (255, -32768, 8388607, 4294967295, 18446744073709551615, 1e100, 1.1, 'abc', x'0001020304', 'tx', 'y', 'p,q',
     2026, 1, 257, '2026-06-07 08:09:10.123', '01:02:03.5', 12345678901234567890.0123456789, 7,
     repeat('z', 70000), repeat('ö', 5), '2026-12-24', '2026-12-24 10:11:12.123456', 1)
SQL
show client.last_id, client.affected_rows
result = client.query("select * from ty")
show result.fields, result.field_types, result.count
show result.first
show client.query("select * from ty", as: :array, symbolize_keys: true, cast_booleans: true,
                                      database_timezone: :utc).first
show client.query("select a, f, s, dm, bo from ty", cast: false).first
show client.query("select a, m, n, bo from ty", cast_booleans: true, symbolize_keys: true).first
show client.query("select 1 a").each(as: :array, symbolize_keys: true)
show client.query("select cast('0000-00-00' as date) e, cast(null as datetime) f").first

statement = client.prepare("select * from ty where a = ?")
show statement.param_count, statement.field_count, statement.fields.size
show statement.execute(255).first
show statement.execute(255, as: :array, cast_booleans: true).first.last
error { statement.execute }
error { client.prepare("select * from nix") }
statement.close
error { statement.execute(1) }
values = client.prepare("select ? a, ? b, ? c, ? d, ? e, ? f, ? g, ? h, ? i")
show values.execute(2**70, -5, Date.new(2026, 1, 2), nil, true, "bin\x00\xff".b, BigDecimal("1.25"), 2.5,
                    Time.utc(2026, 1, 2, 3, 4, 5)).first
insert = client.prepare("insert into ty(a, s) values (?, ?)")
show insert.execute(1, BigDecimal("3.5")), insert.last_id, insert.affected_rows
insert.close

# rows as the server sends them
rows = []
client.query("select a from ty order by id", stream: true, cache_rows: false, as: :array).each { |row| rows << row }
show rows
show client.query("update ty set b = 1 where a < 3"), client.affected_rows, client.query_info, client.warning_count
show client.database == DBTest::NAME, client.encoding, client.thread_id.class

# a query that waits for the result later
show client.query("select 5 a", async: true)
error { client.query("select 1") }
show client.async_result.to_a

# more than one result
multi = Mysql2::Client.new(OPTIONS.merge(flags: Mysql2::Client::MULTI_STATEMENTS))
show multi.query("select 1 a; select 2 b; set @x = 1").to_a
show multi.more_results?, multi.next_result, multi.store_result.to_a, multi.next_result, multi.store_result,
     multi.more_results?, multi.next_result
multi.query("select 1; select 2")
multi.abandon_results!
show multi.query("select 3 c").to_a

# three connections wait at the same time
started = Process.clock_gettime(Process::CLOCK_MONOTONIC)
threads = Array.new(3) { |i| Thread.new { Mysql2::Client.new(OPTIONS).query("select sleep(0.5) s, #{i} i").first["i"] } }
show threads.map(&:value)
show Process.clock_gettime(Process::CLOCK_MONOTONIC) - started < 1.3

error { Mysql2::Client.new(OPTIONS.merge(read_timeout: 1)).query("select sleep(3)") }
error { Mysql2::Client.new(OPTIONS.merge(password: "wrong")) }
closed = Mysql2::Client.new(OPTIONS)
closed.close
error { closed.query("select 1") }
show closed.closed?, closed.ping, client.ping
show Mysql2::Client.new(OPTIONS.merge(init_command: "set @v = 42")).query("select @v v").first
client.query("drop table ty")
show :done
