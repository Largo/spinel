# trilogy.rb -- the trilogy gem on a real server: queries and their casts,
# the query flags, more than one result, large packets, threads, timeouts
# and errors.
require_relative "support"

begin
  require "trilogy"
rescue LoadError => e
  DBTest.skip(e.message)
end

OPTIONS = { host: DBTest::HOST, port: DBTest::MYSQL_PORT, username: DBTest::USER, password: DBTest::PASSWORD,
            database: DBTest::NAME }.freeze

def connect(**more) = Trilogy.new(OPTIONS.merge(more))

begin
  client = connect
rescue Trilogy::Error => e
  DBTest.skip(e.message)
end

show client.server_version.class, client.ping, client.server_info[:id].class, client.connected_host.class
result = client.query("select 1 a, 'x' b, 1.5 c, cast(2.5 as double) d, null e, cast('2026-01-02 03:04:05.5' as " \
                      "datetime(3)) g, cast('2026-01-02' as date) h, x'00ff' i, 'ü' j, cast('01:02:03' as time) k")
show result.fields, result.rows, result.count, result.affected_rows, result.last_insert_id, result.in_transaction?
show result.each_hash.first

client.query("drop table if exists tt")
client.query(<<~SQL)
  create table tt(id bigint unsigned primary key auto_increment, a tinyint unsigned, b smallint, e bigint unsigned,
    f double, fl float, g char(3), h varbinary(5), i text, j enum('x','y'), l year, m bit(1), n bit(9),
    q timestamp(3) null, r time(3), s decimal(30,10), s0 decimal(10,0), t longblob, dt date, dm datetime(6),
    bo tinyint(1))
SQL
insert = client.query(<<~SQL)
  insert into tt(a, b, e, f, fl, g, h, i, j, l, m, n, q, r, s, s0, t, dt, dm, bo) values
    (255, -32768, 18446744073709551615, 1e100, 1.1, 'abc', x'0001020304', 'tx', 'y', 2026, 1, 257,
     '2026-06-07 08:09:10.123', '01:02:03.5', 12345678901234567890.0123456789, 7, repeat('z', 70000),
     '2026-12-24', '2026-12-24 10:11:12.123456', 1),
    (1, null, null, null, null, null, null, null, null, null, null, null, null, null, null, null, null, null,
     null, 0)
SQL
show insert.affected_rows, insert.last_insert_id, insert.rows, insert.fields, client.affected_rows,
     client.last_insert_id, client.warning_count
show client.query("select * from tt order by id").rows
[Trilogy::QUERY_FLAGS_NONE, Trilogy::QUERY_FLAGS_CAST | Trilogy::QUERY_FLAGS_CAST_BOOLEANS,
 Trilogy::QUERY_FLAGS_CAST | Trilogy::QUERY_FLAGS_CAST_ALL_DECIMALS_TO_BIGDECIMALS,
 Trilogy::QUERY_FLAGS_CAST | Trilogy::QUERY_FLAGS_FLATTEN_ROWS].each do |flags|
  show client.query_with_flags("select a, m, s0, dm, bo from tt order by id", flags).rows
end
show client.query_flags
show client.query_with_flags("select dm from tt where id = 1", Trilogy::QUERY_FLAGS_CAST |
                                                                Trilogy::QUERY_FLAGS_LOCAL_TIMEZONE).rows[0][0].utc_offset
show client.query("select cast('0000-00-00' as date) e, cast(null as datetime) f").rows

show client.escape("a'b\"c\\\n\0\x1a"), client.escape("plain")
error { client.query("select * from nope") }
error { client.query("selec") }
error { client.query(nil) }
client.query("begin")
show client.in_transaction?, client.query("select 1").in_transaction?
client.query("rollback")
show client.in_transaction?, client.server_status & Trilogy::SERVER_STATUS_AUTOCOMMIT
show client.change_db(DBTest::NAME), client.check, client.closed?

# a statement of 3 MB, and a value of 3 MB back
big = "y" * 3_000_000
show client.query("select length('#{big}') n, repeat('q', 3000000) v").rows[0].map { |v| v.is_a?(String) ? v.size : v }

# more than one result
multi = connect(multi_statement: true)
show multi.query("select 1 a; select 2 b; set @x = 1").rows
show multi.more_results_exist?, multi.next_result.rows, multi.more_results_exist?, multi.next_result.rows,
     multi.more_results_exist?, multi.next_result
multi.query("select 1; select 2; select 3")
show multi.abandon_results!, multi.query("select 3 c").rows
show multi.set_server_option(Trilogy::SET_SERVER_MULTI_STATEMENTS_OFF)
error { multi.query("select 1; select 2") }
show multi.set_server_option(Trilogy::SET_SERVER_MULTI_STATEMENTS_ON), multi.query("select 1; select 2").rows,
     multi.abandon_results!

# three connections wait at the same time
started = Process.clock_gettime(Process::CLOCK_MONOTONIC)
threads = Array.new(3) { |i| Thread.new { connect.query("select sleep(0.5) s, #{i} i").rows[0][1] } }
show threads.map(&:value)
show Process.clock_gettime(Process::CLOCK_MONOTONIC) - started < 1.3

slow = connect(read_timeout: 1)
error { slow.query("select sleep(3)") }
show slow.closed?
error { connect(password: "wrong") }
error { connect(database: "fluxpinel_no_such_db") }
found = connect(found_rows: true)
show found.query("update tt set bo = 0 where id = 2").affected_rows, client.query("update tt set bo = 0 where id = 2").affected_rows
client.query("drop table tt")
client.close
show client.closed?
error { client.query("select 1") }
error { client.ping }
show client.close, client.discard!
show :done
