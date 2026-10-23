# CLAUDE.md - crypto 模块

## 模块定位

`crypto` 提供常用的密码学算法实现（纯 C++ 自实现，无第三方加密库依赖）。

## 依赖关系

- 上游依赖：`util`、`base`
- 被依赖：websocket（SHA1 用于 WebSocket 握手）

## 关键组件

| 文件 | 说明 |
|------|------|
| `md5.h` | `MD5`：`update()` 分段喂入明文，`finish(digest[16])` 输出 16 字节摘要 |
| `sha1.h` | `SHA1`：`update()`/`finish(digest[20])`，另有静态 `SHA1::Calc()` 一次性接口 |
| `aes.h` | `AES`：AES-128 单块加密/解密，`setKey()`/`cipher()`/`invcipher()`，支持密钥有效性检查 |

## AES 使用说明

`AES` 类仅实现 **AES-128 单块（16字节）加密/解密**，不支持 ECB/CBC 等完整分组模式。

### 安全注意事项

1. **密钥校验**：
   - 构造时或调用 `setKey()` 设置密钥
   - 通过 `isValid()` 检查密钥是否已正确设置
   - 密钥无效时 `cipher()`/`invcipher()` 返回 `false`

2. **边界限制**：
   - 密钥长度：固定 16 字节（AES-128）
   - 数据块长度：固定 16 字节
   - 不支持长数据加密，需调用方自行实现分组和填充

3. **ECB 模式**：
   - 当前仅支持单块操作，如需 ECB 模式需自行实现循环调用

### 示例

```cpp
uint8_t key[16] = { /* 16字节密钥 */ };
uint8_t plaintext[16] = { /* 16字节明文 */ };
uint8_t ciphertext[16];

AES aes(key);
if (aes.isValid()) {
    if (aes.cipher(plaintext, ciphertext)) {
        // 加密成功
    }
}

// 解密
if (aes.invcipher(ciphertext, plaintext)) {
    // 解密成功
}
```

## 注意事项

- `MD5`/`SHA1` 均支持分段 `update()` 后一次性 `finish()`。
- `SHA1` 注释明确：已不推荐用于安全目的，仅用于 WebSocket 握手等非安全场景。
- `AES` 仅单块（16 字节）运算，不支持分块/填充，需调用方自行处理长数据与补齐。

## 测试

- 测试文件：`md5_test.cpp`、`aes_test.cpp`、`sha1_test.cpp`
- 运行：`.build/crypto/test`
