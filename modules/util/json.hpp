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
#ifndef TBOX_UTIL_JSON_HPP_20261125
#define TBOX_UTIL_JSON_HPP_20261125

#include <map>
#include <string>
#include <utility>
#include <vector>

#include <tbox/base/json.hpp>

#include "json.h"

namespace tbox {
namespace util {
namespace json {

//! 先声明所有容器模板，避免模板体内依赖调用因两阶段查找找不到后声明的重载
template <typename T>
bool Get(const Json &js, std::vector<T> &field_value);
template <typename T>
bool Get(const Json &js, std::vector<T> &field_value, ErrorCode &error_code);
template <typename T>
bool Get(const Json &js, std::map<std::string, T> &field_value);
template <typename T>
bool Get(const Json &js, std::map<std::string, T> &field_value, ErrorCode &error_code);

template <typename T>
bool GetField(const Json &js, const std::string &field_name, std::vector<T> &field_value);
template <typename T>
bool GetField(const Json &js, const std::string &field_name, std::vector<T> &field_value, ErrorCode &error_code);
template <typename T>
bool GetField(const Json &js, const std::string &field_name, std::map<std::string, T> &field_value);
template <typename T>
bool GetField(const Json &js, const std::string &field_name, std::map<std::string, T> &field_value, ErrorCode &error_code);

/// 将JSON数组解析为 std::vector<T>
/**
 * \param js            JSON对象，须为数组
 * \param field_value   输出结果
 *
 * \return true   成功：js 是数组，且每个元素都能被 Get() 解析为 T
 * \return false  失败：js 不是数组，或任一元素解析失败；失败时 field_value 保持不变
 *
 * \note 空数组解析成功，得到空 vector
 * \note 支持嵌套，如 std::vector<std::vector<int>>
 * \note 自定义类型 T 只需在 tbox::util::json 命名空间内提供 bool Get(const Json &, T &)
 */
template <typename T>
bool Get(const Json &js, std::vector<T> &field_value)
{
    ErrorCode error_code;
    return Get(js, field_value, error_code);
}

/// 将JSON数组解析为 std::vector<T>，失败时通过 error_code 返回原因
/**
 * \return true   成功：js 是数组，且每个元素都能被 Get() 解析为 T，error_code 为 kOk
 * \return false  失败：js 不是数组（kTypeMismatch），或任一元素解析失败
 *                （kElementTypeMismatch）；失败时 field_value 保持不变
 */
template <typename T>
bool Get(const Json &js, std::vector<T> &field_value, ErrorCode &error_code)
{
    if (!js.is_array()) {
        error_code = ErrorCode::kTypeMismatch;
        return false;
    }

    std::vector<T> tmp;
    tmp.reserve(js.size());
    for (const auto &js_item : js) {
        T tmp_item{};
        if (!Get(js_item, tmp_item)) {
            error_code = ErrorCode::kElementTypeMismatch;
            return false;
        }
        tmp.push_back(std::move(tmp_item));
    }

    field_value.swap(tmp);
    error_code = ErrorCode::kOk;
    return true;
}

/// 读取指定字段，并解析为 std::vector<T>
/**
 * \return true   成功：字段存在、为数组，且每个元素都能被 Get() 解析为 T
 * \return false  失败：字段不存在、不是数组，或任一元素解析失败；
 *                失败时 field_value 保持不变
 */
template <typename T>
bool GetField(const Json &js, const std::string &field_name, std::vector<T> &field_value)
{
    ErrorCode error_code;
    return GetField(js, field_name, field_value, error_code);
}

/// 读取指定字段并解析为 std::vector<T>，失败时通过 error_code 返回原因
/**
 * \return true   成功：字段存在、为数组，且每个元素都能被 Get() 解析为 T
 * \return false  失败：父 JSON 不是 object（kTypeMismatch）、字段不存在
 *                （kFieldNotFound）、不是数组（kTypeMismatch），或任一元素解析失败
 *                （kElementTypeMismatch）；失败时 field_value 保持不变
 */
template <typename T>
bool GetField(const Json &js, const std::string &field_name, std::vector<T> &field_value, ErrorCode &error_code)
{
    if (!js.is_object()) {
        error_code = ErrorCode::kTypeMismatch;
        return false;
    }
    if (!js.contains(field_name)) {
        error_code = ErrorCode::kFieldNotFound;
        return false;
    }
    return Get(js.at(field_name), field_value, error_code);
}

/// 将JSON对象解析为 std::map<std::string, T>
/**
 * \param js            JSON对象，须为 object
 * \param field_value   输出结果
 *
 * \return true   成功：js 是 object，且每个 value 都能被 Get() 解析为 T
 * \return false  失败：js 不是 object，或任一 value 解析失败；失败时 field_value 保持不变
 *
 * \note 空对象解析成功，得到空 map
 * \note 支持嵌套，如 std::map<std::string, std::vector<int>>
 * \note 自定义类型 T 只需在 tbox::util::json 命名空间内提供 bool Get(const Json &, T &)
 */
template <typename T>
bool Get(const Json &js, std::map<std::string, T> &field_value)
{
    ErrorCode error_code;
    return Get(js, field_value, error_code);
}

/// 将JSON对象解析为 std::map<std::string, T>，失败时通过 error_code 返回原因
/**
 * \return true   成功：js 是 object，且每个 value 都能被 Get() 解析为 T，error_code 为 kOk
 * \return false  失败：js 不是 object（kTypeMismatch），或任一 value 解析失败
 *                （kElementTypeMismatch）；失败时 field_value 保持不变
 */
template <typename T>
bool Get(const Json &js, std::map<std::string, T> &field_value, ErrorCode &error_code)
{
    if (!js.is_object()) {
        error_code = ErrorCode::kTypeMismatch;
        return false;
    }

    std::map<std::string, T> tmp;
    for (const auto &item : js.items()) {
        T tmp_item{};
        if (!Get(item.value(), tmp_item)) {
            error_code = ErrorCode::kElementTypeMismatch;
            return false;
        }
        tmp.emplace(item.key(), std::move(tmp_item));
    }

    field_value.swap(tmp);
    error_code = ErrorCode::kOk;
    return true;
}

/// 读取指定字段，并解析为 std::map<std::string, T>
/**
 * \return true   成功：字段存在、为 object，且每个 value 都能被 Get() 解析为 T
 * \return false  失败：字段不存在、不是 object，或任一 value 解析失败；
 *                失败时 field_value 保持不变
 */
template <typename T>
bool GetField(const Json &js, const std::string &field_name, std::map<std::string, T> &field_value)
{
    ErrorCode error_code;
    return GetField(js, field_name, field_value, error_code);
}

/// 读取指定字段并解析为 std::map<std::string, T>，失败时通过 error_code 返回原因
/**
 * \return true   成功：字段存在、为 object，且每个 value 都能被 Get() 解析为 T
 * \return false  失败：父 JSON 不是 object（kTypeMismatch）、字段不存在
 *                （kFieldNotFound）、不是 object（kTypeMismatch），或任一 value 解析失败
 *                （kElementTypeMismatch）；失败时 field_value 保持不变
 */
template <typename T>
bool GetField(const Json &js, const std::string &field_name, std::map<std::string, T> &field_value, ErrorCode &error_code)
{
    if (!js.is_object()) {
        error_code = ErrorCode::kTypeMismatch;
        return false;
    }
    if (!js.contains(field_name)) {
        error_code = ErrorCode::kFieldNotFound;
        return false;
    }
    return Get(js.at(field_name), field_value, error_code);
}

}
}
}

#endif //TBOX_UTIL_JSON_HPP_20261125
