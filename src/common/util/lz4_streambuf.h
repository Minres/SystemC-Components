/*******************************************************************************
 * Copyright 2022 MINRES Technologies GmbH
 * SPDX-License-Identifier: Apache-2.0
 *******************************************************************************
 *
 *  Created on: May 7, 2022
 *      Author: eyck
 */

#ifndef UTIL_LZ4_STREAMBUF_H
#define UTIL_LZ4_STREAMBUF_H

#include <cassert>
#include <istream>
#include <lz4frame.h>
#include <memory>
#include <ostream>
#include <streambuf>
#include <vector>

namespace util {
class lz4c_steambuf : public std::streambuf {
public:
    lz4c_steambuf(std::ostream& sink, size_t buf_size);

    ~lz4c_steambuf() override;

    void close();

    lz4c_steambuf(const lz4c_steambuf&) = delete;
    lz4c_steambuf(lz4c_steambuf&&) = delete;
    lz4c_steambuf& operator=(const lz4c_steambuf&) = delete;
    lz4c_steambuf& operator=(lz4c_steambuf&&) = delete;

private:
    int_type overflow(int_type ch) override;

    int_type sync() override;

    void compress_and_write();

    std::ostream& sink;
    std::vector<char> src_buf;
    std::vector<char> dest_buf;
    struct context_deleter {
        void operator()(LZ4F_cctx* context) const noexcept { LZ4F_freeCompressionContext(context); }
    };
    std::unique_ptr<LZ4F_cctx, context_deleter> ctx;
    bool closed{false};
};

class lz4d_streambuf : public std::streambuf {
public:
    lz4d_streambuf(std::istream& source, size_t buf_size);

    ~lz4d_streambuf() override;

    int_type underflow() override;

    lz4d_streambuf(const lz4d_streambuf&) = delete;
    lz4d_streambuf(lz4d_streambuf&&) = delete;
    lz4d_streambuf& operator=(const lz4d_streambuf&) = delete;
    lz4d_streambuf& operator=(lz4d_streambuf&&) = delete;

private:
    std::istream& src_str;
    std::vector<char> src_buf;
    std::vector<char> dest_buf;
    size_t offset{0};
    size_t src_buf_size{0};
    LZ4F_decompressionContext_t ctx{nullptr};
};

} // namespace util

#endif /* UTIL_LZ4_STREAMBUF_H */
