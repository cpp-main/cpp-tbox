/*
 *     .============.
 *    //  M A K E  / \
 *   //  C++ DEV  /   \
 *  //  E A S Y  /  \/ \
 * ++ ----------.  \/\  .
 *  \\     \     \ /\  /
 *   \\     \     \   /
 *    \\     \     \ /
 *     -============'
 *
 * Copyright (c) 2018 Hevake and contributors, all rights reserved.
 *
 * This file is part of cpp-tbox (https://github.com/cpp-main/cpp-tbox)
 * Use of this source code is governed by MIT license that can be found
 * in the LICENSE file in the root of the source tree. All contributing
 * project authors may be found in the CONTRIBUTORS.md file in the root
 * of the source tree.
 */
#include <gtest/gtest.h>
#include <tbox/base/json.hpp>
#include "json.h"
#include "json.hpp"
#include "fs.h"

namespace tbox {
namespace util {
namespace json {

TEST(Json, GetBoolField)
{
    Json js;
    js["test"] = "true"_json;

    bool b_value = false;
    EXPECT_TRUE(GetField(js, "test", b_value));
    EXPECT_TRUE(b_value);

    int i_value = 0;
    EXPECT_FALSE(GetField(js, "test", i_value));

    double d_value = 0;
    EXPECT_FALSE(GetField(js, "test", d_value));

    std::string s_value;
    EXPECT_FALSE(GetField(js, "test", s_value));
}

TEST(Json, GetUintField)
{
    Json js;
    js["test"] = "10"_json;

    bool b_value = false;
    EXPECT_FALSE(GetField(js, "test", b_value));

    unsigned int u_value = 0;
    EXPECT_TRUE(GetField(js, "test", u_value));
    EXPECT_EQ(u_value, 10);

    int i_value = 0;
    EXPECT_TRUE(GetField(js, "test", i_value));
    EXPECT_EQ(i_value, 10);

    double d_value = 0;
    EXPECT_TRUE(GetField(js, "test", d_value));
    EXPECT_FLOAT_EQ(d_value, 10.0);

    std::string s_value;
    EXPECT_FALSE(GetField(js, "test", s_value));
}

TEST(Json, GetIntField)
{
    Json js;
    js["test"] = "-10"_json;

    bool b_value = false;
    EXPECT_FALSE(GetField(js, "test", b_value));

    unsigned int u_value = 0;
    EXPECT_FALSE(GetField(js, "test", u_value));

    int i_value = 0;
    EXPECT_TRUE(GetField(js, "test", i_value));
    EXPECT_EQ(i_value, -10);

    double d_value = 0;
    EXPECT_TRUE(GetField(js, "test", d_value));
    EXPECT_FLOAT_EQ(d_value, -10.0);

    std::string s_value;
    EXPECT_FALSE(GetField(js, "test", s_value));
}

TEST(Json, GetDoubleField)
{
    Json js;
    js["test"] = 1.234;

    bool b_value = false;
    EXPECT_FALSE(GetField(js, "test", b_value));

    unsigned int u_value = 0;
    EXPECT_FALSE(GetField(js, "test", u_value));

    int i_value = 0;
    EXPECT_FALSE(GetField(js, "test", i_value));

    double d_value = 0;
    EXPECT_TRUE(GetField(js, "test", d_value));
    EXPECT_FLOAT_EQ(d_value, 1.234);

    std::string s_value;
    EXPECT_FALSE(GetField(js, "test", s_value));
}

TEST(Json, GetStringField)
{
    Json js;
    js["test"] = "hello";

    bool b_value = false;
    EXPECT_FALSE(GetField(js, "test", b_value));

    unsigned int u_value = 0;
    EXPECT_FALSE(GetField(js, "test", u_value));

    int i_value = 0;
    EXPECT_FALSE(GetField(js, "test", i_value));

    std::string s_value;
    EXPECT_TRUE(GetField(js, "test", s_value));
    EXPECT_EQ(s_value, "hello");

    double d_value = 0;
    EXPECT_FALSE(GetField(js, "test", d_value));
}

TEST(Json, GetVectorField)
{
    Json js;
    js["ints"]     = {1, 2, 3};
    js["doubles"]  = {1.5, 2.5, -3.5};
    js["bools"]    = {true, false, true};
    js["strings"]  = {"hello", "world"};
    js["unsigned"] = {0u, 1u, 4294967295u};
    js["empty"]    = Json::array();
    js["object"]   = "{}"_json;
    js["mixed"]    = {1, "2", 3};

    std::vector<int> ints;
    EXPECT_TRUE(GetField(js, "ints", ints));
    EXPECT_EQ(ints, (std::vector<int>{1, 2, 3}));

    std::vector<double> doubles;
    EXPECT_TRUE(GetField(js, "doubles", doubles));
    EXPECT_EQ(doubles, (std::vector<double>{1.5, 2.5, -3.5}));

    std::vector<bool> bools;
    EXPECT_TRUE(GetField(js, "bools", bools));
    EXPECT_EQ(bools, (std::vector<bool>{true, false, true}));

    std::vector<std::string> strings;
    EXPECT_TRUE(GetField(js, "strings", strings));
    EXPECT_EQ(strings, (std::vector<std::string>{"hello", "world"}));

    std::vector<unsigned int> uints;
    EXPECT_TRUE(GetField(js, "unsigned", uints));
    EXPECT_EQ(uints, (std::vector<unsigned int>{0u, 1u, 4294967295u}));

    std::vector<int> empty{1};  //! 预置值，用于验证空数组会将其清空
    EXPECT_TRUE(GetField(js, "empty", empty));
    EXPECT_TRUE(empty.empty());

    std::vector<int> out{42};
    EXPECT_FALSE(GetField(js, "object", out));      //! 不是数组
    EXPECT_EQ(out, (std::vector<int>{42}));         //! 失败时保持原值

    EXPECT_FALSE(GetField(js, "mixed", out));       //! 元素类型不匹配
    EXPECT_EQ(out, (std::vector<int>{42}));

    EXPECT_FALSE(GetField(js, "not_exist", out));   //! 字段不存在
    EXPECT_EQ(out, (std::vector<int>{42}));
}

TEST(Json, GetArray)
{
    Json js_num = {1.5, 2.5};
    std::vector<double> values;
    EXPECT_TRUE(Get(js_num, values));
    EXPECT_EQ(values, (std::vector<double>{1.5, 2.5}));

    Json js_obj = "{}"_json;
    std::vector<double> out{42.0};
    EXPECT_FALSE(Get(js_obj, out));
    EXPECT_EQ(out, (std::vector<double>{42.0}));
}

TEST(Json, GetNestedVectorField)
{
    Json js;
    js["matrix"] = {{1, 2}, {3, 4, 5}, Json::array()};

    std::vector<std::vector<int>> matrix;
    EXPECT_TRUE(GetField(js, "matrix", matrix));
    ASSERT_EQ(matrix.size(), 3u);
    EXPECT_EQ(matrix[0], (std::vector<int>{1, 2}));
    EXPECT_EQ(matrix[1], (std::vector<int>{3, 4, 5}));
    EXPECT_TRUE(matrix[2].empty());
}

TEST(Json, GetMapField)
{
    Json js = R"({
      "ints":    {"a": 1, "b": 2},
      "doubles": {"x": 1.5, "y": -2.5},
      "bools":   {"on": true, "off": false},
      "strings": {"hello": "world", "foo": "bar"},
      "empty":   {},
      "array":   [1, 2, 3],
      "mixed":   {"a": 1, "b": "2"}
    })"_json;

    std::map<std::string, int> ints;
    EXPECT_TRUE(GetField(js, "ints", ints));
    EXPECT_EQ(ints, (std::map<std::string, int>{{"a", 1}, {"b", 2}}));

    std::map<std::string, double> doubles;
    EXPECT_TRUE(GetField(js, "doubles", doubles));
    EXPECT_EQ(doubles, (std::map<std::string, double>{{"x", 1.5}, {"y", -2.5}}));

    std::map<std::string, bool> bools;
    EXPECT_TRUE(GetField(js, "bools", bools));
    EXPECT_EQ(bools, (std::map<std::string, bool>{{"on", true}, {"off", false}}));

    std::map<std::string, std::string> strings;
    EXPECT_TRUE(GetField(js, "strings", strings));
    EXPECT_EQ(strings, (std::map<std::string, std::string>{{"hello", "world"}, {"foo", "bar"}}));

    std::map<std::string, int> empty{{"preset", 1}};
    EXPECT_TRUE(GetField(js, "empty", empty));
    EXPECT_TRUE(empty.empty());

    std::map<std::string, int> out{{"preset", 42}};
    EXPECT_FALSE(GetField(js, "array", out));      //! 不是 object
    EXPECT_EQ(out, (std::map<std::string, int>{{"preset", 42}}));

    EXPECT_FALSE(GetField(js, "mixed", out));      //! value 类型不匹配
    EXPECT_EQ(out, (std::map<std::string, int>{{"preset", 42}}));

    EXPECT_FALSE(GetField(js, "not_exist", out));  //! 字段不存在
    EXPECT_EQ(out, (std::map<std::string, int>{{"preset", 42}}));
}

TEST(Json, GetObject)
{
    Json js_obj = R"({"a": 1, "b": 2})"_json;
    std::map<std::string, int> values;
    EXPECT_TRUE(Get(js_obj, values));
    EXPECT_EQ(values, (std::map<std::string, int>{{"a", 1}, {"b", 2}}));

    Json js_array = {1, 2};
    std::map<std::string, int> out{{"preset", 42}};
    EXPECT_FALSE(Get(js_array, out));
    EXPECT_EQ(out, (std::map<std::string, int>{{"preset", 42}}));
}

TEST(Json, GetNestedMapField)
{
    Json js = R"({
      "index":  {"a": [1, 2], "b": []},
      "blocks": [{"id": 1}, {"id": 2}]
    })"_json;

    std::map<std::string, std::vector<int>> index;
    EXPECT_TRUE(GetField(js, "index", index));
    EXPECT_EQ(index, (std::map<std::string, std::vector<int>>{{"a", {1, 2}}, {"b", {}}}));

    //! 验证 vector 模板体内能通过前向声明找到 map 模板
    std::vector<std::map<std::string, int>> blocks;
    EXPECT_TRUE(GetField(js, "blocks", blocks));
    ASSERT_EQ(blocks.size(), 2u);
    EXPECT_EQ(blocks[0], (std::map<std::string, int>{{"id", 1}}));
    EXPECT_EQ(blocks[1], (std::map<std::string, int>{{"id", 2}}));
}

TEST(Json, ErrorCodeForScalar)
{
    Json js = R"({
      "bool":  true,
      "int":   123,
      "array": [1, 2]
    })"_json;

    ErrorCode ec = ErrorCode::kFieldNotFound;

    int i_value = 0;
    EXPECT_TRUE(GetField(js, "int", i_value, ec));
    EXPECT_EQ(ec, ErrorCode::kOk);
    EXPECT_EQ(i_value, 123);

    EXPECT_FALSE(GetField(js, "bool", i_value, ec));
    EXPECT_EQ(ec, ErrorCode::kTypeMismatch);

    EXPECT_FALSE(GetField(js, "not_exist", i_value, ec));
    EXPECT_EQ(ec, ErrorCode::kFieldNotFound);

    //! 父节点不是 object
    EXPECT_FALSE(GetField(js["array"], "0", i_value, ec));
    EXPECT_EQ(ec, ErrorCode::kTypeMismatch);

    bool b_value = false;
    EXPECT_TRUE(Get(js["bool"], b_value, ec));
    EXPECT_EQ(ec, ErrorCode::kOk);
    EXPECT_TRUE(b_value);

    EXPECT_FALSE(Get(js["int"], b_value, ec));
    EXPECT_EQ(ec, ErrorCode::kTypeMismatch);

    //! 与不带 error_code 的老接口结果一致
    EXPECT_FALSE(GetField(js, "bool", i_value));
}

TEST(Json, ErrorCodeForVector)
{
    Json js = R"({
      "ints":   [1, 2, 3],
      "mixed":  [1, "2", 3],
      "object": {"a": 1}
    })"_json;

    ErrorCode ec = ErrorCode::kFieldNotFound;

    std::vector<int> ints;
    EXPECT_TRUE(GetField(js, "ints", ints, ec));
    EXPECT_EQ(ec, ErrorCode::kOk);
    EXPECT_EQ(ints, (std::vector<int>{1, 2, 3}));

    EXPECT_FALSE(GetField(js, "mixed", ints, ec));
    EXPECT_EQ(ec, ErrorCode::kElementTypeMismatch);

    EXPECT_FALSE(GetField(js, "object", ints, ec));
    EXPECT_EQ(ec, ErrorCode::kTypeMismatch);

    std::vector<int> direct;
    EXPECT_TRUE(Get(js["ints"], direct, ec));
    EXPECT_EQ(ec, ErrorCode::kOk);
}

TEST(Json, ErrorCodeForMap)
{
    Json js = R"({
      "ints":  {"a": 1, "b": 2},
      "mixed": {"a": 1, "b": "2"},
      "array": [1, 2]
    })"_json;

    ErrorCode ec = ErrorCode::kFieldNotFound;

    std::map<std::string, int> ints;
    EXPECT_TRUE(GetField(js, "ints", ints, ec));
    EXPECT_EQ(ec, ErrorCode::kOk);
    EXPECT_EQ(ints, (std::map<std::string, int>{{"a", 1}, {"b", 2}}));

    EXPECT_FALSE(GetField(js, "mixed", ints, ec));
    EXPECT_EQ(ec, ErrorCode::kElementTypeMismatch);

    EXPECT_FALSE(GetField(js, "array", ints, ec));
    EXPECT_EQ(ec, ErrorCode::kTypeMismatch);

    std::map<std::string, int> direct;
    EXPECT_TRUE(Get(js["ints"], direct, ec));
    EXPECT_EQ(ec, ErrorCode::kOk);
}

TEST(Json, ErrorCodeForNested)
{
    Json js = R"({"blocks": [{"id": 1}, {"id": "2"}]})"_json;

    ErrorCode ec = ErrorCode::kOk;
    std::vector<std::map<std::string, int>> blocks;
    EXPECT_FALSE(GetField(js, "blocks", blocks, ec));
    EXPECT_EQ(ec, ErrorCode::kElementTypeMismatch);
}

TEST(Json, ErrorCodeToString)
{
    EXPECT_STREQ(ToString(ErrorCode::kOk), "ok");
    EXPECT_STREQ(ToString(ErrorCode::kFieldNotFound), "field not found");
    EXPECT_STREQ(ToString(ErrorCode::kTypeMismatch), "type mismatch");
    EXPECT_STREQ(ToString(ErrorCode::kElementTypeMismatch), "element type mismatch");
}

TEST(Json, HasField)
{
    Json js = R"(
{
  "object": {
    "a": 12,
    "b": 3
  },
  "array": [ 12, 3 ],
  "int": 12,
  "string": "hello"
})"_json;

    EXPECT_TRUE(HasObjectField(js, "object"));
    EXPECT_FALSE(HasObjectField(js, "array"));
    EXPECT_FALSE(HasObjectField(js, "int"));
    EXPECT_FALSE(HasObjectField(js, "string"));

    EXPECT_FALSE(HasArrayField(js, "object"));
    EXPECT_TRUE(HasArrayField(js, "array"));
    EXPECT_FALSE(HasArrayField(js, "int"));
    EXPECT_FALSE(HasArrayField(js, "string"));
}

TEST(Json, Load) {
    const char *filepath = "/tmp/tbox-json-test.json";
    const char *json_text = \
R"(
{
  "int": 123,
  "string": "hello",
  "array": [1, 2, 3]
}
)";
    Json js;

    fs::WriteStringToTextFile(filepath, json_text);
    EXPECT_NO_THROW({ js = Load(filepath); } );

    int i_value;
    GetField(js, "int", i_value);
    EXPECT_EQ(i_value, 123);

    fs::RemoveFile(filepath);
    EXPECT_ANY_THROW({ js = Load(filepath); } );
}

TEST(Json, LoadNoThrow) {
    const char *filepath = "/tmp/tbox-json-test.json";
    const char *json_text = \
R"(
{
  "int": 123,
  "string": "hello",
  "array": [1, 2, 3]
}
)";
    Json js;

    fs::WriteStringToTextFile(filepath, json_text);
    EXPECT_TRUE(Load(filepath, js));

    int i_value;
    GetField(js, "int", i_value);
    EXPECT_EQ(i_value, 123);

    fs::RemoveFile(filepath);
    EXPECT_FALSE(Load(filepath, js));
}

TEST(Json, FindEndPos) {
    EXPECT_EQ(FindEndPos("", 0), 0);
    EXPECT_EQ(FindEndPos(R"({})", 2), 2);   //! {}
    EXPECT_EQ(FindEndPos(R"([])", 2), 2);   //! []

    //! 测试[] {}嵌套
    EXPECT_EQ(FindEndPos(R"([12,{"name":"hevake"}])", 22), 22); //! [] 中嵌 {}
    EXPECT_EQ(FindEndPos(R"([12,{"name":"hevake}])", 21), 0);
    EXPECT_EQ(FindEndPos(R"([1,{"a":"}]"}])", 14), 14);
    EXPECT_EQ(FindEndPos(R"([1,{"a":"\"abc"}])", 17), 17);
    EXPECT_EQ(FindEndPos(R"({"a":1,b:[1,2,{"b":3}]})", 23), 23);
    EXPECT_EQ(FindEndPos(R"({)", 2), 0);

    //! 测试\转义符
    EXPECT_EQ(FindEndPos(R"("abc\"123")", 10), 10);
    EXPECT_EQ(FindEndPos(R"("abc\\"123")", 11), 7);
    EXPECT_EQ(FindEndPos(R"("abc\ \"123")", 12), 12);
    EXPECT_EQ(FindEndPos(R"("abc\\\\"123")", 13), 9);
    EXPECT_EQ(FindEndPos(R"("abc\ \\\"123")", 14), 14);

    //! 其它
    EXPECT_EQ(FindEndPos(R"( "abc" )", 7), 6);  //! 测试两边都有空格的情况
    EXPECT_EQ(FindEndPos(R"(    )", 4), 0);

    //! 异常情况
    EXPECT_EQ(FindEndPos(R"({])", 2), -1);
    EXPECT_EQ(FindEndPos(R"([})", 2), -1);
}

}
}
}
