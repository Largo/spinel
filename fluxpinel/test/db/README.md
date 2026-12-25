# The tests of the database drivers

These programs need a database server and the gems of Rails, so `make
test` does not run them. `run.rb` runs each program under CRuby and under
Fluxpinel and compares the output.

```sh
gem install activerecord pg mysql2 trilogy sqlite3
ruby test/db/run.rb build/fluxpinel                 # each adapter
ruby test/db/run.rb build/fluxpinel mysql2          # the adapters named
```

A program that cannot reach its server prints `skip` and the reason, and
`run.rb` counts it as skipped.

| Program | Adapter | The driver of Fluxpinel |
| --- | --- | --- |
| `active_record.rb sqlite3` | `sqlite3` | the `sqlite3` package of spinel, `lib/sqlite3/sqlite3_native.rb` |
| `active_record.rb postgresql` | `postgresql` | `lib/pg_ext.rb` under the `pg` gem, over libpq |
| `active_record.rb mysql2` | `mysql2` | `lib/mysql2/mysql2.rb` under the `mysql2` gem, over libmariadb |
| `mysql2.rb` | none | the same, with no ActiveRecord |
| `active_record.rb trilogy` | `trilogy` | `lib/trilogy/cext.rb` under the `trilogy` gem: the protocol of MySQL in Ruby |
| `trilogy.rb` | none | the same, with no ActiveRecord |

The server, the user and the database come from the environment:

| Variable | Default |
| --- | --- |
| `FX_DB_HOST` | `127.0.0.1` |
| `FX_DB_USER` | `fluxpinel` |
| `FX_DB_PASSWORD` | `fluxpinel` |
| `FX_DB_NAME` | `fluxpinel_test` |
| `FX_PG_PORT`, `FX_MYSQL_PORT` | `5432`, `3306` |

`FX_DB_PREPARED=1` runs ActiveRecord with prepared statements.

Set up the databases once:

```sh
psql -c "create user fluxpinel password 'fluxpinel'" -c "create database fluxpinel_test owner fluxpinel"
mariadb -e "create user 'fluxpinel'@'%' identified by 'fluxpinel';
            create database fluxpinel_test character set utf8mb4;
            grant all on fluxpinel_test.* to 'fluxpinel'@'%'"
```

The programs print each value through `show`, which writes a Hash and a
String the same way in each version of Ruby.
