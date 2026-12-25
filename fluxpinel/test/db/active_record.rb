# active_record.rb ADAPTER -- ActiveRecord on a real database: a schema,
# each kind of column, queries, validations, transactions, and a pool
# under threads. ADAPTER is sqlite3, postgresql, mysql2 or trilogy.
require_relative "support"

adapter = ARGV[0] or abort "usage: active_record.rb ADAPTER"
begin
  require "active_record"
rescue LoadError => e
  DBTest.skip(e.message)
end

config =
  case adapter
  when "sqlite3" then { adapter: "sqlite3", database: ":memory:" }
  when "postgresql"
    { adapter: "postgresql", host: DBTest::HOST, port: DBTest::PG_PORT, username: DBTest::USER,
      password: DBTest::PASSWORD, database: DBTest::NAME }
  when "mysql2"
    { adapter: "mysql2", host: DBTest::HOST, port: DBTest::MYSQL_PORT, username: DBTest::USER,
      password: DBTest::PASSWORD, database: DBTest::NAME }
  when "trilogy"
    { adapter: "trilogy", host: DBTest::HOST, port: DBTest::MYSQL_PORT, username: DBTest::USER,
      password: DBTest::PASSWORD, database: DBTest::NAME }
  else abort "active_record.rb: no adapter #{adapter}"
  end
config[:prepared_statements] = true if ENV["FX_DB_PREPARED"]

begin
  ActiveRecord::Base.establish_connection(config)
  ActiveRecord::Base.connection.select_value("select 1")
rescue LoadError, ActiveRecord::ActiveRecordError => e
  DBTest.skip(e.message)
end

ActiveRecord::Schema.verbose = false
ActiveRecord::Schema.define do
  create_table :users, force: :cascade do |t|
    t.string :name, null: false
    t.integer :age
    t.decimal :balance, precision: 10, scale: 2
    t.boolean :admin, default: false
    t.float :score
    t.date :born_on
    t.datetime :seen_at
    t.binary :blob
    t.json :prefs
    t.timestamps
  end
  add_index :users, :name, unique: true
  create_table :posts, force: :cascade do |t|
    t.references :user
    t.string :title
    t.text :body
  end
  create_table(:counters, force: true) { |t| t.integer :n, default: 0 }
end

class User < ActiveRecord::Base
  # (MariaDB keeps a json column as text, so the model names the type)
  attribute :prefs, :json
  has_many :posts, dependent: :destroy
  validates :name, presence: true
end

class Post < ActiveRecord::Base
  belongs_to :user
end

class Counter < ActiveRecord::Base
end

user = User.create!(name: "Andi", age: 40, balance: BigDecimal("12.34"), admin: true, score: 1.5,
                    born_on: Date.new(1986, 1, 2), seen_at: Time.utc(2026, 12, 24, 10, 11, 12),
                    blob: "\x00\x01\xff".b, prefs: { "a" => [1, 2, nil], "ü" => "ö" })
user.posts.create!(title: "Hallo", body: "Welt 'quote' \\ ünïcödé 日本")
User.create!(name: "Bea", age: 30)
user = User.find(user.id)
show [user.name, user.age, user.balance, user.admin, user.score, user.born_on, user.seen_at.utc, user.blob,
      user.prefs]
show User.count
show User.where("age > ?", 35).pluck(:name)
show User.where(name: %w[Andi Bea]).order(age: :asc).map(&:name)
show User.joins(:posts).first.posts.first.body
show(User.includes(:posts).order(:id).map { |u| [u.name, u.posts.size] })
show User.new.valid?
error { User.create!(name: "Andi") }
error { User.create!(name: nil) }
User.transaction do
  User.create!(name: "X")
  raise ActiveRecord::Rollback
end
show User.count
user.update!(age: 41)
show User.find(user.id).age
show User.group(:name).order(:name).sum(:age)
show User.where(admin: true).exists?, User.maximum(:age), User.average(:age).to_f
show User.connection.select_value("select 1 + 1").to_i
show User.connection.tables.sort
show(User.columns.map { |c| [c.name, c.type] })
show User.where("name like ?", "%nd%").limit(1).offset(0).to_a.size
now = Time.utc(2026, 1, 1)
User.insert_all([{ name: "C", created_at: now, updated_at: now }, { name: "D", created_at: now, updated_at: now }])
show User.order(:name).pluck(:name)
show User.find_by(name: "C").updated_at.utc
bea = User.find_by(name: "Bea")
bea.touch
show bea.updated_at.class
user.destroy
show User.count, Post.count

# a pool under threads; sqlite has one connection in memory
unless adapter == "sqlite3"
  row = Counter.create!
  threads = Array.new(4) do
    Thread.new { 5.times { Counter.transaction { Counter.lock.find(row.id).increment!(:n) } } }
  end
  threads.each(&:join)
  show Counter.find(row.id).n
end
ActiveRecord::Schema.define do
  drop_table :counters
  drop_table :posts
  drop_table :users
end
show :done
