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
#include "aes.h"

namespace tbox {
namespace crypto {

//! 加密解密之后结果一致
TEST(AES, CipherAndInvCipher) {
  uint8_t plaintext[16] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
  uint8_t key[16] = {0x12, 0x33, 0x34, 0x55, 0x43}; //! Any

  AES aes(key);
  EXPECT_TRUE(aes.isValid());

  uint8_t ciphertext[16] = {0};
  EXPECT_TRUE(aes.cipher(plaintext, ciphertext));

  uint8_t invciphertext[16] = {0};
  EXPECT_TRUE(aes.invcipher(ciphertext, invciphertext));
  EXPECT_EQ(memcmp(plaintext, invciphertext, 16), 0);
}

//! 测试密钥为空的情况
TEST(AES, NullKey) {
  AES aes;  //! 默认构造，无密钥
  EXPECT_FALSE(aes.isValid());

  uint8_t input[16] = {0};
  uint8_t output[16] = {0};

  //! 密钥无效时，加密/解密应返回 false
  EXPECT_FALSE(aes.cipher(input, output));
  EXPECT_FALSE(aes.invcipher(input, output));

  //! 设置空密钥
  EXPECT_FALSE(aes.setKey(nullptr));
  EXPECT_FALSE(aes.isValid());
}

//! 测试密钥设置
TEST(AES, SetKey) {
  uint8_t key[16] = {0x12, 0x33, 0x34, 0x55, 0x43, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

  AES aes;
  EXPECT_FALSE(aes.isValid());

  EXPECT_TRUE(aes.setKey(key));
  EXPECT_TRUE(aes.isValid());
}

//! 测试输入输出指针为空
TEST(AES, NullPointers) {
  uint8_t key[16] = {0x12, 0x33, 0x34, 0x55, 0x43, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  AES aes(key);
  EXPECT_TRUE(aes.isValid());

  uint8_t buffer[16] = {0};

  //! input 为空
  EXPECT_FALSE(aes.cipher(nullptr, buffer));
  EXPECT_FALSE(aes.invcipher(nullptr, buffer));

  //! output 为空
  EXPECT_FALSE(aes.cipher(buffer, nullptr));
  EXPECT_FALSE(aes.invcipher(buffer, nullptr));
}

//! 测试使用 FIPS-197 标准测试向量
TEST(AES, NISTTestVector) {
  //! FIPS-197 附录 B 的测试向量
  uint8_t key[16] = {0x2b, 0x7e, 0x15, 0x16, 0x28, 0xae, 0xd2, 0xa6,
                     0xab, 0xf7, 0x15, 0x88, 0x09, 0xcf, 0x4f, 0x3c};
  uint8_t plaintext[16] = {0x32, 0x43, 0xf6, 0xa8, 0x88, 0x5a, 0x30, 0x8d,
                           0x31, 0x31, 0x98, 0xa2, 0xe0, 0x37, 0x07, 0x34};
  uint8_t expected_ciphertext[16] = {0x39, 0x25, 0x84, 0x1d, 0x02, 0xdc, 0x09, 0xfb,
                                     0xdc, 0x11, 0x85, 0x97, 0x19, 0x6a, 0x0b, 0x32};

  AES aes(key);
  EXPECT_TRUE(aes.isValid());

  uint8_t ciphertext[16] = {0};
  EXPECT_TRUE(aes.cipher(plaintext, ciphertext));
  EXPECT_EQ(memcmp(ciphertext, expected_ciphertext, 16), 0);

  //! 验证解密
  uint8_t decrypted[16] = {0};
  EXPECT_TRUE(aes.invcipher(ciphertext, decrypted));
  EXPECT_EQ(memcmp(decrypted, plaintext, 16), 0);
}

//! 测试不同密钥产生不同密文
TEST(AES, DifferentKeys) {
  uint8_t key1[16] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
  uint8_t key2[16] = {16, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1};
  uint8_t plaintext[16] = {0x32, 0x43, 0xf6, 0xa8, 0x88, 0x5a, 0x30, 0x8d,
                           0x31, 0x31, 0x98, 0xa2, 0xe0, 0x37, 0x07, 0x34};

  AES aes1(key1);
  AES aes2(key2);

  uint8_t ciphertext1[16] = {0};
  uint8_t ciphertext2[16] = {0};

  EXPECT_TRUE(aes1.cipher(plaintext, ciphertext1));
  EXPECT_TRUE(aes2.cipher(plaintext, ciphertext2));

  //! 不同密钥应产生不同密文
  EXPECT_NE(memcmp(ciphertext1, ciphertext2, 16), 0);
}

}
}
