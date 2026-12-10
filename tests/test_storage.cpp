#define CATCH_CONFIG_MAIN
#include "third_party/catch.hpp"
#include "storage.h"

#include <cstdio>
#include <thread>
#include <chrono>
#include <algorithm>
#include <fstream>
#include <iterator>
#include <utime.h>
#include <ctime>
#include <limits>

using namespace litekv;

namespace {
std::string temp_aof_path(const char* name) {
    return std::string("/tmp/litekv_test_") + name + ".aof";
}
}

TEST_CASE("set and get a value", "[storage]") {
    auto path = temp_aof_path("set_get");
    std::remove(path.c_str());
    Storage storage(path);

    storage.set("foo", "bar");
    auto val = storage.get("foo");
    REQUIRE(val.has_value());
    REQUIRE(val.value() == "bar");
}

TEST_CASE("get on missing key returns nullopt", "[storage]") {
    auto path = temp_aof_path("missing");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE_FALSE(storage.get("nope").has_value());
}

TEST_CASE("del removes a key", "[storage]") {
    auto path = temp_aof_path("del");
    std::remove(path.c_str());
    Storage storage(path);

    storage.set("foo", "bar");
    REQUIRE(storage.del("foo"));
    REQUIRE_FALSE(storage.exists("foo"));
    REQUIRE_FALSE(storage.del("foo"));
}

TEST_CASE("exists reflects presence and expiry", "[storage]") {
    auto path = temp_aof_path("exists");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE_FALSE(storage.exists("foo"));
    storage.set("foo", "bar");
    REQUIRE(storage.exists("foo"));

    storage.set("ephemeral", "v", 1);
    std::this_thread::sleep_for(std::chrono::milliseconds(1100));
    REQUIRE_FALSE(storage.exists("ephemeral"));
}

TEST_CASE("incrby increments and decrements integer values", "[storage]") {
    auto path = temp_aof_path("incrby");
    std::remove(path.c_str());
    Storage storage(path);

    auto v1 = storage.incrby("counter", 1);
    REQUIRE(v1.has_value());
    REQUIRE(v1.value() == 1);

    auto v2 = storage.incrby("counter", 5);
    REQUIRE(v2.has_value());
    REQUIRE(v2.value() == 6);

    auto v3 = storage.incrby("counter", -10);
    REQUIRE(v3.has_value());
    REQUIRE(v3.value() == -4);
}

TEST_CASE("incrby fails on non-integer value", "[storage]") {
    auto path = temp_aof_path("incrby_bad");
    std::remove(path.c_str());
    Storage storage(path);

    storage.set("notanumber", "hello");
    auto result = storage.incrby("notanumber", 1);
    REQUIRE_FALSE(result.has_value());
}

TEST_CASE("incrbyfloat increments float values and formats the result", "[storage]") {
    auto path = temp_aof_path("incrbyfloat");
    std::remove(path.c_str());
    Storage storage(path);

    auto v1 = storage.incrbyfloat("price", 10.5);
    REQUIRE(v1.has_value());
    REQUIRE(v1.value() == "10.5");

    auto v2 = storage.incrbyfloat("price", 0.25);
    REQUIRE(v2.has_value());
    REQUIRE(v2.value() == "10.75");

    auto v3 = storage.incrbyfloat("price", -3.25);
    REQUIRE(v3.has_value());
    REQUIRE(v3.value() == "7.5");
}

TEST_CASE("incrbyfloat on a fresh key starts from zero", "[storage]") {
    auto path = temp_aof_path("incrbyfloat_fresh");
    std::remove(path.c_str());
    Storage storage(path);

    auto v = storage.incrbyfloat("counter", 3.25);
    REQUIRE(v.has_value());
    REQUIRE(v.value() == "3.25");
}

TEST_CASE("incrbyfloat fails on non-numeric value", "[storage]") {
    auto path = temp_aof_path("incrbyfloat_bad");
    std::remove(path.c_str());
    Storage storage(path);

    storage.set("notanumber", "hello");
    auto result = storage.incrbyfloat("notanumber", 1.0);
    REQUIRE_FALSE(result.has_value());
}

TEST_CASE("ttl reports -1 for no expiry and -2 for missing key", "[storage]") {
    auto path = temp_aof_path("ttl");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE(storage.ttl("missing") == -2);
    storage.set("persistent", "v");
    REQUIRE(storage.ttl("persistent") == -1);
}

TEST_CASE("append creates key when missing and returns new length", "[storage]") {
    auto path = temp_aof_path("append_new");
    std::remove(path.c_str());
    Storage storage(path);

    auto len = storage.append("greeting", "Hello");
    REQUIRE(len == 5);
    REQUIRE(storage.get("greeting").value() == "Hello");
}

TEST_CASE("append concatenates onto existing value", "[storage]") {
    auto path = temp_aof_path("append_existing");
    std::remove(path.c_str());
    Storage storage(path);

    storage.set("greeting", "Hello");
    auto len = storage.append("greeting", "World");
    REQUIRE(len == 10);
    REQUIRE(storage.get("greeting").value() == "HelloWorld");
}

TEST_CASE("strlen returns value length or zero for missing key", "[storage]") {
    auto path = temp_aof_path("strlen");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE(storage.strlen("missing") == 0);
    storage.set("greeting", "hello");
    REQUIRE(storage.strlen("greeting") == 5);
}

TEST_CASE("mset sets multiple keys and mget reads them back", "[storage]") {
    auto path = temp_aof_path("mset_mget");
    std::remove(path.c_str());
    Storage storage(path);

    storage.mset({{"a", "1"}, {"b", "2"}});
    auto results = storage.mget({"a", "b", "missing"});
    REQUIRE(results.size() == 3);
    REQUIRE(results[0].value() == "1");
    REQUIRE(results[1].value() == "2");
    REQUIRE_FALSE(results[2].has_value());
}

TEST_CASE("getset returns old value and sets new one", "[storage]") {
    auto path = temp_aof_path("getset");
    std::remove(path.c_str());
    Storage storage(path);

    auto v1 = storage.getset("foo", "bar");
    REQUIRE_FALSE(v1.has_value());
    REQUIRE(storage.get("foo").value() == "bar");

    auto v2 = storage.getset("foo", "baz");
    REQUIRE(v2.has_value());
    REQUIRE(v2.value() == "bar");
    REQUIRE(storage.get("foo").value() == "baz");
}

TEST_CASE("getdel returns the value and removes the key", "[storage]") {
    auto path = temp_aof_path("getdel");
    std::remove(path.c_str());
    Storage storage(path);

    storage.set("foo", "bar");
    auto val = storage.getdel("foo");
    REQUIRE(val.has_value());
    REQUIRE(val.value() == "bar");
    REQUIRE_FALSE(storage.exists("foo"));
}

TEST_CASE("getdel on missing key returns nullopt and deletes nothing", "[storage]") {
    auto path = temp_aof_path("getdel_missing");
    std::remove(path.c_str());
    Storage storage(path);

    auto val = storage.getdel("nope");
    REQUIRE_FALSE(val.has_value());
}

TEST_CASE("setnx only sets when key is absent", "[storage]") {
    auto path = temp_aof_path("setnx");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE(storage.setnx("foo", "bar"));
    REQUIRE(storage.get("foo").value() == "bar");

    REQUIRE_FALSE(storage.setnx("foo", "baz"));
    REQUIRE(storage.get("foo").value() == "bar");
}

TEST_CASE("rename moves a value to a new key", "[storage]") {
    auto path = temp_aof_path("rename");
    std::remove(path.c_str());
    Storage storage(path);

    storage.set("foo", "bar");
    REQUIRE(storage.rename("foo", "baz"));
    REQUIRE_FALSE(storage.exists("foo"));
    REQUIRE(storage.get("baz").value() == "bar");
}

TEST_CASE("rename fails when source key is missing", "[storage]") {
    auto path = temp_aof_path("rename_missing");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE_FALSE(storage.rename("nope", "dest"));
}

TEST_CASE("rename overwrites an existing destination key", "[storage]") {
    auto path = temp_aof_path("rename_overwrite");
    std::remove(path.c_str());
    Storage storage(path);

    storage.set("foo", "bar");
    storage.set("baz", "old");
    REQUIRE(storage.rename("foo", "baz"));
    REQUIRE(storage.get("baz").value() == "bar");
    REQUIRE_FALSE(storage.exists("foo"));
}

TEST_CASE("expire sets a ttl on an existing key", "[storage]") {
    auto path = temp_aof_path("expire");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE_FALSE(storage.expire("missing", 10));

    storage.set("foo", "bar");
    REQUIRE(storage.ttl("foo") == -1);
    REQUIRE(storage.expire("foo", 100));
    int t = storage.ttl("foo");
    REQUIRE(t > 0);
    REQUIRE(t <= 100);
}

TEST_CASE("expire with non-positive ttl deletes the key", "[storage]") {
    auto path = temp_aof_path("expire_delete");
    std::remove(path.c_str());
    Storage storage(path);

    storage.set("foo", "bar");
    REQUIRE(storage.expire("foo", 0));
    REQUIRE_FALSE(storage.exists("foo"));
}

TEST_CASE("persist removes a key's ttl", "[storage]") {
    auto path = temp_aof_path("persist");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE_FALSE(storage.persist("missing"));

    storage.set("foo", "bar");
    REQUIRE_FALSE(storage.persist("foo"));

    storage.set("foo", "bar", 100);
    REQUIRE(storage.persist("foo"));
    REQUIRE(storage.ttl("foo") == -1);
}

TEST_CASE("pexpire sets a millisecond ttl on an existing key", "[storage]") {
    auto path = temp_aof_path("pexpire");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE_FALSE(storage.pexpire("missing", 10000));

    storage.set("foo", "bar");
    REQUIRE(storage.pttl("foo") == -1);
    REQUIRE(storage.pexpire("foo", 100000));
    long long t = storage.pttl("foo");
    REQUIRE(t > 0);
    REQUIRE(t <= 100000);
}

TEST_CASE("pexpire with non-positive ttl deletes the key", "[storage]") {
    auto path = temp_aof_path("pexpire_delete");
    std::remove(path.c_str());
    Storage storage(path);

    storage.set("foo", "bar");
    REQUIRE(storage.pexpire("foo", 0));
    REQUIRE_FALSE(storage.exists("foo"));
}

TEST_CASE("pttl reports -1 for no expiry and -2 for missing key", "[storage]") {
    auto path = temp_aof_path("pttl");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE(storage.pttl("missing") == -2);
    storage.set("persistent", "v");
    REQUIRE(storage.pttl("persistent") == -1);
}

TEST_CASE("keys matches glob patterns", "[storage]") {
    auto path = temp_aof_path("keys");
    std::remove(path.c_str());
    Storage storage(path);

    storage.set("foo", "1");
    storage.set("foobar", "2");
    storage.set("bar", "3");

    auto all = storage.keys("*");
    std::sort(all.begin(), all.end());
    REQUIRE(all == std::vector<std::string>{"bar", "foo", "foobar"});

    auto foo_star = storage.keys("foo*");
    std::sort(foo_star.begin(), foo_star.end());
    REQUIRE(foo_star == std::vector<std::string>{"foo", "foobar"});

    auto exact = storage.keys("bar");
    REQUIRE(exact == std::vector<std::string>{"bar"});

    auto q = storage.keys("fo?");
    REQUIRE(q == std::vector<std::string>{"foo"});

    auto none = storage.keys("nomatch*");
    REQUIRE(none.empty());
}

TEST_CASE("keys excludes expired entries", "[storage]") {
    auto path = temp_aof_path("keys_expired");
    std::remove(path.c_str());
    Storage storage(path);

    storage.set("persistent", "v");
    storage.set("ephemeral", "v", 1);
    std::this_thread::sleep_for(std::chrono::milliseconds(1100));

    auto all = storage.keys("*");
    REQUIRE(all == std::vector<std::string>{"persistent"});
}

TEST_CASE("scan iterates all keys across multiple calls", "[storage]") {
    auto path = temp_aof_path("scan");
    std::remove(path.c_str());
    Storage storage(path);

    storage.set("a", "1");
    storage.set("b", "2");
    storage.set("c", "3");
    storage.set("d", "4");
    storage.set("e", "5");

    std::vector<std::string> collected;
    size_t cursor = 0;
    do {
        auto [next, batch] = storage.scan(cursor, "*", 2);
        collected.insert(collected.end(), batch.begin(), batch.end());
        cursor = next;
    } while (cursor != 0);

    std::sort(collected.begin(), collected.end());
    REQUIRE(collected == std::vector<std::string>{"a", "b", "c", "d", "e"});
}

TEST_CASE("scan respects match pattern", "[storage]") {
    auto path = temp_aof_path("scan_match");
    std::remove(path.c_str());
    Storage storage(path);

    storage.set("foo", "1");
    storage.set("foobar", "2");
    storage.set("bar", "3");

    auto [next, batch] = storage.scan(0, "foo*", 10);
    REQUIRE(next == 0);
    std::sort(batch.begin(), batch.end());
    REQUIRE(batch == std::vector<std::string>{"foo", "foobar"});
}

TEST_CASE("scan on empty storage returns cursor 0 and no keys", "[storage]") {
    auto path = temp_aof_path("scan_empty");
    std::remove(path.c_str());
    Storage storage(path);

    auto [next, batch] = storage.scan(0, "*", 10);
    REQUIRE(next == 0);
    REQUIRE(batch.empty());
}

TEST_CASE("hset creates a field and hget reads it back", "[storage]") {
    auto path = temp_aof_path("hset_hget");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE(storage.hset("user", "name", "alice"));
    REQUIRE(storage.hget("user", "name").value() == "alice");
    REQUIRE_FALSE(storage.hget("user", "missing").has_value());
    REQUIRE_FALSE(storage.hget("nokey", "name").has_value());
}

TEST_CASE("hset returns false when updating an existing field", "[storage]") {
    auto path = temp_aof_path("hset_update");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE(storage.hset("user", "name", "alice"));
    REQUIRE_FALSE(storage.hset("user", "name", "bob"));
    REQUIRE(storage.hget("user", "name").value() == "bob");
}

TEST_CASE("del removes a hash key", "[storage]") {
    auto path = temp_aof_path("del_hash");
    std::remove(path.c_str());
    Storage storage(path);

    storage.hset("user", "name", "alice");
    REQUIRE(storage.exists("user"));
    REQUIRE(storage.del("user"));
    REQUIRE_FALSE(storage.exists("user"));
    REQUIRE_FALSE(storage.hget("user", "name").has_value());
}

TEST_CASE("hdel removes fields and reports the removed count", "[storage]") {
    auto path = temp_aof_path("hdel");
    std::remove(path.c_str());
    Storage storage(path);

    storage.hset("user", "name", "alice");
    storage.hset("user", "age", "30");

    REQUIRE(storage.hdel("user", {"name", "missing"}) == 1);
    REQUIRE_FALSE(storage.hget("user", "name").has_value());
    REQUIRE(storage.hget("user", "age").value() == "30");
}

TEST_CASE("hdel removes the key entirely once all fields are gone", "[storage]") {
    auto path = temp_aof_path("hdel_empty");
    std::remove(path.c_str());
    Storage storage(path);

    storage.hset("user", "name", "alice");
    REQUIRE(storage.hdel("user", {"name"}) == 1);
    REQUIRE_FALSE(storage.exists("user"));
    REQUIRE(storage.hdel("user", {"name"}) == 0);
}

TEST_CASE("hgetall returns all field-value pairs", "[storage]") {
    auto path = temp_aof_path("hgetall");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE(storage.hgetall("missing").empty());

    storage.hset("user", "name", "alice");
    storage.hset("user", "age", "30");
    auto pairs = storage.hgetall("user");
    std::sort(pairs.begin(), pairs.end());
    REQUIRE(pairs.size() == 2);
    REQUIRE(pairs[0] == std::make_pair(std::string("age"), std::string("30")));
    REQUIRE(pairs[1] == std::make_pair(std::string("name"), std::string("alice")));
}

TEST_CASE("hexists reports field presence", "[storage]") {
    auto path = temp_aof_path("hexists");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE_FALSE(storage.hexists("user", "name"));
    storage.hset("user", "name", "alice");
    REQUIRE(storage.hexists("user", "name"));
    REQUIRE_FALSE(storage.hexists("user", "age"));
}

TEST_CASE("hlen reports the number of fields", "[storage]") {
    auto path = temp_aof_path("hlen");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE(storage.hlen("user") == 0);
    storage.hset("user", "name", "alice");
    storage.hset("user", "age", "30");
    REQUIRE(storage.hlen("user") == 2);
    storage.hdel("user", {"name"});
    REQUIRE(storage.hlen("user") == 1);
}

TEST_CASE("hkeys returns all field names", "[storage]") {
    auto path = temp_aof_path("hkeys");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE(storage.hkeys("missing").empty());

    storage.hset("user", "name", "alice");
    storage.hset("user", "age", "30");
    auto fields = storage.hkeys("user");
    std::sort(fields.begin(), fields.end());
    REQUIRE(fields == std::vector<std::string>{"age", "name"});
}

TEST_CASE("hvals returns all field values", "[storage]") {
    auto path = temp_aof_path("hvals");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE(storage.hvals("missing").empty());

    storage.hset("user", "name", "alice");
    storage.hset("user", "age", "30");
    auto values = storage.hvals("user");
    std::sort(values.begin(), values.end());
    REQUIRE(values == std::vector<std::string>{"30", "alice"});
}

TEST_CASE("hrandfield returns a field without removing it", "[storage]") {
    auto path = temp_aof_path("hrandfield");
    std::remove(path.c_str());
    Storage storage(path);

    storage.hset("user", "name", "alice");
    storage.hset("user", "age", "30");
    auto field = storage.hrandfield("user");
    REQUIRE(field.has_value());
    REQUIRE(storage.hlen("user") == 2);
    REQUIRE(storage.hexists("user", field.value()));
}

TEST_CASE("hrandfield returns nullopt for a missing or empty hash", "[storage]") {
    auto path = temp_aof_path("hrandfield_missing");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE(storage.hrandfield("missing") == std::nullopt);
}

TEST_CASE("hscan iterates all fields across multiple calls", "[storage]") {
    auto path = temp_aof_path("hscan");
    std::remove(path.c_str());
    Storage storage(path);

    storage.hset("user", "a", "1");
    storage.hset("user", "b", "2");
    storage.hset("user", "c", "3");

    std::vector<std::pair<std::string, std::string>> collected;
    size_t cursor = 0;
    do {
        auto [next, batch] = storage.hscan("user", cursor, "*", 2);
        collected.insert(collected.end(), batch.begin(), batch.end());
        cursor = next;
    } while (cursor != 0);

    std::sort(collected.begin(), collected.end());
    REQUIRE(collected == std::vector<std::pair<std::string, std::string>>{
        {"a", "1"}, {"b", "2"}, {"c", "3"}});
}

TEST_CASE("hscan respects match pattern", "[storage]") {
    auto path = temp_aof_path("hscan_match");
    std::remove(path.c_str());
    Storage storage(path);

    storage.hset("user", "foo", "1");
    storage.hset("user", "foobar", "2");
    storage.hset("user", "bar", "3");

    auto [next, batch] = storage.hscan("user", 0, "foo*", 10);
    REQUIRE(next == 0);
    REQUIRE(batch.size() == 2);
}

TEST_CASE("hscan returns cursor 0 and no fields for a missing key", "[storage]") {
    auto path = temp_aof_path("hscan_missing");
    std::remove(path.c_str());
    Storage storage(path);

    auto [next, batch] = storage.hscan("missing", 0, "*", 10);
    REQUIRE(next == 0);
    REQUIRE(batch.empty());
}

TEST_CASE("hincrby creates and increments an integer field", "[storage]") {
    auto path = temp_aof_path("hincrby");
    std::remove(path.c_str());
    Storage storage(path);

    auto v1 = storage.hincrby("user", "visits", 1);
    REQUIRE(v1.has_value());
    REQUIRE(v1.value() == 1);

    auto v2 = storage.hincrby("user", "visits", 4);
    REQUIRE(v2.has_value());
    REQUIRE(v2.value() == 5);

    auto v3 = storage.hincrby("user", "visits", -2);
    REQUIRE(v3.has_value());
    REQUIRE(v3.value() == 3);
}

TEST_CASE("hincrby fails on a non-integer field", "[storage]") {
    auto path = temp_aof_path("hincrby_bad");
    std::remove(path.c_str());
    Storage storage(path);

    storage.hset("user", "name", "alice");
    auto result = storage.hincrby("user", "name", 1);
    REQUIRE_FALSE(result.has_value());
    REQUIRE(storage.hget("user", "name").value() == "alice");
}

TEST_CASE("hincrbyfloat creates and increments a float field", "[storage]") {
    auto path = temp_aof_path("hincrbyfloat");
    std::remove(path.c_str());
    Storage storage(path);

    auto v1 = storage.hincrbyfloat("user", "balance", 10.5);
    REQUIRE(v1.has_value());
    REQUIRE(v1.value() == "10.5");

    auto v2 = storage.hincrbyfloat("user", "balance", -3.25);
    REQUIRE(v2.has_value());
    REQUIRE(v2.value() == "7.25");
}

TEST_CASE("hincrbyfloat fails on a non-numeric field", "[storage]") {
    auto path = temp_aof_path("hincrbyfloat_bad");
    std::remove(path.c_str());
    Storage storage(path);

    storage.hset("user", "name", "alice");
    auto result = storage.hincrbyfloat("user", "name", 1.0);
    REQUIRE_FALSE(result.has_value());
    REQUIRE(storage.hget("user", "name").value() == "alice");
}

TEST_CASE("lpush prepends values so the last argument ends up at the head", "[storage]") {
    auto path = temp_aof_path("lpush");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE(storage.lpush("mylist", {"a", "b", "c"}) == 3);
    REQUIRE(storage.lrange("mylist", 0, -1) == std::vector<std::string>{"c", "b", "a"});
}

TEST_CASE("rpush appends values in argument order", "[storage]") {
    auto path = temp_aof_path("rpush");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE(storage.rpush("mylist", {"a", "b", "c"}) == 3);
    REQUIRE(storage.lrange("mylist", 0, -1) == std::vector<std::string>{"a", "b", "c"});
}

TEST_CASE("lpush and rpush accumulate onto an existing list", "[storage]") {
    auto path = temp_aof_path("lpush_rpush_mix");
    std::remove(path.c_str());
    Storage storage(path);

    storage.rpush("mylist", {"b", "c"});
    REQUIRE(storage.lpush("mylist", {"a"}) == 3);
    REQUIRE(storage.rpush("mylist", {"d"}) == 4);
    REQUIRE(storage.lrange("mylist", 0, -1) == std::vector<std::string>{"a", "b", "c", "d"});
}

TEST_CASE("lpop removes and returns the head of a list", "[storage]") {
    auto path = temp_aof_path("lpop");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE_FALSE(storage.lpop("mylist").has_value());

    storage.rpush("mylist", {"a", "b", "c"});
    auto v = storage.lpop("mylist");
    REQUIRE(v.has_value());
    REQUIRE(v.value() == "a");
    REQUIRE(storage.lrange("mylist", 0, -1) == std::vector<std::string>{"b", "c"});
}

TEST_CASE("rpop removes and returns the tail of a list", "[storage]") {
    auto path = temp_aof_path("rpop");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE_FALSE(storage.rpop("mylist").has_value());

    storage.rpush("mylist", {"a", "b", "c"});
    auto v = storage.rpop("mylist");
    REQUIRE(v.has_value());
    REQUIRE(v.value() == "c");
    REQUIRE(storage.lrange("mylist", 0, -1) == std::vector<std::string>{"a", "b"});
}

TEST_CASE("lpop and rpop remove the key once the list is empty", "[storage]") {
    auto path = temp_aof_path("pop_empty");
    std::remove(path.c_str());
    Storage storage(path);

    storage.rpush("mylist", {"only"});
    REQUIRE(storage.lpop("mylist").value() == "only");
    REQUIRE_FALSE(storage.exists("mylist"));
    REQUIRE_FALSE(storage.rpop("mylist").has_value());
}

TEST_CASE("lrange supports negative indices and out-of-range bounds", "[storage]") {
    auto path = temp_aof_path("lrange");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE(storage.lrange("missing", 0, -1).empty());

    storage.rpush("mylist", {"a", "b", "c", "d", "e"});
    REQUIRE(storage.lrange("mylist", 0, -1) == std::vector<std::string>{"a", "b", "c", "d", "e"});
    REQUIRE(storage.lrange("mylist", 1, 2) == std::vector<std::string>{"b", "c"});
    REQUIRE(storage.lrange("mylist", -2, -1) == std::vector<std::string>{"d", "e"});
    REQUIRE(storage.lrange("mylist", 3, 100) == std::vector<std::string>{"d", "e"});
    REQUIRE(storage.lrange("mylist", -100, -100).empty());
    REQUIRE(storage.lrange("mylist", -100, 0) == std::vector<std::string>{"a"});
    REQUIRE(storage.lrange("mylist", 4, 1).empty());
    REQUIRE(storage.lrange("mylist", 10, 20).empty());
}

TEST_CASE("llen reports list length or zero for missing key", "[storage]") {
    auto path = temp_aof_path("llen");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE(storage.llen("missing") == 0);
    storage.rpush("mylist", {"a", "b", "c"});
    REQUIRE(storage.llen("mylist") == 3);
    storage.lpop("mylist");
    REQUIRE(storage.llen("mylist") == 2);
}

TEST_CASE("del removes a list key", "[storage]") {
    auto path = temp_aof_path("del_list");
    std::remove(path.c_str());
    Storage storage(path);

    storage.rpush("mylist", {"a"});
    REQUIRE(storage.exists("mylist"));
    REQUIRE(storage.del("mylist"));
    REQUIRE_FALSE(storage.exists("mylist"));
}

TEST_CASE("sadd adds members and reports how many were new", "[storage]") {
    auto path = temp_aof_path("sadd");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE(storage.sadd("myset", {"a", "b", "c"}) == 3);
    REQUIRE(storage.sadd("myset", {"b", "c", "d"}) == 1);

    auto members = storage.smembers("myset");
    std::sort(members.begin(), members.end());
    REQUIRE(members == std::vector<std::string>{"a", "b", "c", "d"});
}

TEST_CASE("srem removes members and reports how many were removed", "[storage]") {
    auto path = temp_aof_path("srem");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE(storage.srem("myset", {"a"}) == 0);

    storage.sadd("myset", {"a", "b", "c"});
    REQUIRE(storage.srem("myset", {"a", "missing"}) == 1);

    auto members = storage.smembers("myset");
    std::sort(members.begin(), members.end());
    REQUIRE(members == std::vector<std::string>{"b", "c"});
}

TEST_CASE("srem removes the key entirely once all members are gone", "[storage]") {
    auto path = temp_aof_path("srem_empty");
    std::remove(path.c_str());
    Storage storage(path);

    storage.sadd("myset", {"only"});
    REQUIRE(storage.srem("myset", {"only"}) == 1);
    REQUIRE_FALSE(storage.exists("myset"));
    REQUIRE(storage.srem("myset", {"only"}) == 0);
}

TEST_CASE("spop removes and returns a member of the set", "[storage]") {
    auto path = temp_aof_path("spop");
    std::remove(path.c_str());
    Storage storage(path);

    storage.sadd("myset", {"a", "b", "c"});
    auto popped = storage.spop("myset");
    REQUIRE(popped.has_value());
    REQUIRE(storage.scard("myset") == 2);
    REQUIRE_FALSE(storage.sismember("myset", popped.value()));
}

TEST_CASE("spop returns nullopt for a missing or empty set", "[storage]") {
    auto path = temp_aof_path("spop_missing");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE(storage.spop("missing") == std::nullopt);
}

TEST_CASE("spop removes the key entirely once the last member is popped", "[storage]") {
    auto path = temp_aof_path("spop_empty");
    std::remove(path.c_str());
    Storage storage(path);

    storage.sadd("myset", {"only"});
    REQUIRE(storage.spop("myset") == std::string("only"));
    REQUIRE_FALSE(storage.exists("myset"));
}

TEST_CASE("srandmember returns a member without removing it", "[storage]") {
    auto path = temp_aof_path("srandmember");
    std::remove(path.c_str());
    Storage storage(path);

    storage.sadd("myset", {"a", "b", "c"});
    auto member = storage.srandmember("myset");
    REQUIRE(member.has_value());
    REQUIRE(storage.scard("myset") == 3);
    REQUIRE(storage.sismember("myset", member.value()));
}

TEST_CASE("srandmember returns nullopt for a missing or empty set", "[storage]") {
    auto path = temp_aof_path("srandmember_missing");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE(storage.srandmember("missing") == std::nullopt);
}

TEST_CASE("smembers returns empty for a missing set", "[storage]") {
    auto path = temp_aof_path("smembers_missing");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE(storage.smembers("missing").empty());
}

TEST_CASE("sscan iterates all members across multiple calls", "[storage]") {
    auto path = temp_aof_path("sscan");
    std::remove(path.c_str());
    Storage storage(path);

    storage.sadd("myset", {"a", "b", "c", "d", "e"});

    std::vector<std::string> collected;
    size_t cursor = 0;
    do {
        auto [next, batch] = storage.sscan("myset", cursor, "*", 2);
        collected.insert(collected.end(), batch.begin(), batch.end());
        cursor = next;
    } while (cursor != 0);

    std::sort(collected.begin(), collected.end());
    REQUIRE(collected == std::vector<std::string>{"a", "b", "c", "d", "e"});
}

TEST_CASE("sscan respects match pattern", "[storage]") {
    auto path = temp_aof_path("sscan_match");
    std::remove(path.c_str());
    Storage storage(path);

    storage.sadd("myset", {"foo", "foobar", "bar"});

    auto [next, batch] = storage.sscan("myset", 0, "foo*", 10);
    REQUIRE(next == 0);
    std::sort(batch.begin(), batch.end());
    REQUIRE(batch == std::vector<std::string>{"foo", "foobar"});
}

TEST_CASE("sscan returns cursor 0 and no members for a missing key", "[storage]") {
    auto path = temp_aof_path("sscan_missing");
    std::remove(path.c_str());
    Storage storage(path);

    auto [next, batch] = storage.sscan("missing", 0, "*", 10);
    REQUIRE(next == 0);
    REQUIRE(batch.empty());
}

TEST_CASE("sdiff returns members of the first key absent from the rest", "[storage]") {
    auto path = temp_aof_path("sdiff");
    std::remove(path.c_str());
    Storage storage(path);

    storage.sadd("a", {"x", "y", "z"});
    storage.sadd("b", {"y"});
    storage.sadd("c", {"z"});
    auto diff = storage.sdiff({"a", "b", "c"});
    std::sort(diff.begin(), diff.end());
    REQUIRE(diff == std::vector<std::string>{"x"});
}

TEST_CASE("sdiff with a single key returns all of its members", "[storage]") {
    auto path = temp_aof_path("sdiff_single");
    std::remove(path.c_str());
    Storage storage(path);

    storage.sadd("a", {"x", "y"});
    auto diff = storage.sdiff({"a"});
    std::sort(diff.begin(), diff.end());
    REQUIRE(diff == std::vector<std::string>{"x", "y"});
}

TEST_CASE("sdiff returns empty when the first key is missing", "[storage]") {
    auto path = temp_aof_path("sdiff_missing_first");
    std::remove(path.c_str());
    Storage storage(path);

    storage.sadd("b", {"y"});
    REQUIRE(storage.sdiff({"missing", "b"}).empty());
}

TEST_CASE("sinter returns only members present in every key", "[storage]") {
    auto path = temp_aof_path("sinter");
    std::remove(path.c_str());
    Storage storage(path);

    storage.sadd("a", {"x", "y", "z"});
    storage.sadd("b", {"y", "z", "w"});
    storage.sadd("c", {"z"});
    auto inter = storage.sinter({"a", "b", "c"});
    REQUIRE(inter == std::vector<std::string>{"z"});
}

TEST_CASE("sinter returns empty when any key is missing", "[storage]") {
    auto path = temp_aof_path("sinter_missing");
    std::remove(path.c_str());
    Storage storage(path);

    storage.sadd("a", {"x"});
    REQUIRE(storage.sinter({"a", "missing"}).empty());
}

TEST_CASE("sunion returns the deduplicated union of every key's members", "[storage]") {
    auto path = temp_aof_path("sunion");
    std::remove(path.c_str());
    Storage storage(path);

    storage.sadd("a", {"x", "y"});
    storage.sadd("b", {"y", "z"});
    auto un = storage.sunion({"a", "b", "missing"});
    std::sort(un.begin(), un.end());
    REQUIRE(un == std::vector<std::string>{"x", "y", "z"});
}

TEST_CASE("sunion of only missing keys returns empty", "[storage]") {
    auto path = temp_aof_path("sunion_missing");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE(storage.sunion({"missing1", "missing2"}).empty());
}

TEST_CASE("sdiffstore writes the difference to dest and returns its cardinality", "[storage]") {
    auto path = temp_aof_path("sdiffstore");
    std::remove(path.c_str());
    Storage storage(path);

    storage.sadd("a", {"x", "y", "z"});
    storage.sadd("b", {"y"});
    REQUIRE(storage.sdiffstore("dest", {"a", "b"}) == 2);
    auto members = storage.smembers("dest");
    std::sort(members.begin(), members.end());
    REQUIRE(members == std::vector<std::string>{"x", "z"});
}

TEST_CASE("sinterstore writes the intersection to dest and returns its cardinality", "[storage]") {
    auto path = temp_aof_path("sinterstore");
    std::remove(path.c_str());
    Storage storage(path);

    storage.sadd("a", {"x", "y", "z"});
    storage.sadd("b", {"y", "z"});
    REQUIRE(storage.sinterstore("dest", {"a", "b"}) == 2);
    auto members = storage.smembers("dest");
    std::sort(members.begin(), members.end());
    REQUIRE(members == std::vector<std::string>{"y", "z"});
}

TEST_CASE("sunionstore writes the union to dest and returns its cardinality", "[storage]") {
    auto path = temp_aof_path("sunionstore");
    std::remove(path.c_str());
    Storage storage(path);

    storage.sadd("a", {"x"});
    storage.sadd("b", {"y"});
    REQUIRE(storage.sunionstore("dest", {"a", "b"}) == 2);
    auto members = storage.smembers("dest");
    std::sort(members.begin(), members.end());
    REQUIRE(members == std::vector<std::string>{"x", "y"});
}

TEST_CASE("s*store fully replaces a pre-existing destination", "[storage]") {
    auto path = temp_aof_path("sstore_replace");
    std::remove(path.c_str());
    Storage storage(path);

    storage.sadd("dest", {"stale"});
    storage.sadd("a", {"x"});
    storage.sadd("b", {"x", "y"});
    REQUIRE(storage.sunionstore("dest", {"a", "b"}) == 2);
    auto members = storage.smembers("dest");
    std::sort(members.begin(), members.end());
    REQUIRE(members == std::vector<std::string>{"x", "y"});
}

TEST_CASE("s*store deletes a pre-existing destination when the result is empty", "[storage]") {
    auto path = temp_aof_path("sstore_empty_result");
    std::remove(path.c_str());
    Storage storage(path);

    storage.sadd("dest", {"stale"});
    storage.sadd("a", {"x"});
    REQUIRE(storage.sinterstore("dest", {"a", "missing"}) == 0);
    REQUIRE_FALSE(storage.exists("dest"));
}

TEST_CASE("del removes a set key", "[storage]") {
    auto path = temp_aof_path("del_set");
    std::remove(path.c_str());
    Storage storage(path);

    storage.sadd("myset", {"a"});
    REQUIRE(storage.exists("myset"));
    REQUIRE(storage.del("myset"));
    REQUIRE_FALSE(storage.exists("myset"));
}

TEST_CASE("del, exists, and touch all recognize a zset-only key", "[storage]") {
    // A key that exists only as a sorted set (never touched any of the other
    // collection maps) used to be invisible to exists()/touch() and del() would
    // report it as already gone without actually erasing zsets_[key].
    auto path = temp_aof_path("zset_key_visibility");
    std::remove(path.c_str());
    Storage storage(path);

    storage.zadd("myzset", {{1.0, "a"}});
    REQUIRE(storage.exists("myzset"));
    REQUIRE(storage.touch(std::vector<std::string>{"myzset"}) == 1);

    REQUIRE(storage.del("myzset"));
    REQUIRE_FALSE(storage.exists("myzset"));
    REQUIRE(storage.zscore("myzset", "a") == std::nullopt);
}

TEST_CASE("flush clears all keys", "[storage]") {
    auto path = temp_aof_path("flush");
    std::remove(path.c_str());
    Storage storage(path);

    storage.set("a", "1");
    storage.set("b", "2");
    REQUIRE(storage.size() == 2);
    storage.flush();
    REQUIRE(storage.size() == 0);
}

TEST_CASE("save writes a snapshot file containing the current dataset", "[storage]") {
    auto path = temp_aof_path("save");
    auto rdb_path = path + ".rdb";
    std::remove(path.c_str());
    std::remove(rdb_path.c_str());
    std::remove((rdb_path + ".tmp").c_str());
    Storage storage(path);

    storage.set("foo", "bar");
    storage.hset("myhash", "field", "value");
    storage.sadd("myset", {"member"});

    REQUIRE(storage.save());

    std::ifstream in(rdb_path);
    REQUIRE(in.is_open());
    std::string contents((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    REQUIRE(contents.find("SET foo bar") != std::string::npos);
    REQUIRE(contents.find("HSET myhash field value") != std::string::npos);
    REQUIRE(contents.find("SADD myset member") != std::string::npos);

    std::remove(rdb_path.c_str());
}

TEST_CASE("set_aof_fsync_policy always still persists writes to the AOF file", "[storage]") {
    auto path = temp_aof_path("fsync_always");
    std::remove(path.c_str());
    Storage storage(path);

    storage.set_aof_fsync_policy(AofFsyncPolicy::ALWAYS);
    storage.set("foo", "bar");

    std::ifstream in(path);
    std::string contents((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    REQUIRE(contents.find("SET foo bar") != std::string::npos);
}

TEST_CASE("set_aof_fsync_policy no still persists writes to the AOF file", "[storage]") {
    auto path = temp_aof_path("fsync_no");
    std::remove(path.c_str());
    Storage storage(path);

    storage.set_aof_fsync_policy(AofFsyncPolicy::NO);
    storage.set("foo", "bar");

    std::ifstream in(path);
    std::string contents((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    REQUIRE(contents.find("SET foo bar") != std::string::npos);
}

TEST_CASE("set_aof_fsync_policy everysec still persists writes to the AOF file", "[storage]") {
    auto path = temp_aof_path("fsync_everysec");
    std::remove(path.c_str());
    Storage storage(path);

    storage.set_aof_fsync_policy(AofFsyncPolicy::EVERYSEC);
    storage.set("foo", "bar");

    std::ifstream in(path);
    std::string contents((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    REQUIRE(contents.find("SET foo bar") != std::string::npos);
}

TEST_CASE("rewrite_aof compacts the AOF file to the current dataset", "[storage]") {
    auto path = temp_aof_path("rewrite");
    std::remove(path.c_str());
    Storage storage(path);

    storage.set("foo", "1");
    storage.set("foo", "2");
    storage.set("foo", "3");
    storage.del("foo");
    storage.set("bar", "keep");

    {
        std::ifstream before(path);
        std::string before_contents((std::istreambuf_iterator<char>(before)), std::istreambuf_iterator<char>());
        REQUIRE(before_contents.find("SET foo 1") != std::string::npos);
    }

    REQUIRE(storage.rewrite_aof());

    std::ifstream after(path);
    std::string after_contents((std::istreambuf_iterator<char>(after)), std::istreambuf_iterator<char>());
    REQUIRE(after_contents.find("SET bar keep") != std::string::npos);
    REQUIRE(after_contents.find("SET foo") == std::string::npos);

    storage.set("baz", "appended-after-rewrite");
    std::ifstream after2(path);
    std::string after2_contents((std::istreambuf_iterator<char>(after2)), std::istreambuf_iterator<char>());
    REQUIRE(after2_contents.find("SET baz appended-after-rewrite") != std::string::npos);
    REQUIRE(after2_contents.find("SET bar keep") != std::string::npos);
}

TEST_CASE("save does not modify the live AOF file", "[storage]") {
    auto path = temp_aof_path("save_no_aof_mutation");
    auto rdb_path = path + ".rdb";
    std::remove(path.c_str());
    std::remove(rdb_path.c_str());
    Storage storage(path);

    storage.set("k", "v");
    REQUIRE(storage.save());

    std::ifstream aof(path);
    std::string aof_contents((std::istreambuf_iterator<char>(aof)), std::istreambuf_iterator<char>());
    REQUIRE(aof_contents.find("SET k v") != std::string::npos);
    REQUIRE(aof_contents.find("myhash") == std::string::npos);

    std::remove(rdb_path.c_str());
}

TEST_CASE("lfu eviction policy evicts the least frequently accessed key", "[storage]") {
    auto path = temp_aof_path("lfu_evict");
    std::remove(path.c_str());
    Storage storage(path, 3);
    storage.set_eviction_policy(EvictionPolicy::LFU);

    storage.set("a", "1");
    storage.set("b", "2");
    storage.set("c", "3");

    for (int i = 0; i < 5; i++) {
        storage.get("a");
        storage.get("c");
    }
    storage.get("b");

    storage.set("d", "4");

    REQUIRE(storage.get("a").has_value());
    REQUIRE(storage.get("c").has_value());
    REQUIRE(storage.get("d").has_value());
    REQUIRE_FALSE(storage.get("b").has_value());
}

TEST_CASE("load_aof prefers a newer rdb snapshot over the aof", "[storage]") {
    auto path = temp_aof_path("rdb_preferred");
    auto rdb_path = path + ".rdb";
    std::remove(path.c_str());
    std::remove(rdb_path.c_str());

    {
        std::ofstream aof(path);
        aof << "SET from_aof old\n";
    }
    struct utimbuf old_time;
    old_time.actime = std::time(nullptr) - 100;
    old_time.modtime = std::time(nullptr) - 100;
    utime(path.c_str(), &old_time);

    {
        std::ofstream rdb(rdb_path);
        rdb << "SET from_rdb new\n";
    }

    Storage storage(path);
    storage.load_aof();

    REQUIRE(storage.get("from_rdb").has_value());
    REQUIRE_FALSE(storage.get("from_aof").has_value());

    std::remove(rdb_path.c_str());
}

TEST_CASE("aof entries round-trip through checksum validation on reload", "[storage]") {
    auto path = temp_aof_path("checksum_roundtrip");
    std::remove(path.c_str());

    {
        Storage storage(path);
        storage.set("k1", "v1");
        storage.set("k2", "v2");
    }

    Storage reloaded(path);
    reloaded.load_aof();
    REQUIRE(reloaded.get("k1").value() == "v1");
    REQUIRE(reloaded.get("k2").value() == "v2");
}

TEST_CASE("load_aof skips entries with a corrupted checksum", "[storage]") {
    auto path = temp_aof_path("checksum_corrupt");
    std::remove(path.c_str());

    {
        std::ofstream aof(path);
        aof << "SET good1 v1 ;;chk=00000000\n";
        aof << "SET good2 v2\n";
    }

    Storage storage(path);
    storage.load_aof();

    REQUIRE_FALSE(storage.get("good1").has_value());
    REQUIRE(storage.get("good2").value() == "v2");
}

TEST_CASE("load_aof recovers gracefully from a truncated/malformed entry", "[storage]") {
    auto path = temp_aof_path("truncated_entry");
    std::remove(path.c_str());

    {
        std::ofstream aof(path);
        aof << "SET before v1\n";
        aof << "ZADD myzset not-a-number member\n";
        aof << "SET after v2\n";
    }

    Storage storage(path);
    REQUIRE_NOTHROW(storage.load_aof());

    REQUIRE(storage.get("before").value() == "v1");
    REQUIRE(storage.get("after").value() == "v2");
    REQUIRE(storage.zscore("myzset", "member") == std::nullopt);
}

TEST_CASE("load_aof recovers from a truncated final line with no trailing newline", "[storage]") {
    auto path = temp_aof_path("truncated_tail");
    std::remove(path.c_str());

    {
        std::ofstream aof(path);
        aof << "SET before v1\n";
        aof << "SET cut_off";
    }

    Storage storage(path);
    REQUIRE_NOTHROW(storage.load_aof());

    REQUIRE(storage.get("before").value() == "v1");
}

TEST_CASE("random eviction policy keeps size bounded at max_keys", "[storage]") {
    auto path = temp_aof_path("random_evict");
    std::remove(path.c_str());
    Storage storage(path, 5);
    storage.set_eviction_policy(EvictionPolicy::RANDOM);

    for (int i = 0; i < 20; i++) {
        storage.set("key" + std::to_string(i), "v");
        REQUIRE(storage.size() <= 5);
    }
    REQUIRE(storage.size() == 5);
}

TEST_CASE("zrank returns ascending score position, ties broken by member", "[storage]") {
    auto path = temp_aof_path("zrank");
    std::remove(path.c_str());
    Storage storage(path);

    storage.zadd("myzset", {{1.0, "a"}, {2.0, "b"}, {2.0, "c"}, {3.0, "d"}});

    REQUIRE(storage.zrank("myzset", "a") == 0);
    REQUIRE(storage.zrank("myzset", "b") == 1);
    REQUIRE(storage.zrank("myzset", "c") == 2);
    REQUIRE(storage.zrank("myzset", "d") == 3);
}

TEST_CASE("zrank returns nullopt for a missing member or key", "[storage]") {
    auto path = temp_aof_path("zrank_missing");
    std::remove(path.c_str());
    Storage storage(path);

    storage.zadd("myzset", {{1.0, "a"}});
    REQUIRE(storage.zrank("myzset", "missing") == std::nullopt);
    REQUIRE(storage.zrank("no_such_key", "a") == std::nullopt);
}

TEST_CASE("zrevrank returns descending score position", "[storage]") {
    auto path = temp_aof_path("zrevrank");
    std::remove(path.c_str());
    Storage storage(path);

    storage.zadd("myzset", {{1.0, "a"}, {2.0, "b"}, {3.0, "d"}});

    REQUIRE(storage.zrevrank("myzset", "d") == 0);
    REQUIRE(storage.zrevrank("myzset", "b") == 1);
    REQUIRE(storage.zrevrank("myzset", "a") == 2);
}

TEST_CASE("zrevrank returns nullopt for a missing member or key", "[storage]") {
    auto path = temp_aof_path("zrevrank_missing");
    std::remove(path.c_str());
    Storage storage(path);

    storage.zadd("myzset", {{1.0, "a"}});
    REQUIRE(storage.zrevrank("myzset", "missing") == std::nullopt);
    REQUIRE(storage.zrevrank("no_such_key", "a") == std::nullopt);
}

TEST_CASE("zpopmin removes and returns the lowest-scoring member", "[storage]") {
    auto path = temp_aof_path("zpopmin");
    std::remove(path.c_str());
    Storage storage(path);

    storage.zadd("myzset", {{3.0, "a"}, {1.0, "b"}, {2.0, "c"}});
    auto popped = storage.zpopmin("myzset");
    REQUIRE(popped.has_value());
    REQUIRE(popped->first == "b");
    REQUIRE(popped->second == 1.0);
    REQUIRE(storage.zscore("myzset", "b") == std::nullopt);
    REQUIRE(storage.zscore("myzset", "a").has_value());
}

TEST_CASE("zpopmin breaks ties by member order", "[storage]") {
    auto path = temp_aof_path("zpopmin_tie");
    std::remove(path.c_str());
    Storage storage(path);

    storage.zadd("myzset", {{1.0, "b"}, {1.0, "a"}});
    auto popped = storage.zpopmin("myzset");
    REQUIRE(popped->first == "a");
}

TEST_CASE("zpopmin returns nullopt for a missing or empty zset", "[storage]") {
    auto path = temp_aof_path("zpopmin_missing");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE(storage.zpopmin("missing") == std::nullopt);
}

TEST_CASE("zpopmin removes the key entirely once the last member is popped", "[storage]") {
    auto path = temp_aof_path("zpopmin_empty");
    std::remove(path.c_str());
    Storage storage(path);

    storage.zadd("myzset", {{1.0, "only"}});
    storage.zpopmin("myzset");
    REQUIRE_FALSE(storage.exists("myzset"));
}

TEST_CASE("zpopmax removes and returns the highest-scoring member", "[storage]") {
    auto path = temp_aof_path("zpopmax");
    std::remove(path.c_str());
    Storage storage(path);

    storage.zadd("myzset", {{3.0, "a"}, {1.0, "b"}, {2.0, "c"}});
    auto popped = storage.zpopmax("myzset");
    REQUIRE(popped.has_value());
    REQUIRE(popped->first == "a");
    REQUIRE(popped->second == 3.0);
    REQUIRE(storage.zscore("myzset", "a") == std::nullopt);
    REQUIRE(storage.zscore("myzset", "c").has_value());
}

TEST_CASE("zpopmax returns nullopt for a missing or empty zset", "[storage]") {
    auto path = temp_aof_path("zpopmax_missing");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE(storage.zpopmax("missing") == std::nullopt);
}

TEST_CASE("zrangebyscore returns members within an inclusive score range, in ascending order", "[storage]") {
    auto path = temp_aof_path("zrangebyscore");
    std::remove(path.c_str());
    Storage storage(path);

    storage.zadd("myzset", {{1.0, "a"}, {2.0, "b"}, {3.0, "c"}, {4.0, "d"}});
    auto result = storage.zrangebyscore("myzset", 2.0, false, 3.0, false, 0, -1);

    REQUIRE(result.size() == 2);
    REQUIRE(result[0] == std::make_pair(std::string("b"), 2.0));
    REQUIRE(result[1] == std::make_pair(std::string("c"), 3.0));
}

TEST_CASE("zrangebyscore excludes bounds marked exclusive", "[storage]") {
    auto path = temp_aof_path("zrangebyscore_exclusive");
    std::remove(path.c_str());
    Storage storage(path);

    storage.zadd("myzset", {{1.0, "a"}, {2.0, "b"}, {3.0, "c"}});
    auto result = storage.zrangebyscore("myzset", 1.0, true, 3.0, true, 0, -1);

    REQUIRE(result.size() == 1);
    REQUIRE(result[0].first == "b");
}

TEST_CASE("zrangebyscore treats +/- infinity as unbounded", "[storage]") {
    auto path = temp_aof_path("zrangebyscore_inf");
    std::remove(path.c_str());
    Storage storage(path);

    storage.zadd("myzset", {{1.0, "a"}, {2.0, "b"}});
    auto result = storage.zrangebyscore("myzset", -std::numeric_limits<double>::infinity(), false,
                                         std::numeric_limits<double>::infinity(), false, 0, -1);

    REQUIRE(result.size() == 2);
}

TEST_CASE("zrangebyscore applies offset and count like LIMIT", "[storage]") {
    auto path = temp_aof_path("zrangebyscore_limit");
    std::remove(path.c_str());
    Storage storage(path);

    storage.zadd("myzset", {{1.0, "a"}, {2.0, "b"}, {3.0, "c"}, {4.0, "d"}});
    auto result = storage.zrangebyscore("myzset", 1.0, false, 4.0, false, 1, 2);

    REQUIRE(result.size() == 2);
    REQUIRE(result[0].first == "b");
    REQUIRE(result[1].first == "c");
}

TEST_CASE("zrangebyscore returns empty when offset exceeds the match count", "[storage]") {
    auto path = temp_aof_path("zrangebyscore_offset_overflow");
    std::remove(path.c_str());
    Storage storage(path);

    storage.zadd("myzset", {{1.0, "a"}, {2.0, "b"}});
    auto result = storage.zrangebyscore("myzset", 1.0, false, 2.0, false, 5, -1);

    REQUIRE(result.empty());
}

TEST_CASE("zrangebyscore returns empty for a missing key", "[storage]") {
    auto path = temp_aof_path("zrangebyscore_missing");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE(storage.zrangebyscore("missing", 0.0, false, 10.0, false, 0, -1).empty());
}

TEST_CASE("zcount counts members within an inclusive score range", "[storage]") {
    auto path = temp_aof_path("zcount");
    std::remove(path.c_str());
    Storage storage(path);

    storage.zadd("myzset", {{1.0, "a"}, {2.0, "b"}, {3.0, "c"}, {4.0, "d"}});
    REQUIRE(storage.zcount("myzset", 2.0, false, 3.0, false) == 2);
    REQUIRE(storage.zcount("myzset", 2.0, true, 3.0, true) == 0);
}

TEST_CASE("zcount returns 0 for a missing key", "[storage]") {
    auto path = temp_aof_path("zcount_missing");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE(storage.zcount("missing", 0.0, false, 10.0, false) == 0);
}

TEST_CASE("zcard returns the number of members in a sorted set", "[storage]") {
    auto path = temp_aof_path("zcard");
    std::remove(path.c_str());
    Storage storage(path);

    storage.zadd("myzset", {{1.0, "a"}, {2.0, "b"}, {3.0, "c"}});
    REQUIRE(storage.zcard("myzset") == 3);
}

TEST_CASE("zcard returns 0 for a missing key", "[storage]") {
    auto path = temp_aof_path("zcard_missing");
    std::remove(path.c_str());
    Storage storage(path);

    REQUIRE(storage.zcard("missing") == 0);
}

TEST_CASE("zcard reflects removals, including the key disappearing once empty", "[storage]") {
    auto path = temp_aof_path("zcard_after_zrem");
    std::remove(path.c_str());
    Storage storage(path);

    storage.zadd("myzset", {{1.0, "a"}, {2.0, "b"}});
    storage.zrem("myzset", {"a"});
    REQUIRE(storage.zcard("myzset") == 1);
    storage.zrem("myzset", {"b"});
    REQUIRE(storage.zcard("myzset") == 0);
}

TEST_CASE("zunionstore combines members present in either key, summing scores by default", "[storage]") {
    auto path = temp_aof_path("zunionstore_sum");
    std::remove(path.c_str());
    Storage storage(path);

    storage.zadd("z1", {{1.0, "a"}, {2.0, "b"}});
    storage.zadd("z2", {{10.0, "b"}, {20.0, "c"}});

    long long card = storage.zunionstore("dest", {"z1", "z2"}, {1.0, 1.0}, ZAggregate::SUM);
    REQUIRE(card == 3);
    REQUIRE(storage.zscore("dest", "a") == 1.0);
    REQUIRE(storage.zscore("dest", "b") == 12.0);
    REQUIRE(storage.zscore("dest", "c") == 20.0);
}

TEST_CASE("zunionstore applies per-key weights", "[storage]") {
    auto path = temp_aof_path("zunionstore_weights");
    std::remove(path.c_str());
    Storage storage(path);

    storage.zadd("z1", {{1.0, "a"}});
    storage.zadd("z2", {{1.0, "a"}});

    storage.zunionstore("dest", {"z1", "z2"}, {2.0, 3.0}, ZAggregate::SUM);
    REQUIRE(storage.zscore("dest", "a") == 5.0);
}

TEST_CASE("zunionstore MAX aggregate keeps the higher weighted score", "[storage]") {
    auto path = temp_aof_path("zunionstore_max");
    std::remove(path.c_str());
    Storage storage(path);

    storage.zadd("z1", {{5.0, "a"}});
    storage.zadd("z2", {{9.0, "a"}});

    storage.zunionstore("dest", {"z1", "z2"}, {1.0, 1.0}, ZAggregate::MAX);
    REQUIRE(storage.zscore("dest", "a") == 9.0);
}

TEST_CASE("zunionstore treats a missing input key as an empty set", "[storage]") {
    auto path = temp_aof_path("zunionstore_missing_input");
    std::remove(path.c_str());
    Storage storage(path);

    storage.zadd("z1", {{1.0, "a"}});

    long long card = storage.zunionstore("dest", {"z1", "missing"}, {1.0, 1.0}, ZAggregate::SUM);
    REQUIRE(card == 1);
    REQUIRE(storage.zscore("dest", "a") == 1.0);
}

TEST_CASE("zunionstore fully replaces a pre-existing destination", "[storage]") {
    auto path = temp_aof_path("zunionstore_replace");
    std::remove(path.c_str());
    Storage storage(path);

    storage.zadd("dest", {{99.0, "stale"}});
    storage.zadd("z1", {{1.0, "a"}});

    storage.zunionstore("dest", {"z1"}, {1.0}, ZAggregate::SUM);
    REQUIRE(storage.zscore("dest", "stale") == std::nullopt);
    REQUIRE(storage.zscore("dest", "a") == 1.0);
}

TEST_CASE("zinterstore keeps only members present in every key", "[storage]") {
    auto path = temp_aof_path("zinterstore");
    std::remove(path.c_str());
    Storage storage(path);

    storage.zadd("z1", {{1.0, "a"}, {2.0, "b"}});
    storage.zadd("z2", {{10.0, "b"}, {20.0, "c"}});

    long long card = storage.zinterstore("dest", {"z1", "z2"}, {1.0, 1.0}, ZAggregate::SUM);
    REQUIRE(card == 1);
    REQUIRE(storage.zscore("dest", "b") == 12.0);
    REQUIRE(storage.zscore("dest", "a") == std::nullopt);
}

TEST_CASE("zinterstore deletes a pre-existing destination when the result is empty", "[storage]") {
    auto path = temp_aof_path("zinterstore_empty");
    std::remove(path.c_str());
    Storage storage(path);

    storage.zadd("dest", {{1.0, "stale"}});
    storage.zadd("z1", {{1.0, "a"}});
    storage.zadd("z2", {{1.0, "b"}});

    long long card = storage.zinterstore("dest", {"z1", "z2"}, {1.0, 1.0}, ZAggregate::SUM);
    REQUIRE(card == 0);
    REQUIRE(storage.zscore("dest", "stale") == std::nullopt);
}
