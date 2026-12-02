#pragma once

// 最小 SHA-256（FIPS 180-4 标准算法纯实现，零依赖；20261118_wakenet-switch AC-32）。
//
// 用途：WakeModelUpdate 下载的唤醒词模型文件 sha256 对账（流式 update + final，逐 4KB
// 分块边写边算）。不引 IDF mbedtls——IDF v6.0.2 vendored mbedtls 为 4.x（tf-psa-crypto
// 重构）已移除 legacy `mbedtls/sha256.h` 公共头，三板 include 链不稳；本实现为**纯函数
// 单元**，host 单测以 NIST/RFC 6234 标准测试向量锁死正确性（test/wake_model_gate）。

#include <cstddef>
#include <cstdint>

namespace app {

struct WakeSha256 {
    uint32_t h[8];
    uint64_t total_len;
    uint8_t buf[64];
    size_t buf_len;
};

void wake_sha256_init(WakeSha256* ctx);
void wake_sha256_update(WakeSha256* ctx, const uint8_t* data, size_t len);
// 收尾并输出 32 字节摘要（out 为 32 字节原始二进制；十六进制展开由调用方做）。
void wake_sha256_final(WakeSha256* ctx, uint8_t out[32]);

}  // namespace app
