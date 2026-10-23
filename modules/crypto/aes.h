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
#ifndef TBOX_CRYPTO_AES_H_20221219
#define TBOX_CRYPTO_AES_H_20221219

#include <cstdint>

namespace tbox {
namespace crypto {

/**
 * AES 加密 & 解密，仅实现单个块的运算
 *
 * 注意：
 * - 仅支持 AES-128（16字节密钥）
 * - 仅实现单块（16字节）加密/解密，不支持 ECB/CBC 等模式
 * - 如需加密长数据，需自行实现分组和填充
 *
 * 示例：
 * char key[16] = { ... };          //! 密钥，必须16字节
 * char plain_text[16] = { ... };   //! 明文，必须16字节
 * char crypto_text[16];            //! 密文，必须16字节
 * AES aes(key);
 * if (aes.isValid()) {
 *     aes.cipher(plain_text, crypto);
 * }
 */
class AES {
  public:
    AES();
    explicit AES(const uint8_t *key);

    /**
     * \brief   设置密钥
     * \param   key     密钥地址，必须16字节
     * \return  true    设置成功
     * \return  false   设置失败（key为空）
     */
    bool setKey(const uint8_t *key);

    /**
     * \brief   检查密钥是否有效
     * \return  true    密钥已设置
     * \return  false   密钥未设置
     */
    bool isValid() const { return is_key_valid_; }

    /**
     * \brief   加密
     * \param   input   明文输入地址，必须16字节
     * \param   output  密文输出地址，必须16字节
     * \return  true    加密成功
     * \return  false   加密失败（密钥无效或指针为空）
     */
    bool cipher(const uint8_t *input, uint8_t *output);

    /**
     * \brief   解密
     * \param   input   密文输入地址，必须16字节
     * \param   output  明文输出地址，必须16字节
     * \return  true    解密成功
     * \return  false   解密失败（密钥无效或指针为空）
     */
    bool invcipher(const uint8_t *input, uint8_t *output);

  private:
    void keyExpansion(const uint8_t *key);

  private:
    uint8_t w[11][4][4];
    bool is_key_valid_ = false;
};

}
}

#endif //TBOX_CRYPTO_AES_H_20221219
